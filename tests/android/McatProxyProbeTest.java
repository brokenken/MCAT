package org.mcat.vpn;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.Base64;
import java.util.concurrent.*;

/** No external traffic: fake proxy rejects CONNECT. Check credentials and failure path. */
public class McatProxyProbeTest {
    private static void check(boolean b) { if (!b) throw new AssertionError("Proxy probe assertion"); }
    public static void main(String[] args) throws Exception {
        check(!McatProxyProbe.check("", false));
        final String secret = "a".repeat(64);
        ExecutorService worker = Executors.newSingleThreadExecutor();
        try (ServerSocket listener = new ServerSocket()) {
            listener.setReuseAddress(true);
            listener.bind(new InetSocketAddress("127.0.0.1",10809));
            listener.setSoTimeout(5000);
            Future<Boolean> received = worker.submit(() -> {
                try (Socket socket = listener.accept()) {
                    socket.setSoTimeout(5000);
                    BufferedReader r = new BufferedReader(new InputStreamReader(socket.getInputStream(),StandardCharsets.US_ASCII));
                    String start = r.readLine();
                    String expected = "Proxy-Authorization: Basic " + Base64.getEncoder().encodeToString(("mcat:"+secret).getBytes(StandardCharsets.US_ASCII));
                    boolean auth = false;
                    for(int i=0;i<32;i++) { String l=r.readLine(); if(l==null || l.isEmpty()) break; auth |= expected.equals(l); }
                    socket.getOutputStream().write("HTTP/1.1 407 Proxy Authentication Required\r\nContent-Length: 0\r\nConnection: close\r\n\r\n".getBytes(StandardCharsets.US_ASCII));
                    socket.getOutputStream().flush();
                    return auth && "CONNECT www.gstatic.com:443 HTTP/1.1".equals(start);
                }
            });
            check(!McatProxyProbe.check(secret,false));
            check(received.get(5, TimeUnit.SECONDS));
        } finally { worker.shutdownNow(); }
        System.out.println("McatProxyProbeTest: PASS");
    }
}
