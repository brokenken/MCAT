package org.mcat.vpn;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.Base64;
import java.util.Locale;
import java.util.concurrent.*;
import javax.net.ssl.*;

/** CONNECT with explicit credentials; no global Authenticator or direct fallback. */
final class McatProxyProbe {
    private static String line(InputStream stream) throws IOException {
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        for (int i = 0; i < 8192; i++) {
            int b = stream.read();
            if (b == -1) throw new EOFException();
            if (b == '\n') return data.toString("US-ASCII").replaceFirst("\\r$", "");
            data.write(b);
        }
        throw new IOException("HTTP header too long");
    }
    private static int status(String line) throws IOException {
        if (!line.matches("HTTP/1\\.[01] [0-9]{3}( .*)?")) throw new IOException("Invalid HTTP status");
        return Integer.parseInt(line.substring(9, 12));
    }
    private static java.util.Map<String,String> headers(InputStream stream) throws IOException {
        java.util.Map<String,String> result = new java.util.HashMap<>();
        for (int n = 0; n < 64; n++) {
            String s = line(stream);
            if (s.isEmpty()) return result;
            int colon = s.indexOf(':');
            if (colon < 1) throw new IOException("Malformed header");
            result.put(s.substring(0,colon).toLowerCase(Locale.ROOT), s.substring(colon+1).trim());
        }
        throw new IOException("Too many HTTP headers");
    }
    private static boolean ipv4(InputStream input, java.util.Map<String,String> h) throws IOException {
        ByteArrayOutputStream body = new ByteArrayOutputStream();
        if ("chunked".equalsIgnoreCase(h.get("transfer-encoding"))) {
            while (true) {
                int size = Integer.parseInt(line(input).split(";",2)[0].trim(),16);
                if (size == 0) break;
                if (size < 0 || size > 64-body.size()) return false;
                for(int i=0;i<size;i++) { int b=input.read(); if(b<0) return false; body.write(b); }
                if(!line(input).isEmpty()) return false;
            }
        } else if (h.containsKey("content-length")) {
            int size = Integer.parseInt(h.get("content-length"));
            if(size < 1 || size > 64) return false;
            for(int i=0;i<size;i++) { int b=input.read(); if(b<0) return false; body.write(b); }
        } else {
            for(int b; (b=input.read()) >= 0;) { if(body.size()>=64) return false; body.write(b); }
        }
        String[] parts = body.toString("US-ASCII").trim().split("\\.",-1);
        if(parts.length != 4) return false;
        for(String p:parts) if(!p.matches("[0-9]{1,3}") || Integer.parseInt(p)>255) return false;
        return true;
    }
    static boolean check(String secret, boolean ipCheck) {
        if (secret == null || !secret.matches("[0-9a-f]{64}")) return false;
        final String host = ipCheck ? "api.ipify.org" : "www.gstatic.com";
        final String path = ipCheck ? "/" : "/generate_204";
        final String auth = Base64.getEncoder().encodeToString(("mcat:" + secret).getBytes(StandardCharsets.US_ASCII));
        ScheduledExecutorService deadline = Executors.newSingleThreadScheduledExecutor(r -> {
            Thread t = new Thread(r,"MCAT-health-deadline"); t.setDaemon(true); return t;
        });
        try (Socket tcp = new Socket(Proxy.NO_PROXY)) {
            deadline.schedule(() -> { try { tcp.close(); } catch(IOException ignored) {} }, 12, TimeUnit.SECONDS);
            tcp.connect(new InetSocketAddress("127.0.0.1", 10809), 6000);
            tcp.setSoTimeout(6000);
            OutputStream out = tcp.getOutputStream();
            out.write(("CONNECT " + host + ":443 HTTP/1.1\r\nHost: " + host + ":443\r\nProxy-Authorization: Basic " + auth + "\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
            out.flush();
            InputStream in = tcp.getInputStream();
            if (status(line(in)) != 200) return false;
            headers(in);
            try (SSLSocket ssl = (SSLSocket)((SSLSocketFactory)SSLSocketFactory.getDefault()).createSocket(tcp, host, 443, true)) {
                ssl.setSoTimeout(6000);
                SSLParameters params = ssl.getSSLParameters();
                params.setEndpointIdentificationAlgorithm("HTTPS");
                ssl.setSSLParameters(params);
                ssl.startHandshake();
                OutputStream tls = ssl.getOutputStream();
                tls.write(("GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
                tls.flush();
                InputStream reply = ssl.getInputStream();
                int code = status(line(reply));
                java.util.Map<String,String> h = headers(reply);
                return ipCheck ? code == 200 && ipv4(reply,h) : code == 204;
            }
        } catch (IOException | RuntimeException error) { return false; }
        finally { deadline.shutdownNow(); }
    }
}
