package org.mcat.vpn;

import android.app.Activity;
import android.content.Intent;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.net.VpnService;
import android.os.Bundle;
import java.text.Collator;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONObject;
import org.qtproject.qt.android.bindings.QtActivity;

public class McatActivity extends QtActivity {
    private static volatile McatActivity instance;
    private static final int VPN_REQUEST = 4100;
    private static final int VPN_NOTIFICATION_REQUEST = 4101;
    private static final Object probeLock = new Object();
    private static boolean routeProbeActive;
    private Intent pendingStart;
    private boolean awaitingPermission;
    private static volatile long tileStartUntil;
    static void requestTileStart() { tileStartUntil = android.os.SystemClock.elapsedRealtime() + 30000; }
    public static boolean consumeTileStart() {
        long until = tileStartUntil;
        tileStartUntil = 0;
        return until > android.os.SystemClock.elapsedRealtime();
    }


    // Called by the C++ controller after reading or saving the current settings.
    public static boolean saveTileConfig(String config, int splitMode, String apps, boolean reconnect) {
        McatActivity activity = instance;
        return activity != null && TileConfig.save(activity.getApplicationContext(), config, splitMode, apps, reconnect);
    }

    enum TileStart { STARTED, NEED_SETUP, NEED_PERMISSION, BUSY, ERROR }

