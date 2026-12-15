// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import static org.junit.Assert.assertEquals;
import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.List;
import org.junit.Test;

public class NdiHostDirectoryTest {
    private List<NdiSource> parse(String xml) throws Exception {
        return NdiHostDirectory.read("studio", new ByteArrayInputStream(xml.getBytes(StandardCharsets.UTF_8)) {
            @Override public int read(byte[] b, int off, int len) {
                return super.read(b, off, Math.min(7, len));
            }
        });
    }

    @Test public void fragmentedListSkipsInvalidPorts() throws Exception {
        List<NdiSource> sources = parse("<ndi><services>"
                + "<service name='PC (A &amp; B)' port='5961'><groups/></service>"
                + "<service name='bad' port='65536'/><service name='bad' port='x'/>"
                + "<service name='PC (2)' port='5964'/></services></ndi>\0");
        assertEquals(2, sources.size());
        assertEquals("PC (A & B)", sources.get(0).getSourceName());
        assertEquals("studio:5964", sources.get(1).getUrlAddress());
    }

    @Test(expected = IOException.class) public void rejectsTruncatedReply() throws Exception {
        parse("<ndi><services>");
    }

    @Test(expected = IOException.class) public void rejectsDocumentTypes() throws Exception {
        parse("<!DOCTYPE ndi><ndi></ndi>");
    }
}
