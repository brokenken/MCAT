package org.mcat.vpn;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.VpnService;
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

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private ParcelFileDescriptor tun;
    private CoreController core;
    private volatile boolean stopping;
    private boolean submitted;
    private String terminalState = "idle";

    @Override public void onCreate() {
        super.onCreate();
        instance = this;
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent == null || "stop".equals(intent.getAction())) {
            requestStop();
            return START_NOT_STICKY;
        }
        if (submitted) return START_NOT_STICKY;
        submitted = true;
        try {
            startForeground(40, notification());
        } catch (RuntimeException error) {
            finish("error: Не удалось запустить фоновую службу Android VPN");
            return START_NOT_STICKY;
        }
        if ("stopping".equals(state) || !"start".equals(intent.getAction())) {
            requestStop();
        } else {
            worker.execute(() -> startCore(intent));
        }
        return START_NOT_STICKY;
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
        return new Notification.Builder(this, "mcat_vpn")
            .setContentTitle("MCAT VPN")
            .setSmallIcon(android.R.drawable.ic_lock_lock)
            .setContentIntent(open)
            .setOngoing(true)
            .addAction(new Notification.Action.Builder(null, "Отключить", stop).build())
            .build();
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

    private void startCore(Intent intent) {
        try {
            if (stopping) return;
            String config = intent.getStringExtra("config");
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
            configureApplications(builder, intent.getIntExtra("splitMode", 0), intent.getStringExtra("apps"));
            if (stopping) return;
            tun = builder.establish();
            if (tun == null) throw new IllegalStateException("TUN permission revoked");
            if (stopping) return;

            Libv2ray.initCoreEnv(getFilesDir().getAbsolutePath(), "");
            core = Libv2ray.newCoreController(new CoreCallbackHandler() {
                public long startup() { return 0; }
                public long shutdown() { return 0; }
                public long onEmitStatus(long code, String message) { return 0; }
            });
            core.startLoop(config, tun.getFd());
            main.post(() -> {
                if (!stopping) state = "running";
            });
        } catch (MissingApp error) {
            main.post(() -> finish("error: Приложение недоступно: " + error.getMessage()));
        } catch (Exception | LinkageError error) {
            Log.e("MCAT", "VPN startup failed (" + error.getClass().getSimpleName() + ")");
            main.post(() -> finish("error: Не удалось запустить Xray/TUN на Android"));
        }
    }

    private void cleanup() {
        try {
            if (core != null) core.stopLoop();
        } catch (Exception | LinkageError error) {
            Log.w("MCAT", "Xray shutdown failed");
        } finally {
            core = null;
            if (tun != null) {
                try {
                    tun.close();
                } catch (IOException error) {
                    Log.w("MCAT", "TUN close failed");
                }
                tun = null;
            }
        }
    }

    private void finish(String result) {
        if (stopping) return;
        stopping = true;
        terminalState = result;
        state = "stopping";
        worker.execute(() -> {
            cleanup();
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
        stopping = true;
        state = "stopping";
        worker.execute(() -> {
            cleanup();
            main.post(() -> {
                if (instance == this) {
                    instance = null;
                    state = terminalState;
                }
            });
        });
        worker.shutdown();
        super.onDestroy();
    }
}
