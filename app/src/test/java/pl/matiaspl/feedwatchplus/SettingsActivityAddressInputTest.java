// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus;

import static org.junit.Assert.*;
import org.junit.Test;

public class SettingsActivityAddressInputTest {
    @Test public void acceptsHostsAndExplicitPorts() {
        for (String value : new String[]{"192.168.1.1", "camera.local:5962", "camera-2:65535", "10.1.1.1:1"})
            assertTrue(value, SettingsActivity.validEndpoint(value, false));
    }

    @Test public void rejectsInvalidAddresses() {
        for (String value : new String[]{"", "123.4", "256.0.0.1", "host:", "host:0", "host:65536", "bad host"})
            assertFalse(value, SettingsActivity.validEndpoint(value, false));
    }

    @Test public void omtRequiresAnExplicitPort() {
        assertTrue(SettingsActivity.validEndpoint("192.168.1.20:6400", true));
        assertFalse(SettingsActivity.validEndpoint("192.168.1.20", true));
        assertFalse(SettingsActivity.validEndpoint("omt://192.168.1.20:6400", true));
    }
}
