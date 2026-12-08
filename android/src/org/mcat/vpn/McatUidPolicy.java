package org.mcat.vpn;

import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

/** Policy independent of Android so the exact decision logic can run in CI. */
final class McatUidPolicy {
    // AndroidLibXrayLite’s ConnectionOwner API exposes the returned number as a process name.
    // This is a private routing token, not a real Android UID.
    static final long ALLOW = 2147483647L;
    static final long DENY = -1L;
    private final int mode, self;
    private final Set<Integer> selected;

    McatUidPolicy(int mode, int self, Set<Integer> selected) {
        if (mode < 0 || mode > 2 || self <= 0 || selected == null ||
            (mode != 0 && selected.isEmpty()) || selected.contains(self) ||
            selected.stream().anyMatch(uid -> uid == null || uid <= 0 || uid == ALLOW))
            throw new IllegalArgumentException("Invalid UID policy");
        this.mode = mode;
        this.self = self;
        this.selected = Collections.unmodifiableSet(new HashSet<>(selected));
    }

    long classify(int uid) {
        if (uid <= 0 || uid == self || uid == ALLOW) return DENY;
        if (mode == 1 && selected.contains(uid)) return DENY;
        if (mode == 2 && !selected.contains(uid)) return DENY;
        return ALLOW;
    }
}
