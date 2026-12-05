package org.mcat.vpn;

public final class McatTrafficRateTest {
    private static void check(boolean ok) { if (!ok) throw new AssertionError("Traffic rate assertion"); }
    private static void near(double actual, double expected) { check(Math.abs(actual - expected) < 0.000001); }
    public static void main(String[] args) {
        McatTrafficRate a = McatTrafficRate.sample("mcat-route-0,downlink,2048;mcat-route-2,downlink,4096;" +
            "mcat-route-0,uplink,1024;mcat-direct,downlink,999999;mcat-dns,uplink,9000;mcat-block,downlink,8000;", 2000);
        near(a.downBytesPerSecond, 3072);
        near(a.upBytesPerSecond, 512);
        check(a.notificationText().equals("↓ 3.0 КиБ/с  ↑ 512 Б/с"));
        a = McatTrafficRate.sample("mcat-route-0,downlink,5000;", 5000);
        near(a.downBytesPerSecond, 1000);
        near(a.upBytesPerSecond, 0);
        a = McatTrafficRate.sample("", 2000);
        near(a.downBytesPerSecond, 0); near(a.upBytesPerSecond, 0);
        check(McatTrafficRate.sample(null, 2000) == null);
        check(McatTrafficRate.sample("", 0) == null);
        check(McatTrafficRate.sample("", -1) == null);
        check(McatTrafficRate.sample("broken", 2000) == null);
        check(McatTrafficRate.sample("mcat-route-0,downlink,-1;", 2000) == null);
        check(McatTrafficRate.sample("mcat-route-0,downlink,invalid;", 2000) == null);
        check(McatTrafficRate.sample("mcat-route-0,sideways,5;", 2000) == null);
        a = McatTrafficRate.sample("mcat-route-0,downlink,9223372036854775807;mcat-route-1,downlink,9223372036854775807;", 1000);
        check(Double.isFinite(a.downBytesPerSecond) && a.downBytesPerSecond > Long.MAX_VALUE);
        check(McatTrafficRate.format(1048576).equals("1.0 МиБ/с"));
        check(McatTrafficRate.format(Double.NaN).equals("—"));
        System.out.println("McatTrafficRateTest: PASS");
    }
}
