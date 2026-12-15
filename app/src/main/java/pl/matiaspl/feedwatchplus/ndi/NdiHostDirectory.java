// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import java.io.IOException;
import java.io.InputStream;
import java.io.StringReader;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import javax.xml.parsers.DocumentBuilderFactory;
import javax.xml.parsers.ParserConfigurationException;
import org.w3c.dom.Element;
import org.w3c.dom.NodeList;
import org.xml.sax.InputSource;
import org.xml.sax.SAXException;

/** One sender host's TCP service list, independent of multicast DNS. */
final class NdiHostDirectory {
    static List<NdiSource> query(String host) throws IOException, SAXException, ParserConfigurationException {
        try (Socket socket = new Socket()) {
            socket.connect(new InetSocketAddress(host, 5960), 1200);
            socket.setSoTimeout(1200);
            return read(host, socket.getInputStream());
        }
    }

    static List<NdiSource> read(String host, InputStream input)
            throws IOException, SAXException, ParserConfigurationException {
        // The sender can keep the connection open after delivering the XML.
        byte[] buffer = new byte[128 * 1024];
        int used = 0;
        long start = System.nanoTime();
        while (used < buffer.length && System.nanoTime() - start < 2000000000L) {
            int n = input.read(buffer, used, buffer.length - used);
            if (n < 0) break;
            used += n;
            String xml = new String(buffer, 0, used, StandardCharsets.UTF_8);
            int end = xml.indexOf("</ndi>");
            if (end < 0) continue;
            if (xml.contains("<!DOCTYPE")) throw new IOException("Unexpected DTD");
            InputSource source = new InputSource(new StringReader(xml.substring(0, end + 6)));
            Element root = DocumentBuilderFactory.newInstance().newDocumentBuilder()
                    .parse(source).getDocumentElement();
            NodeList entries = root.getElementsByTagName("service");
            List<NdiSource> result = new ArrayList<>();
            for (int i = 0; i < entries.getLength(); i++) {
                Element service = (Element) entries.item(i);
                String name = service.getAttribute("name").trim();
                int port;
                try {
                    port = Integer.parseInt(service.getAttribute("port"));
                } catch (NumberFormatException ignored) {
                    continue;
                }
                if (!name.isEmpty() && port > 0 && port <= 65535)
                    result.add(new NdiSource(name, host + ":" + port));
            }
            return result;
        }
        throw new IOException("Incomplete NDI service list");
    }
}
