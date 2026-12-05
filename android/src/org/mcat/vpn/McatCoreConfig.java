package org.mcat.vpn;

import java.security.SecureRandom;
import org.json.JSONArray;
import org.json.JSONObject;

/** Transform the generated config immediately before native core startup.
 * Handles cached configs from older versions as well as current Qt configs.
 * Never writes a session credential to disk or logs it. */
final class McatCoreConfig {
    static final String HTTP = "mcat-http", TUN = "mcat-tun", BLOCK = "mcat-block";
    static final String USER = "mcat";
    static String newSecret() {
        byte[] bytes = new byte[32];
        new SecureRandom().nextBytes(bytes);
        char[] result = new char[64];
        final String hex = "0123456789abcdef";
        for (int i = 0; i < bytes.length; i++) {
            int b = bytes[i] & 255;
            result[2*i] = hex.charAt(b >>> 4);
            result[2*i+1] = hex.charAt(b & 15);
        }
        return new String(result);
    }
    private static JSONArray one(String value) { return new JSONArray().put(value); }
    static JSONObject harden(String raw, String secret) throws Exception {
        if (secret == null || !secret.matches("[0-9a-f]{64}"))
            throw new IllegalArgumentException("Missing session credential");
        JSONObject config = new JSONObject(raw);
        JSONArray oldIn = config.getJSONArray("inbounds");
        JSONArray in = new JSONArray();
        JSONObject http = null;
        for (int i = 0; i < oldIn.length(); i++) {
            JSONObject v = oldIn.getJSONObject(i);
            String tag = v.getString("tag"), protocol = v.getString("protocol");
            if (TUN.equals(tag) && "tun".equals(protocol) && in.length() == 0) in.put(v);
            else if (HTTP.equals(tag) && "http".equals(protocol) && http == null) http = v;
            else if (!"mcat-socks".equals(tag) || !"socks".equals(protocol))
                throw new IllegalArgumentException("Unexpected inbound");
        }
        if (in.length() != 1 || http == null) throw new IllegalArgumentException("Missing TUN/HTTP template");
        // Recreate rather than trust listen, authentication, or inherited settings.
        JSONObject securedHttp = new JSONObject().put("tag", HTTP).put("listen", "127.0.0.1")
            .put("port", 10809).put("protocol", "http").put("settings", new JSONObject()
                .put("accounts", new JSONArray().put(new JSONObject().put("user", USER).put("pass", secret))));
        in.put(securedHttp);
        config.put("inbounds", in);
        config.remove("metrics");
        config.remove("api");
        // Private JNI counter reader only. No metrics/API listener is restored.
        config.put("stats", new JSONObject());
        JSONObject policy = config.optJSONObject("policy");
        if (policy == null) policy = new JSONObject();
        JSONObject system = policy.optJSONObject("system");
        if (system == null) system = new JSONObject();
        system.put("statsOutboundUplink", true).put("statsOutboundDownlink", true);
        policy.put("system", system);
        config.put("policy", policy);
        // Make an unmatched connection fail closed, including non-TCP/UDP.
        JSONArray oldOut = config.getJSONArray("outbounds"), out = new JSONArray();
        int blocks = 0;
        for (int i = 0; i < oldOut.length(); i++) {
            JSONObject v = oldOut.getJSONObject(i);
            if (BLOCK.equals(v.getString("tag"))) {
                if (!"blackhole".equals(v.getString("protocol"))) throw new IllegalArgumentException("Invalid block outbound");
                out.put(v); blocks++;
            }
        }
        if (blocks != 1) throw new IllegalArgumentException("Missing/duplicate block outbound");
        for (int i = 0; i < oldOut.length(); i++) {
            JSONObject v = oldOut.getJSONObject(i);
            if (!BLOCK.equals(v.getString("tag"))) out.put(v);
        }
        config.put("outbounds", out);
        JSONObject routing = config.getJSONObject("routing");
        JSONArray oldRules = routing.getJSONArray("rules"), rules = new JSONArray();
        for (int i = 0; i < oldRules.length(); i++) {
            JSONObject rule = oldRules.getJSONObject(i);
            JSONArray tags = rule.optJSONArray("inboundTag");
            if (tags == null) {
                if (!BLOCK.equals(rule.optString("outboundTag")) || rule.has("balancerTag"))
                    throw new IllegalArgumentException("Unscoped non-blocking rule");
                // Recreate final catch-all below, so no earlier fallback can shadow policy.
                continue;
            }
            boolean tun = false;
            JSONArray other = new JSONArray();
            for (int j = 0; j < tags.length(); j++) {
                String tag = tags.getString(j);
                if (TUN.equals(tag)) tun = true;
                else if (HTTP.equals(tag)) {
                    if (!"mcat-direct".equals(rule.optString("outboundTag"))) other.put(tag);
                } else if ("mcat-dns-upstream".equals(tag)) other.put(tag);
                else if (!"mcat-socks".equals(tag)) throw new IllegalArgumentException("Unexpected routing tag");
            }
            if (tun) {
                JSONObject scoped = new JSONObject(rule.toString());
                scoped.put("inboundTag", one(TUN));
                scoped.put("process", one(Long.toString(McatUidPolicy.ALLOW)));
                rules.put(scoped);
            }
            if (other.length() > 0) {
                JSONObject scoped = new JSONObject(rule.toString());
                scoped.put("inboundTag", other);
                rules.put(scoped);
            }
        }
        rules.put(new JSONObject().put("type", "field").put("inboundTag", one(TUN)).put("outboundTag", BLOCK));
        rules.put(new JSONObject().put("type", "field").put("network", "tcp,udp").put("outboundTag", BLOCK));
        routing.put("rules", rules);
        // Never allow Android debug logging to record proxy credentials or destinations.
        config.put("log", new JSONObject().put("loglevel", "warning").put("access", "none"));
        return config;
    }
}
