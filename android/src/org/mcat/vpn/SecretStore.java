package org.mcat.vpn;

import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import java.security.KeyStore;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

public final class SecretStore {
    private static final String ALIAS = "mcat.subscription.v1";
    public static synchronized String transform(String input, boolean encrypt) {
        try {
            KeyStore store = KeyStore.getInstance("AndroidKeyStore");
            store.load(null);
            if (!store.containsAlias(ALIAS)) {
                if (!encrypt) return "";
                KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
                generator.init(new KeyGenParameterSpec.Builder(ALIAS,
                    KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                    .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                    .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                    .setKeySize(256).build());
                generator.generateKey();
            }
            SecretKey key = (SecretKey) store.getKey(ALIAS, null);
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            byte[] data = Base64.decode(input, Base64.NO_WRAP);
            if (encrypt) {
                cipher.init(Cipher.ENCRYPT_MODE, key);
                byte[] iv = cipher.getIV();
                if (iv.length != 12) return "";
                byte[] encrypted = cipher.doFinal(data);
                byte[] result = Arrays.copyOf(iv, iv.length + encrypted.length);
                System.arraycopy(encrypted, 0, result, iv.length, encrypted.length);
                return Base64.encodeToString(result, Base64.NO_WRAP);
            }
            if (data.length < 28) return "";
            cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(128, Arrays.copyOf(data, 12)));
            return Base64.encodeToString(cipher.doFinal(data, 12, data.length - 12), Base64.NO_WRAP);
        } catch (Exception error) { return ""; } // Never log key material or plaintext.
    }
}
