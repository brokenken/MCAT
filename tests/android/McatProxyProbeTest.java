package org.mcat.vpn;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.security.KeyStore;
import java.util.Base64;
import java.util.Map;
import java.util.concurrent.*;
import javax.net.ssl.*;

/** Test CONNECT and TLS entirely on loopback; no external network requests. */
public class McatProxyProbeTest {
    private static void check(boolean b) { if (!b) throw new AssertionError("Proxy probe assertion"); }
    private static final String SECRET = "a".repeat(64);
    private static final String AUTH = "Proxy-Authorization: Basic " + Base64.getEncoder().encodeToString(("mcat:" + SECRET).getBytes(StandardCharsets.US_ASCII));

    private static void write(Socket s, String data) throws IOException {
        s.getOutputStream().write(data.getBytes(StandardCharsets.US_ASCII));
        s.getOutputStream().flush();
    }
    private static void readHeaders(Socket s, String expected, boolean authenticated) throws IOException {
        BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.US_ASCII));
        check(expected.equals(r.readLine()));
        boolean auth = false;
        for (int i = 0; i < 32; i++) {
            String line = r.readLine();
            check(line != null);
            if (line.isEmpty()) { check(auth == authenticated); return; }
            auth |= AUTH.equals(line);
        }
        throw new IOException("Unterminated test headers");
    }
    private static McatProxyProbe.Result exercise(SSLContext server, boolean ipCheck, String response, int proxyStatus) throws Exception {
        ExecutorService worker = Executors.newSingleThreadExecutor();
        try (ServerSocket listener = new ServerSocket()) {
            listener.setReuseAddress(true);
            listener.bind(new InetSocketAddress("127.0.0.1", 10809));
            listener.setSoTimeout(5000);
            Future<?> received = worker.submit(() -> {
                try (Socket socket = listener.accept()) {
                    socket.setSoTimeout(5000);
                    String host = ipCheck ? "api.ipify.org" : "www.gstatic.com";
                    readHeaders(socket, "CONNECT " + host + ":443 HTTP/1.1", true);
                    if (proxyStatus != 200) {
                        if (proxyStatus == 407) write(socket, "HTTP/1.1 407 Proxy Authentication Required\r\nProxy-Authenticate: Basic realm=\"proxy\"\r\n\r\n");
                        return;
                    }
                    write(socket, "HTTP/1.1 200 Connection established\r\n\r\n");
                    try (SSLSocket tls = (SSLSocket) server.getSocketFactory().createSocket(socket, "127.0.0.1", socket.getPort(), true)) {
                        tls.setUseClientMode(false);
                        tls.setSoTimeout(5000);
                        tls.startHandshake();
                        readHeaders(tls, "GET " + (ipCheck ? "/" : "/generate_204") + " HTTP/1.1", false);
                        write(tls, response);
                    }
                } catch (IOException e) { throw new UncheckedIOException(e); }
            });
            McatProxyProbe.Result result = McatProxyProbe.probe(SECRET, ipCheck);
            received.get(10, TimeUnit.SECONDS);
            return result;
        } finally { worker.shutdownNow(); }
    }
    private static SSLContext testTls(Path directory) throws Exception {
        Path keystore = directory.resolve("loopback.p12");
        char[] password = "test-password".toCharArray();
        String keytool = Path.of(System.getProperty("java.home"), "bin", System.getProperty("os.name").startsWith("Windows") ? "keytool.exe" : "keytool").toString();
        Process p = new ProcessBuilder(keytool, "-genkeypair", "-alias", "loopback", "-keyalg", "RSA", "-keysize", "2048",
            "-dname", "CN=api.ipify.org", "-ext", "SAN=dns:api.ipify.org,dns:www.gstatic.com", "-validity", "2",
            "-storetype", "PKCS12", "-keystore", keystore.toString(), "-storepass", new String(password), "-keypass", new String(password))
            .redirectErrorStream(true).start();
        check(p.waitFor(30, TimeUnit.SECONDS) && p.exitValue() == 0);
        KeyStore keys = KeyStore.getInstance("PKCS12");
        try (InputStream in = Files.newInputStream(keystore)) { keys.load(in, password); }
        KeyManagerFactory km = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
        km.init(keys, password);
        TrustManagerFactory tm = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
        tm.init(keys);
        SSLContext server = SSLContext.getInstance("TLS");
        server.init(km.getKeyManagers(), null, null);
        SSLContext client = SSLContext.getInstance("TLS");
        client.init(null, tm.getTrustManagers(), null);
        SSLContext.setDefault(client); // Test JVM only; production uses Android's default trust store.
        return server;
    }
    public static void main(String[] args) throws Exception {
        check(!McatProxyProbe.check("", false));
        Path dir = Files.createTempDirectory("mcat-probe-test");
        SSLContext original = SSLContext.getDefault();
        try {
            SSLContext tls = testTls(dir);
            McatProxyProbe.Result reject = exercise(tls, false, "", 407);
            check(!reject.ok && reject.httpCode == 407 && reject.stage.equals("CONNECT"));
            McatProxyProbe.Result closed = exercise(tls, false, "", 0);
            check(!closed.ok && closed.httpCode == 0 && closed.stage.startsWith("CONNECT"));
            McatProxyProbe.Result ip = exercise(tls, true, "HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\n203.0.113.42", 200);
            check(ip.ok && ip.httpCode == 200 && ip.ip.equals("203.0.113.42") && ip.latencyMs >= 0);
            McatProxyProbe.Result gstatic = exercise(tls, false, "HTTP/1.1 204 No Content\r\n\r\n", 200);
            check(gstatic.ok && gstatic.httpCode == 204 && gstatic.ip.isEmpty());
            McatProxyProbe.Result wrong = exercise(tls, true, "HTTP/1.1 200 OK\r\nContent-Length: 7\r\n\r\ninvalid", 200);
            check(!wrong.ok && wrong.ip.isEmpty());
            McatProxyProbe.Result redirect = exercise(tls, false, "HTTP/1.1 302 Found\r\nLocation: https://example.invalid/\r\nContent-Length: 0\r\n\r\n", 200);
            check(!redirect.ok && redirect.httpCode == 302);
            check(McatProxyProbe.ipv4(new ByteArrayInputStream("c\r\n203.0.113.42\r\n0\r\n\r\n".getBytes(StandardCharsets.US_ASCII)), Map.of("transfer-encoding", "chunked")).equals("203.0.113.42"));
            check(McatProxyProbe.ipv4(new ByteArrayInputStream("999.0.0.1".getBytes(StandardCharsets.US_ASCII)), Map.of()).isEmpty());
        } finally {
            SSLContext.setDefault(original);
            Files.deleteIfExists(dir.resolve("loopback.p12"));
            Files.deleteIfExists(dir);
        }
        System.out.println("McatProxyProbeTest: PASS (CONNECT authentication, close, TLS, IP, 204, redirect, invalid body)");
    }
}
