package org.mcat.vpn;
import org.json.*;
public class McatCoreConfigTest {
    private static void check(boolean b) { if (!b) throw new AssertionError("Core config assertion"); }
    private static String fixture = """
      {"inbounds":[{"tag":"mcat-http","protocol":"http","port":10809},{"tag":"mcat-socks","protocol":"socks","port":10808},{"tag":"mcat-tun","protocol":"tun","settings":{"mtu":1400}}],
       "outbounds":[{"tag":"mcat-route-0","protocol":"vless"},{"tag":"mcat-block","protocol":"blackhole"}],"metrics":{"listen":"127.0.0.1:11090"},
       "routing":{"rules":[{"type":"field","inboundTag":["mcat-tun"],"port":"53","outboundTag":"mcat-dns"},
       {"type":"field","inboundTag":["mcat-dns-upstream"],"outboundTag":"mcat-route-0"},
       {"type":"field","inboundTag":["mcat-http","mcat-socks","mcat-tun"],"domain":["domain:ru"],"outboundTag":"mcat-direct"},
       {"type":"field","inboundTag":["mcat-tun"],"network":"udp","port":"443","outboundTag":"mcat-block"},
       {"type":"field","inboundTag":["mcat-http","mcat-socks","mcat-tun"],"balancerTag":"mcat-auto"},
       {"type":"field","network":"tcp,udp","outboundTag":"mcat-block"}]}}
      """;
    public static void main(String[] args) throws Exception {
        String secret = McatCoreConfig.newSecret();
        check(secret.matches("[0-9a-f]{64}") && !secret.equals(McatCoreConfig.newSecret()));
        JSONObject c = McatCoreConfig.harden(fixture, secret);
        JSONArray in = c.getJSONArray("inbounds"), out = c.getJSONArray("outbounds");
        check(in.length() == 2 && !c.has("metrics") && !c.has("api"));
        check(c.has("stats"));
        JSONObject system = c.getJSONObject("policy").getJSONObject("system");
        check(system.getBoolean("statsOutboundUplink") && system.getBoolean("statsOutboundDownlink"));
        JSONObject http = in.getJSONObject(1);
        check(http.getString("listen").equals("127.0.0.1") && http.getInt("port") == 10809);
        check(http.getJSONObject("settings").getJSONArray("accounts").getJSONObject(0).getString("pass").equals(secret));
        check(out.getJSONObject(0).getString("protocol").equals("blackhole"));
        JSONArray rules = c.getJSONObject("routing").getJSONArray("rules");
        int tunCount = 0;
        for(int i=0;i<rules.length();i++) {
            JSONObject r = rules.getJSONObject(i); JSONArray tags = r.optJSONArray("inboundTag");
            if (tags == null) { check(r.getString("outboundTag").equals("mcat-block")); continue; }
            for(int j=0;j<tags.length();j++) {
                check(!tags.getString(j).equals("mcat-socks"));
                if (tags.getString(j).equals("mcat-http")) check(!"mcat-direct".equals(r.optString("outboundTag")));
                if(tags.getString(j).equals("mcat-tun")) {
                    check(tags.length()==1); tunCount++;
                    if(i == rules.length()-2) check(r.getString("outboundTag").equals("mcat-block"));
                    else check(r.getJSONArray("process").getString(0).equals(Long.toString(McatUidPolicy.ALLOW)));
                }
            }
        }
        check(tunCount == 5 && rules.getJSONObject(0).getString("port").equals("53"));
        for (String invalid : new String[]{fixture.replace("\"mcat-socks\"","\"foreign\""), fixture.replace("\"blackhole\"","\"freedom\""), fixture.replace("\"network\":\"tcp,udp\",\"outboundTag\":\"mcat-block\"","\"network\":\"tcp,udp\",\"outboundTag\":\"mcat-route-0\"")}) {
            boolean rejected = false;
            try { McatCoreConfig.harden(invalid, secret); } catch (Exception ex) { rejected = true; }
            check(rejected);
        }
        boolean rejected = false;
        try { McatCoreConfig.harden(fixture, ""); } catch (Exception ex) { rejected = true; }
        check(rejected);
        System.out.println("McatCoreConfigTest: PASS");
    }
}
