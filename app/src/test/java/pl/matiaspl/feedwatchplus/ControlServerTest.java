package pl.matiaspl.feedwatchplus;

import org.junit.Test;
import java.io.*;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;
import static org.junit.Assert.*;

public class ControlServerTest {
    private String request(ControlServer server, String headers) throws IOException {
        try (Socket client = new Socket("127.0.0.1", server.port())) {
            client.setSoTimeout(3000);
            client.getOutputStream().write(("POST /v1/stop HTTP/1.1\r\n" + headers + "\r\n")
                    .getBytes(StandardCharsets.US_ASCII));
            return new BufferedReader(new InputStreamReader(client.getInputStream())).readLine();
        }
    }

    @Test public void onlyDispatchesAuthenticatedBodylessCommands() throws IOException {
        AtomicInteger calls = new AtomicInteger();
        try (ControlServer server = new ControlServer(0, "test", (method, path) -> {
            calls.incrementAndGet();
            return new ControlServer.Reply(method.equals("POST") && path.equals("/v1/stop") ? 202 : 404, "{}");
        })) {
            String auth = "authorization: Bearer test\r\n";
            assertEquals("HTTP/1.1 401 Error", request(server, ""));
            assertEquals("HTTP/1.1 401 Error", request(server, "Authorization: Bearer wrong\r\n"));
            assertEquals("HTTP/1.1 400 Error", request(server, auth + "Content-Length: 1\r\n"));
            assertEquals("HTTP/1.1 202 OK", request(server, auth + "Content-Length: 0\r\n"));
            assertEquals(1, calls.get());
        }
    }
}
