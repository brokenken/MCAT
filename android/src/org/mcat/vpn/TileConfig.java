package org.mcat.vpn;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.Base64;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

/** Private, authenticated encrypted snapshot of the current C++ VPN options. */
final class TileConfig {
    private static final String PREFS = "mcat_tile_v1";
    private static final String KEY = "sealed";
    private static final int MAX_BYTES = 512 * 1024;

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    static synchronized boolean clear(Context context) {
        return prefs(context).edit().remove(KEY).commit();
    }

    static synchronized boolean save(Context context, String config, int mode, String apps, boolean reconnect) {
        if (config == null || config.isEmpty()) return clear(context);
        try {
            JSONObject payload = new JSONObject();
            payload.put("version", 1);
            payload.put("config", config);
            payload.put("mode", mode);
            payload.put("apps", new JSONArray(apps));
            payload.put("reconnect", reconnect);
            byte[] data = payload.toString().getBytes(StandardCharsets.UTF_8);
            if (data.length > MAX_BYTES || mode < 0 || mode > 2) throw new IllegalArgumentException();
            String sealed = SecretStore.transform(Base64.encodeToString(data, Base64.NO_WRAP), true);
            if (!sealed.isEmpty() && prefs(context).edit().putString(KEY, sealed).commit()) return true;
        } catch (Exception error) { /* Do not log credentials. */ }
        clear(context); // Never knowingly keep a previous route after a failed update.
        return false;
    }

    static synchronized Intent load(Context context) {
        try {
            String sealed = prefs(context).getString(KEY, "");
            if (sealed.isEmpty() || sealed.length() > 2 * MAX_BYTES) return null;
            String decoded = SecretStore.transform(sealed, false);
            if (decoded.isEmpty()) return null;
            JSONObject payload = new JSONObject(new String(Base64.decode(decoded, Base64.NO_WRAP), StandardCharsets.UTF_8));
            if (payload.getInt("version") != 1) return null;
            String config = payload.getString("config");
            int mode = payload.getInt("mode");
            if (mode < 0 || mode > 2 || config.isEmpty()) return null;
            JSONObject parsed = new JSONObject(config);
            if (parsed.getJSONArray("inbounds").length() == 0 || parsed.getJSONArray("outbounds").length() == 0) return null;
            return new Intent(context, McatVpnService.class).setAction("start")
                .putExtra("config", config).putExtra("splitMode", mode)
                .putExtra("apps", payload.getJSONArray("apps").toString())
                .putExtra("reconnect", payload.getBoolean("reconnect"));
        } catch (Exception error) { return null; }
    }
}
