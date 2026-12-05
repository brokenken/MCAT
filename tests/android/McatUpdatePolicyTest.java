package org.mcat.vpn;
import java.security.KeyPairGenerator;
import java.security.Signature;
import java.security.interfaces.RSAPublicKey;
import java.nio.charset.StandardCharsets;
import java.util.Base64;

public class McatUpdatePolicyTest {
    static void check(boolean ok) { if (!ok) throw new AssertionError("Update policy failed"); }
    public static void main(String[] args) throws Exception {
        KeyPairGenerator generator = KeyPairGenerator.getInstance("RSA");
        generator.initialize(3072);
        var pair = generator.generateKeyPair();
        String modulus = ((RSAPublicKey)pair.getPublic()).getModulus().toString(16);
        String text = "v4.6.0\nMCAT-Android-arm64.apk\n" + "a".repeat(64) + "\n";
        Signature signer = Signature.getInstance("SHA256withRSA");
        signer.initSign(pair.getPrivate()); signer.update(text.getBytes(StandardCharsets.UTF_8));
        String sig = Base64.getEncoder().encodeToString(signer.sign());
        check(McatUpdatePolicy.verify(modulus, text, sig));
        check(!McatUpdatePolicy.verify(modulus, text.replace("4.6.0", "4.6.1"), sig));
        check(!McatUpdatePolicy.verify(modulus, text.replace("Android", "Windows"), sig));
        check(!McatUpdatePolicy.verify(modulus, text.replace("a".repeat(64), "b".repeat(64)), sig));
        check(!McatUpdatePolicy.verify(modulus, text, "!" + sig.substring(1)));
        check(!McatUpdatePolicy.verify("", text, sig));
        byte[][] a = {{1,2},{3,4}}, b = {{3,4},{1,2}}, wrong = {{1,2},{1,2}};
        check(McatUpdatePolicy.eligible(4006001, 4006002, a, b));
        check(!McatUpdatePolicy.eligible(4006002, 4006002, a, b));
        check(!McatUpdatePolicy.eligible(4006002, 4006001, a, b));
        check(!McatUpdatePolicy.eligible(4006001, 4006002, a, wrong));
        check(!McatUpdatePolicy.eligible(4006001, 4006002, null, b));
        System.out.println("McatUpdatePolicyTest: PASS");
    }
}
