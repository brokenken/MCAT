package org.mcat.vpn;

import java.util.Locale;
import java.util.regex.Pattern;

/** Private Xray outbound counter sample. No socket, log or disk storage. */
final class McatTrafficRate {
    private static final Pattern VPN_TAG = Pattern.compile("mcat-route-[0-9]+");
    final double downBytesPerSecond, upBytesPerSecond;

    private McatTrafficRate(double down, double up) {
        downBytesPerSecond = down;
        upBytesPerSecond = up;
    }

    /** QueryAllOutboundTrafficStats() returns and resets byte counters.
     * Only count VPN outbounds; never add direct, DNS or blackhole traffic.
     * An empty result after a successful core startup means no recorded bytes.
     * Return null for an invalid sample rather than displaying a fake zero. */
    static McatTrafficRate sample(String counters, long elapsedMillis) {
        if (counters == null || elapsedMillis <= 0) return null;
        double down = 0, up = 0;
        for (String entry : counters.split(";", -1)) {
            if (entry.isEmpty()) continue;
            String[] fields = entry.split(",", -1);
            if (fields.length != 3) return null;
            if (!VPN_TAG.matcher(fields[0]).matches()) continue;
            long bytes;
            try { bytes = Long.parseLong(fields[2]); }
            catch (NumberFormatException e) { return null; }
            if (bytes < 0) return null;
            switch (fields[1]) {
                case "downlink": down += bytes; break;
                case "uplink": up += bytes; break;
                default: return null;
            }
        }
        return new McatTrafficRate(down * 1000.0 / elapsedMillis, up * 1000.0 / elapsedMillis);
    }

    static String format(double rate) {
        if (!Double.isFinite(rate) || rate < 0) return "—";
        if (rate < 1024) return String.format(Locale.ROOT, "%.0f Б/с", Math.floor(rate));
        if (rate < 1048576) return String.format(Locale.ROOT, "%.1f КиБ/с", rate / 1024);
        if (rate < 1073741824) return String.format(Locale.ROOT, "%.1f МиБ/с", rate / 1048576);
        return String.format(Locale.ROOT, "%.1f ГиБ/с", rate / 1073741824);
    }

    String notificationText() {
        return "↓ " + format(downBytesPerSecond) + "  ↑ " + format(upBytesPerSecond);
    }
}
