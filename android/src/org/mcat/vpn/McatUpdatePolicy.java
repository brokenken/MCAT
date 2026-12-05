package org.mcat.vpn;

import java.math.BigInteger;
import java.nio.charset.StandardCharsets;
import java.security.KeyFactory;
import java.security.MessageDigest;
import java.security.Signature;
import java.security.spec.RSAPublicKeySpec;
import java.util.Base64;

/** Platform-independent policy; the system package installer still verifies the APK. */
final class McatUpdatePolicy {
    static boolean verify(String modulus, String message, String signature) {
        try {
            if (modulus == null || !modulus.matches("[0-9a-fA-F]{768}")) return false;
            if (message == null || signature == null || signature.length() != 512) return false;
            BigInteger n = new BigInteger(modulus, 16);
            if (n.bitLength() != 3072) return false;
            byte[] sig = Base64.getDecoder().decode(signature);
            if (sig.length != 384) return false;
            Signature verifier = Signature.getInstance("SHA256withRSA");
            verifier.initVerify(KeyFactory.getInstance("RSA").generatePublic(
                new RSAPublicKeySpec(n, BigInteger.valueOf(65537))));
            verifier.update(message.getBytes(StandardCharsets.UTF_8));
            return verifier.verify(sig);
        } catch (Exception e) { return false; }
    }
    static boolean eligible(long installed, long candidate, byte[][] oldSigners, byte[][] newSigners) {
        if (installed < 1 || candidate <= installed || oldSigners == null || newSigners == null ||
            oldSigners.length == 0 || oldSigners.length != newSigners.length) return false;
        boolean[] used = new boolean[newSigners.length];
        for (byte[] old : oldSigners) {
            if (old == null || old.length == 0) return false;
            boolean found = false;
            for (int i = 0; i < newSigners.length; i++) {
                if (!used[i] && newSigners[i] != null && MessageDigest.isEqual(old, newSigners[i])) {
                    used[i] = true; found = true; break;
                }
            }
            if (!found) return false;
        }
        return true;
    }
}
