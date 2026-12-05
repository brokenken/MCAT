package org.mcat.vpn;
import java.util.Set;
import java.util.HashSet;

public class McatUidPolicyTest {
    static void check(boolean value) { if (!value) throw new AssertionError("UID policy assertion"); }
    public static void main(String[] args) {
        int self = 10001, excluded = 10002, allowed = 10003;
        for (int mode = 0; mode <= 2; mode++) {
            Set<Integer> selected = new HashSet<>(Set.of(excluded));
            McatUidPolicy p = new McatUidPolicy(mode, self, selected);
            selected.clear(); // policy must be immutable
            for (int invalid : new int[]{-1, 0, self, Integer.MAX_VALUE}) check(p.classify(invalid) == McatUidPolicy.DENY);
            check((p.classify(excluded) == McatUidPolicy.ALLOW) == (mode != 1));
            check((p.classify(allowed) == McatUidPolicy.ALLOW) == (mode != 2));
        }
        for (int bad : new int[]{-1, 3}) {
            boolean rejected = false;
            try { new McatUidPolicy(bad, self, Set.of(excluded)); } catch (IllegalArgumentException ex) { rejected = true; }
            check(rejected);
        }
        for (Set<Integer> bad : java.util.List.of(Set.<Integer>of(), Set.of(self), Set.of(-1))) {
            boolean rejected = false;
            try { new McatUidPolicy(2, self, bad); } catch (IllegalArgumentException ex) { rejected = true; }
            check(rejected);
        }
        System.out.println("McatUidPolicyTest: PASS");
    }
}