    // No Qt Activity is required for a user-initiated foreground service start.
    static TileStart startFromTile(Context context) {
        synchronized (probeLock) {
            String state = McatVpnService.state;
            if (routeProbeActive || McatVpnService.instance != null ||
                    (!"idle".equals(state) && !state.startsWith("error:"))) return TileStart.BUSY;
            Intent start = TileConfig.load(context);
            if (start == null) return TileStart.NEED_SETUP;
            try {
                if (VpnService.prepare(context) != null) return TileStart.NEED_PERMISSION;
                McatVpnService.state = "starting";
                tileStartUntil = 0;
                context.startForegroundService(start);
                return TileStart.STARTED;
            } catch (RuntimeException error) {
                McatVpnService.state = "error: Не удалось запустить VPN из шторки";
                return TileStart.ERROR;
            }
        }
    }

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        instance = this;
        // A tile/always-on start can occur without an Activity. Offer the
        // permission when the user next opens an already active MCAT.
        if (McatVpnService.instance != null) maybeRequestVpnNotifications();
    }

    @Override public void onDestroy() {
        if (instance == this) {
            instance = null;
            if (pendingStart != null) McatVpnService.state = "idle";
        }
        super.onDestroy();
    }

    public static void requestStart(String config, int splitMode, String apps, boolean reconnect) {
        McatActivity activity = instance;
        if (activity == null) {
            McatVpnService.state = "error: Android Activity недоступна";
            return;
        }

        synchronized (probeLock) {
            String state = McatVpnService.state;
            if (routeProbeActive) {
                McatVpnService.state = "error: Дождитесь окончания HTTPS-проверки";
                return;
            }
            if (McatVpnService.instance != null || (!"idle".equals(state) && !state.startsWith("error:"))) return;
            McatVpnService.state = "starting";
        }
        activity.runOnUiThread(() -> activity.prepareVpn(config, splitMode, apps, reconnect));
    }

    private void prepareVpn(String config, int splitMode, String apps, boolean reconnect) {
        if (instance != this || awaitingPermission || McatVpnService.instance != null) {
            McatVpnService.state = "error: Android VPN ещё занят";
            return;
        }

        pendingStart = new Intent(this, McatVpnService.class).setAction("start")
            .putExtra("config", config).putExtra("splitMode", splitMode).putExtra("apps", apps).putExtra("reconnect", reconnect);
        try {
            Intent permission = VpnService.prepare(this);
            if (permission == null) {
                launchVpn();
            } else {
                startActivityForResult(permission, VPN_REQUEST);
                awaitingPermission = true;
            }
        } catch (RuntimeException error) {
            pendingStart = null;
            McatVpnService.state = "error: Не удалось запустить Android VPN";
        }
    }

    private void launchVpn() {
        Intent start = pendingStart;
        pendingStart = null;
        if (start != null) {
            startForegroundService(start);
            maybeRequestVpnNotifications();
        }
    }

    private void maybeRequestVpnNotifications() {
        if (android.os.Build.VERSION.SDK_INT < 33 ||
            checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) return;
        android.content.SharedPreferences prefs = getSharedPreferences("mcat_notification_permission", MODE_PRIVATE);
        if (prefs.getBoolean("asked", false)) return;
        // Never block VPN startup on a notification permission decision.
        try {
            requestPermissions(new String[]{android.Manifest.permission.POST_NOTIFICATIONS}, VPN_NOTIFICATION_REQUEST);
            prefs.edit().putBoolean("asked", true).apply();
        } catch (RuntimeException ignored) { /* user may grant it later in system Settings */ }
    }

    @Override public void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != VPN_REQUEST) return;
        awaitingPermission = false;
        if (pendingStart == null) return;
        if (result != Activity.RESULT_OK) {
            pendingStart = null;
            McatVpnService.state = "error: Android VPN не получил разрешение";
            return;
        }
        try {
            launchVpn();
        } catch (RuntimeException error) {
            McatVpnService.state = "error: Не удалось запустить службу Android VPN";
        }
    }

    public static void requestStop() {
        tileStartUntil = 0;
        McatActivity activity = instance;
        if (activity == null) {
            McatVpnService service = McatVpnService.instance;
            if (service != null) service.requestStop();
            else if ("starting".equals(McatVpnService.state)) McatVpnService.state = "stopping";
            return;
        }
        activity.runOnUiThread(() -> {
            if (activity.pendingStart != null) {
                activity.pendingStart = null;
                McatVpnService.state = "idle";
                return;
            }
            McatVpnService service = McatVpnService.instance;
            if (service != null) {
                service.requestStop();
            } else if ("starting".equals(McatVpnService.state)) {
                // startForegroundService was called, but onStartCommand has not run yet.
                McatVpnService.state = "stopping";
            }
        });
    }

    public static String updateDirectory() {
        McatActivity activity = instance;
        return activity == null ? "" : new java.io.File(activity.getCacheDir(), "updates").getPath();
    }

    public static boolean verifyReleaseSignature(String modulus, String message, String signature) {
        return McatUpdatePolicy.verify(modulus, message, signature);
    }
    private static byte[][] signerBytes(android.content.pm.SigningInfo info) {
        if (info == null) return null;
        android.content.pm.Signature[] signatures = info.getApkContentsSigners();
        if (signatures == null) return null;
        byte[][] result = new byte[signatures.length][];
        for (int i = 0; i < signatures.length; ++i) result[i] = signatures[i].toByteArray();
        return result;
    }
    public static String installUpdate(String path) {
        McatActivity activity = instance;
        if (activity == null) return "Откройте MCAT и повторите установку";
        try {
            PackageManager manager = activity.getPackageManager();
            android.content.pm.PackageInfo apk = manager.getPackageArchiveInfo(path, PackageManager.GET_SIGNING_CERTIFICATES);
            if (apk == null || !activity.getPackageName().equals(apk.packageName))
                return "Пакет не принадлежит MCAT";
            android.content.pm.PackageInfo installed = manager.getPackageInfo(activity.getPackageName(), PackageManager.GET_SIGNING_CERTIFICATES);
            if (!McatUpdatePolicy.eligible(installed.getLongVersionCode(), apk.getLongVersionCode(), signerBytes(installed.signingInfo), signerBytes(apk.signingInfo)))
                return "Подпись APK не совпадает или версия не новее установленной";
            if (!manager.canRequestPackageInstalls()) {
                activity.startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    android.net.Uri.parse("package:" + activity.getPackageName())));
                return "Разрешите установку из MCAT, вернитесь и нажмите «Установить»";
            }
            android.net.Uri uri = UpdateProvider.getUriForFile(activity,
                activity.getPackageName() + ".updates", new java.io.File(path));
            activity.startActivity(new Intent(Intent.ACTION_VIEW)
                .setDataAndType(uri, "application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
            return "Проверьте запрос системного установщика";
        } catch (Exception error) {
            return "Не удалось открыть системный установщик";
        }
    }

    // Called on a Qt worker thread. The library creates and closes a standalone
    // Xray instance internally; no Android VPN permission or TUN is needed.
    public static long measureRouteDelay(String config, String url) {
        McatActivity activity = instance;
        synchronized (probeLock) {
            String state = McatVpnService.state;
            if (activity == null || routeProbeActive || McatVpnService.instance != null ||
                    (!"idle".equals(state) && !state.startsWith("error:"))) return -1;
            routeProbeActive = true;
        }
        try {
            libv2ray.Libv2ray.initCoreEnv(activity.getFilesDir().getAbsolutePath(), "");
            return libv2ray.Libv2ray.measureOutboundDelay(config, url);
        } catch (Exception | LinkageError error) {
            return -1;
        } finally {
            synchronized (probeLock) { routeProbeActive = false; }
        }
    }

    public static long sessionSeconds() {
        long start = McatVpnService.sessionStartedAt;
        return start == 0 ? 0 : Math.max(0, (android.os.SystemClock.elapsedRealtime() - start) / 1000);
    }

    public static String vpnState() {
        return McatVpnService.state;
    }

    public static String installedApps() {
        McatActivity activity = instance;
        if (activity == null) return "[]";
        PackageManager manager = activity.getPackageManager();
        Intent launcher = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
        ArrayList<ResolveInfo> entries = new ArrayList<>(manager.queryIntentActivities(launcher, 0));
        Collator order = Collator.getInstance();
        entries.sort((a, b) -> order.compare(a.loadLabel(manager).toString(), b.loadLabel(manager).toString()));
        JSONArray apps = new JSONArray();
        Set<String> seen = new HashSet<>();
        for (ResolveInfo entry : entries) {
            String name = entry.activityInfo.packageName;
            if (name.equals(activity.getPackageName()) || !seen.add(name)) continue;
            JSONObject app = new JSONObject();
            try {
                app.put("name", name);
                app.put("label", entry.loadLabel(manager).toString());
                apps.put(app);
            } catch (org.json.JSONException error) {
                throw new IllegalStateException(error);
            }
        }
        return apps.toString();
    }
}
