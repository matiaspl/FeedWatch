package pl.matiaspl.feedwatchplus;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.concurrent.*;

final class ControlServer implements Closeable {
    interface Handler {
        Reply handle(String method, String path) throws Exception;
    }

    static final class Reply {
        final int code;
        final String body;

        Reply(int code, String body) {
            this.code = code;
            this.body = body;
        }
    }

    private final ServerSocket listener;
    private final ThreadPoolExecutor clients = new ThreadPoolExecutor(4, 4, 0,
            TimeUnit.SECONDS, new SynchronousQueue<>());
    private final byte[] authorization;
    private final Handler handler;

    ControlServer(int port, String token, Handler handler) throws IOException {
        this.handler = handler;
        authorization = ("Bearer " + token).getBytes(StandardCharsets.UTF_8);
        listener = new ServerSocket(port, 8);
        new Thread(this::accept, "FeedWatch HTTP").start();
    }

    int port() {
        return listener.getLocalPort();
    }

    private void accept() {
        try {
            while (!listener.isClosed()) {
                Socket socket = listener.accept();
                try {
                    clients.execute(() -> serve(socket));
                } catch (RejectedExecutionException busy) {
                    socket.close();
                }
            }
        } catch (IOException stopped) {
            close();
        }
    }

    @Override public void close() {
        try {
            listener.close();
        } catch (IOException ignored) {}
        clients.shutdown();
    }

    private void serve(Socket socket) {
        try (Socket client = socket) {
            client.setSoTimeout(2500);
            Reply reply;
            try {
                reply = read(client.getInputStream());
            } catch (Exception failure) {
                reply = new Reply(503, "{\"error\":\"unavailable\"}");
            }
            byte[] data = reply.body.getBytes(StandardCharsets.UTF_8);
            String headers = "HTTP/1.1 " + reply.code + (reply.code < 300 ? " OK" : " Error")
                    + "\r\nContent-Type: application/json; charset=utf-8\r\nCache-Control: no-store"
                    + "\r\nConnection: close\r\nContent-Length: " + data.length + "\r\n\r\n";
            OutputStream out = client.getOutputStream();
            out.write(headers.getBytes(StandardCharsets.US_ASCII));
            out.write(data);
        } catch (IOException disconnected) {}
    }

    // One bodyless request per connection. Bound both size and total header time.
    private Reply read(InputStream input) throws Exception {
        byte[] buffer = new byte[8192];
        long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(3);
        int size = 0;
        Reply bad = new Reply(400, "{\"error\":\"invalid request\"}");
        while (true) {
            int n = input.read(buffer, size, buffer.length - size);
            if (n <= 0 || System.nanoTime() > deadline) return bad;
            size += n;
            if (size >= 4 && buffer[size-4] == 13 && buffer[size-3] == 10
                    && buffer[size-2] == 13 && buffer[size-1] == 10) break;
        }
        String[] lines = new String(buffer, 0, size, StandardCharsets.US_ASCII).split("\r\n");
        if (lines.length == 0) return bad;
        String[] request = lines[0].split(" ");
        if (request.length != 3 || !request[2].matches("HTTP/1\\.[01]")) return bad;
        boolean authenticated = false;
        for (int i = 1; i < lines.length; i++) {
            int colon = lines[i].indexOf(':');
            if (colon < 1) return bad;
            String name = lines[i].substring(0, colon);
            String value = lines[i].substring(colon + 1).trim();
            if (name.equalsIgnoreCase("Transfer-Encoding")
                    || (name.equalsIgnoreCase("Content-Length") && !value.equals("0"))) return bad;
            if (name.equalsIgnoreCase("Authorization")) {
                if (authenticated) return bad;
                authenticated = MessageDigest.isEqual(authorization, value.getBytes(StandardCharsets.UTF_8));
            }
        }
        if (!authenticated) return new Reply(401, "{\"error\":\"unauthorized\"}");
        return handler.handle(request[0], request[1]);
    }
}
