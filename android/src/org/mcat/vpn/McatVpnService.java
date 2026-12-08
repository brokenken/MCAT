package org.mcat.vpn;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.VpnService;
import android.net.ConnectivityManager;
import android.net.InetAddresses;
import android.os.Build;
import android.os.Process;
import android.system.OsConstants;
import java.net.InetSocketAddress;
import java.util.HashSet;
import java.util.Set;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.IntentFilter;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.util.Log;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import libv2ray.CoreCallbackHandler;
import libv2ray.CoreController;
import libv2ray.Libv2ray;
import org.json.JSONArray;
import org.json.JSONObject;

public class McatVpnService extends VpnService {
    static volatile String state = "idle";
    static volatile McatVpnService instance;
    static volatile long sessionStartedAt;
    private volatile String proxySecret = "";
    public static String sessionProxySecret() {
        McatVpnService service = instance;
        return service == null || service.stopping || !"running".equals(state) ? "" : service.proxySecret;
    }
    // Publish one immutable, session-scoped result for the watchdog and the UI.
    private volatile String healthResult = "";
    private boolean healthPending;
    private long healthSequence;
    public static String healthSnapshot() {
        McatVpnService service = instance;
        if (service == null || service.stopping || service.policyInvalidated || !"running".equals(state)) return "";
        return service.healthResult;
    }
    public static void requestHealthCheck() {
        McatVpnService service = instance;
        if (service != null) service.main.post(() -> {
            if (instance == service && !service.healthPending && !service.stopping && "running".equals(state)) {
                service.main.removeCallbacks(service.watchdog);
                service.checkHealth();
            }
        });
    }
    private void clearHealth() {
        main.removeCallbacks(watchdog);
        healthPending = false;
        healthResult = "";
    }
    private volatile boolean policyInvalidated;
    private volatile int activeSplitMode;
    private final BroadcastReceiver packageChanges = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (activeSplitMode != 0 && !stopping) {
                // A package can be reinstalled with another UID. Invalidate the
                // decision snapshot before stopping the VPN.
                policyInvalidated = true;
                holdBlocked("error: Список приложений изменился · подключитесь заново");
            }
        }
    };

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private volatile ParcelFileDescriptor tun;
    private CoreController core;
    private volatile boolean stopping;
    private boolean submitted;
    private String terminalState = "idle";
    private Intent lastStart;
    private boolean reconnectEnabled;
    private int failedChecks, reconnectAttempts;
    private long healthySince = -1, lastHealthyAt = -1;
    private static final int VPN_NOTIFICATION_ID = 40;
    private static final long TRAFFIC_INTERVAL_MS = 2000, TRAFFIC_STALE_MS = 6000;
    // All notification state is main-thread confined except generation (read by worker).
    private volatile long trafficGeneration;
    private boolean trafficPending;
    private McatTrafficRate trafficRate;
    private long trafficUpdatedAt;
    // Native core and sample origin are worker-thread confined. The native API
    // resets counters on read: this worker is its only consumer.
    private long trafficSampleAt;
    private final Runnable trafficTick = this::updateTrafficNotification;
    private final Runnable watchdog = this::checkHealth;
    private final Runnable retry = () -> {
        if (!stopping && lastStart != null) worker.execute(() -> startCore(lastStart));
    };


    @Override public void onCreate() {
        super.onCreate();
        instance = this;
        IntentFilter filter = new IntentFilter();
        filter.addAction(Intent.ACTION_PACKAGE_ADDED);
        filter.addAction(Intent.ACTION_PACKAGE_REMOVED);
        filter.addAction(Intent.ACTION_PACKAGE_REPLACED);
        filter.addDataScheme("package");
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(packageChanges, filter, Context.RECEIVER_NOT_EXPORTED);
        else registerReceiver(packageChanges, filter);
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        final boolean alwaysOn = Build.VERSION.SDK_INT >= 29 && isAlwaysOn();
        final boolean systemStart = intent == null || VpnService.SERVICE_INTERFACE.equals(intent.getAction());
        if ((systemStart && !alwaysOn) || (intent != null && "stop".equals(intent.getAction()))) {
            requestStop();
            return START_NOT_STICKY;
        }
        if (submitted) return alwaysOn ? START_STICKY : START_NOT_STICKY;
        submitted = true;
        try {
            startForeground(VPN_NOTIFICATION_ID, notification());
        } catch (RuntimeException error) {
            finish("error: Не удалось запустить фоновую службу Android VPN");
            return START_NOT_STICKY;
        }
        if (systemStart) intent = TileConfig.load(this);
        if (intent == null) {
            finish("error: Для Always-on сначала сохраните профиль MCAT и разблокируйте устройство");
            return START_NOT_STICKY;
        }
        if ("stopping".equals(state) || !"start".equals(intent.getAction())) {
            requestStop();
        } else {
            sessionStartedAt = android.os.SystemClock.elapsedRealtime();
            lastStart = new Intent(intent);
            reconnectEnabled = alwaysOn || intent.getBooleanExtra("reconnect", true);
            state = "starting";
            worker.execute(() -> startCore(lastStart));
        }
        return alwaysOn ? START_STICKY : START_NOT_STICKY;
    }

    private Notification notification() {
        NotificationManager manager = getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(
            "mcat_vpn", "MCAT VPN", NotificationManager.IMPORTANCE_LOW));
        int pendingFlags = PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE;
        PendingIntent open = PendingIntent.getActivity(this, 0,
            new Intent(this, McatActivity.class), pendingFlags);
        PendingIntent stop = PendingIntent.getService(this, 1,
            new Intent(this, McatVpnService.class).setAction("stop"), pendingFlags);
        String title, body;
        switch (state) {
            case "running":
                title = "MCAT VPN · Подключено";
                body = trafficRate != null && android.os.SystemClock.elapsedRealtime() - trafficUpdatedAt <= TRAFFIC_STALE_MS
                    ? trafficRate.notificationText() : "Измерение трафика…";
                break;
            case "reconnecting": title = "MCAT VPN · Переподключение"; body = "Ожидание соединения"; break;
            case "blocked": title = "MCAT VPN · Заблокировано"; body = "Отключите и подключите VPN заново"; break;
            case "stopping": title = "MCAT VPN · Отключение"; body = "Остановка VPN"; break;
            default: title = "MCAT VPN · Подключение"; body = "Запуск защищённого соединения";
        }
        Notification.Builder builder = new Notification.Builder(this, "mcat_vpn")
            .setContentTitle(title)
            .setContentText(body)
            .setCategory(Notification.CATEGORY_SERVICE)
            .setVisibility(Notification.VISIBILITY_PRIVATE)
            .setOnlyAlertOnce(true)
            .setShowWhen(false)
            .setSmallIcon(R.drawable.ic_mcat_mono)
            .setContentIntent(open)
            .setOngoing(true);
        if (!"stopping".equals(state))
            builder.addAction(new Notification.Action.Builder(null, "Отключить", stop).build());
        if (Build.VERSION.SDK_INT >= 31)
            builder.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE);
        return builder.build();
    }

    private void publishNotification() {
        if (instance != this || !submitted) return;
        try {
            NotificationManager manager = getSystemService(NotificationManager.class);
            if (manager != null) manager.notify(VPN_NOTIFICATION_ID, notification());
        } catch (RuntimeException ignored) {
            // Notification permission/OS policy must not tear down the VPN.
        }
    }

    // Called on the main thread at every lifecycle transition; invalidates
    // callbacks queued for the previous core so they cannot resurrect stale rates.
    private void resetTrafficNotification(boolean running) {
        ++trafficGeneration;
        main.removeCallbacks(trafficTick);
        trafficPending = false;
        trafficRate = null;
        trafficUpdatedAt = 0;
        publishNotification();
        if (running && !stopping) main.postDelayed(trafficTick, TRAFFIC_INTERVAL_MS);
    }

    private void updateTrafficNotification() {
        if (instance != this || stopping || !"running".equals(state)) return;
        if (trafficRate != null && android.os.SystemClock.elapsedRealtime() - trafficUpdatedAt > TRAFFIC_STALE_MS) {
            trafficRate = null;
            publishNotification();
        }
        if (!trafficPending) {
            trafficPending = true;
            final long generation = trafficGeneration;
            worker.execute(() -> {
                if (stopping || generation != trafficGeneration || !"running".equals(state)) return;
                McatTrafficRate sample = null;
                long now = android.os.SystemClock.elapsedRealtime();
                try {
                    if (core != null) {
                        String counters = core.queryAllOutboundTrafficStats();
                        now = android.os.SystemClock.elapsedRealtime();
                        if (trafficSampleAt != 0) sample = McatTrafficRate.sample(counters, now - trafficSampleAt);
                        trafficSampleAt = now;
                    }
                } catch (RuntimeException | LinkageError ignored) {
                    trafficSampleAt = 0; // discard the next interval and re-baseline
                }
                final McatTrafficRate result = sample;
                final long sampledAt = now;
                main.post(() -> {
                    if (instance != this || stopping || generation != trafficGeneration || !"running".equals(state)) return;
                    trafficPending = false;
                    trafficRate = result;
                    trafficUpdatedAt = sampledAt;
                    publishNotification();
                });
            });
        }
        main.postDelayed(trafficTick, TRAFFIC_INTERVAL_MS);
    }


    private void configureApplications(Builder builder, int mode, String list) throws Exception {
        if (mode == 0) {
            builder.addDisallowedApplication(getPackageName());
            return;
        }
        JSONArray apps = new JSONArray(list);
        if ((mode != 1 && mode != 2) || apps.length() == 0)
            throw new IllegalArgumentException("Invalid application split");

        if (mode == 1) builder.addDisallowedApplication(getPackageName());
        for (int index = 0; index < apps.length(); index++) {
            String name = apps.getString(index);
            if (name.equals(getPackageName()))
                throw new IllegalArgumentException("MCAT cannot be in the split list");
            try {
                if (mode == 1) builder.addDisallowedApplication(name);
                else builder.addAllowedApplication(name);
            } catch (PackageManager.NameNotFoundException error) {
                throw new MissingApp(name);
            }
        }
    }

    private static final class MissingApp extends Exception {
        private static final long serialVersionUID = 1L;
        MissingApp(String name) { super(name); }
    }

    private McatUidPolicy resolvePolicy(int mode, String list) throws Exception {
        Set<Integer> selected = new HashSet<>();
        if (mode != 0) {
            JSONArray apps = new JSONArray(list);
            for (int i=0; i<apps.length(); i++) {
                try {
                    int uid = getPackageManager().getApplicationInfo(apps.getString(i), 0).uid;
                    String[] shared = getPackageManager().getPackagesForUid(uid);
                    if (shared == null || shared.length != 1 || !shared[0].equals(apps.getString(i)))
                        throw new IllegalStateException("Ambiguous/shared UID");
                    selected.add(uid);
                }
                catch (PackageManager.NameNotFoundException e) { throw new MissingApp(apps.getString(i)); }
            }
        }
        return new McatUidPolicy(mode, Process.myUid(), selected);
    }

    private long connectionPolicy(McatUidPolicy policy, String network, String srcIP,
                                  long srcPort, String destIP, long destPort) {
        if (stopping || policyInvalidated || Build.VERSION.SDK_INT < 29 ||
            srcPort <= 0 || srcPort > 65535 || destPort <= 0 || destPort > 65535) return McatUidPolicy.DENY;
        int protocol = "tcp".equals(network) ? OsConstants.IPPROTO_TCP :
            "udp".equals(network) ? OsConstants.IPPROTO_UDP : -1;
        if (protocol < 0) return McatUidPolicy.DENY;
        try {
            ConnectivityManager cm = getSystemService(ConnectivityManager.class);
            if (cm == null) return McatUidPolicy.DENY;
            int uid = cm.getConnectionOwnerUid(protocol,
                new InetSocketAddress(InetAddresses.parseNumericAddress(srcIP), (int)srcPort),
                new InetSocketAddress(InetAddresses.parseNumericAddress(destIP), (int)destPort));
            return policyInvalidated || stopping ? McatUidPolicy.DENY : policy.classify(uid);
        } catch (RuntimeException error) { return McatUidPolicy.DENY; }
    }

    private void startCore(Intent intent) {
        try {
            if (stopping) return;
            if (Build.VERSION.SDK_INT < 29) throw new IllegalStateException("Strict isolation requires Android 10");
            if (policyInvalidated) throw new IllegalStateException("Application policy invalidated");
            proxySecret = "";
            activeSplitMode = intent.getIntExtra("splitMode", 0);
            final McatUidPolicy policy = resolvePolicy(activeSplitMode, intent.getStringExtra("apps"));
            final String secret = McatCoreConfig.newSecret();
            JSONObject hardened = McatCoreConfig.harden(intent.getStringExtra("config"), secret);
            if (isLockdownEnabled()) {
                if (activeSplitMode != 0) throw new IllegalStateException("Lockdown requires no application split");
                JSONArray outbounds = hardened.getJSONArray("outbounds");
                for (int i = 0; i < outbounds.length(); ++i)
                    if ("freedom".equals(outbounds.getJSONObject(i).optString("protocol")))
                        throw new IllegalStateException("Lockdown requires no direct domain split");
            }
            String config = hardened.toString();
            JSONArray inbounds = new JSONObject(config).getJSONArray("inbounds");
            int mtu = 1400;
            for (int index = 0; index < inbounds.length(); index++) {
                JSONObject inbound = inbounds.getJSONObject(index);
                if ("tun".equals(inbound.getString("protocol")))
                    mtu = inbound.getJSONObject("settings").getInt("mtu");
            }

            Builder builder = new Builder().setSession("MCAT").setMtu(mtu)
                .addAddress("172.29.100.1", 30).addAddress("fd43:4d43:4154::1", 64)
                .addRoute("0.0.0.0", 0).addRoute("::", 0)
                .addDnsServer("1.1.1.1").addDnsServer("9.9.9.9");
            configureApplications(builder, activeSplitMode, intent.getStringExtra("apps"));
            if (stopping) return;
            // Keep the old interface open during retry until replacement is established.
            ParcelFileDescriptor replacement = builder.establish();
            if (replacement == null) throw new IllegalStateException("TUN permission revoked");
            ParcelFileDescriptor previous = tun;
            tun = replacement;
            if (previous != null) previous.close();
            if (stopping) return;

            Libv2ray.initCoreEnv(getFilesDir().getAbsolutePath(), "");
            core = Libv2ray.newCoreController(new CoreCallbackHandler() {
                public long startup() { return 0; }
                public long shutdown() { return 0; }
                public long onEmitStatus(long code, String message) { return 0; }
            });
            core.registerProcessFinder((network, srcIP, srcPort, destIP, destPort) ->
                connectionPolicy(policy, network, srcIP, srcPort, destIP, destPort));
            if (stopping || policyInvalidated) throw new IllegalStateException("Policy invalidated");
            core.startLoop(config, tun.getFd());
            // Discard startup traffic and establish a monotonic baseline.
            trafficSampleAt = 0;
            try {
                core.queryAllOutboundTrafficStats();
                trafficSampleAt = android.os.SystemClock.elapsedRealtime();
            } catch (RuntimeException | LinkageError ignored) { /* stats are optional for VPN operation */ }
            if (stopping || policyInvalidated) throw new IllegalStateException("Policy invalidated");
            proxySecret = secret;
            main.post(() -> {
                if (!stopping && !policyInvalidated && !"blocked".equals(state)) {
                    state = "running";
                    resetTrafficNotification(true);
                    failedChecks = 0;
                    healthySince = lastHealthyAt = -1;
                    clearHealth();
                    scheduleHealth(0);
                }
            });
        } catch (MissingApp error) {
            main.post(() -> holdBlocked("error: Приложение недоступно: " + error.getMessage()));
        } catch (Exception | LinkageError error) {
            Log.e("MCAT", "VPN startup failed (" + error.getClass().getSimpleName() + ")");
            main.post(() -> {
                if (reconnectEnabled && reconnectAttempts > 0) scheduleRecovery();
                else holdBlocked("error: Не удалось запустить Xray/TUN на Android");
            });
        }
    }

    // Run checks on the service worker, independent of the Qt Activity.
    // Never use the system proxy or treat a successful TCP handshake as healthy.
    private void scheduleHealth(long delay) {
        main.removeCallbacks(watchdog);
        if (!stopping && !policyInvalidated && "running".equals(state)) main.postDelayed(watchdog, delay);
    }

    private void checkHealth() {
        if (stopping || policyInvalidated || healthPending || !"running".equals(state)) return;
        final String secret = proxySecret;
        if (secret.isEmpty()) return;
        healthPending = true;
        worker.execute(() -> {
            // Prefer a verified IPv4 response: one request gives health, RTT and exit IP.
            if (stopping || policyInvalidated || !secret.equals(proxySecret)) return;
            McatProxyProbe.Result ip = McatProxyProbe.probe(secret, true);
            McatProxyProbe.Result fallback = null;
            if (!ip.ok && !stopping && !policyInvalidated && secret.equals(proxySecret))
                fallback = McatProxyProbe.probe(secret, false);
            final McatProxyProbe.Result gstatic = fallback;
            main.post(() -> {
                if (instance != this || stopping || policyInvalidated || !"running".equals(state) || !secret.equals(proxySecret)) return;
                healthPending = false;
                final boolean ok = ip.ok || (gstatic != null && gstatic.ok);
                final McatProxyProbe.Result successful = ip.ok ? ip : gstatic;
                try {
                    JSONObject result = new JSONObject();
                    result.put("sequence", ++healthSequence).put("ok", ok)
                        .put("latencyMs", ok ? successful.latencyMs : -1)
                        .put("ip", ip.ok ? ip.ip : "")
                        .put("detail", ip.ok ? "api.ipify.org · " + ip.detail() :
                            (ok ? "www.gstatic.com · " + successful.detail() :
                                "api.ipify.org · " + ip.detail() + " / www.gstatic.com · " +
                                (gstatic == null ? "not checked" : gstatic.detail())));
                    healthResult = result.toString();
                } catch (Exception error) { healthResult = ""; }
                if (ok) {
                    failedChecks = 0;
                    long now = android.os.SystemClock.elapsedRealtime();
                    if (healthySince < 0 || lastHealthyAt < 0 || now - lastHealthyAt > 40000) healthySince = now;
                    lastHealthyAt = now;
                    if (now - healthySince >= 60000) reconnectAttempts = 0;
                } else {
                    healthySince = lastHealthyAt = -1;
                    if (reconnectEnabled && ++failedChecks >= 3) { scheduleRecovery(); return; }
                }
                scheduleHealth(10000);
            });
        });
    }

    private void scheduleRecovery() {
        if (stopping || policyInvalidated || "blocked".equals(state) || !reconnectEnabled) return;
        clearHealth();
        main.removeCallbacks(retry);
        if (reconnectAttempts >= 6) {
            holdBlocked("error: Переподключение остановлено · подключитесь вручную");
            return;
        }
        state = "reconnecting";
        resetTrafficNotification(false);
        long delay = Math.min(60, 2L << reconnectAttempts++) * 1000;
        worker.execute(() -> {
            boolean stopped = cleanup(false);
            main.post(() -> {
                if (!stopping && !policyInvalidated && !"blocked".equals(state) && stopped) main.postDelayed(retry, delay);
                else if (!stopping) holdBlocked("error: Не удалось безопасно остановить Xray");
            });
        });
    }

    private boolean cleanup(boolean closeTun) {
        trafficSampleAt = 0;
        proxySecret = "";
        boolean stopped = true;
        try {
            if (core != null) {
                core.stopLoop();
                core.registerProcessFinder(null);
            }
        } catch (Exception | LinkageError error) {
            stopped = false;
            Log.w("MCAT", "Xray shutdown failed");
        } finally {
            if (stopped) core = null;
            if (closeTun && tun != null) {
                try { tun.close(); }
                catch (IOException error) { Log.w("MCAT", "TUN close failed"); }
                tun = null;
            }
        }
        return stopped;
    }

    // Keep an established TUN while failed/reconfigured. Without OS Lockdown,
    // this is best-effort: a killed process or revoked VPN can remove the TUN.
    private void holdBlocked(String result) {
        if (stopping || "blocked".equals(state)) return;
        if (tun == null) { finish(result); return; }
        policyInvalidated = true;
        proxySecret = "";
        clearHealth();
        main.removeCallbacks(retry);
        state = "blocked";
        resetTrafficNotification(false);
        worker.execute(() -> {
            if (!cleanup(false)) Log.w("MCAT", "Native stop incomplete; OS lockdown recommended");
        });
    }
    private void finish(String result) {
        if (stopping) return;
        stopping = true;
        proxySecret = "";
        clearHealth();
        main.removeCallbacks(retry);
        terminalState = result;
        state = "stopping";
        resetTrafficNotification(false);
        worker.execute(() -> {
            cleanup(true);
            main.post(() -> {
                stopForeground(STOP_FOREGROUND_REMOVE);
                stopSelf();
            });
        });
    }

    public void requestStop() {
        main.post(() -> finish("idle"));
    }

    @Override public void onRevoke() {
        requestStop();
    }

    @Override public void onDestroy() {
        unregisterReceiver(packageChanges);
        stopping = true;
        ++trafficGeneration;
        main.removeCallbacks(trafficTick);
        trafficPending = false;
        trafficRate = null;
        stopForeground(STOP_FOREGROUND_REMOVE);
        proxySecret = "";
        clearHealth();
        main.removeCallbacks(retry);
        state = "stopping";
        worker.execute(() -> {
            cleanup(true);
            main.post(() -> {
                if (instance == this) {
                    instance = null;
                    sessionStartedAt = 0;
                    state = terminalState;
                }
            });
        });
        worker.shutdown();
        super.onDestroy();
    }
}
