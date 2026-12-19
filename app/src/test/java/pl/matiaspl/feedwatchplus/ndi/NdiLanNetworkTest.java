package pl.matiaspl.feedwatchplus.ndi;

import org.junit.Test;
import static org.junit.Assert.*;

public class NdiLanNetworkTest {
    @Test public void matchesOnlyLocalSubnet() {
        byte[] local = {(byte) 192, (byte) 168, (byte) 222, (byte) 146};
        assertTrue(NdiLanNetwork.sameSubnet(new byte[]{(byte) 192, (byte) 168, (byte) 222, 1}, local, 24));
        assertFalse(NdiLanNetwork.sameSubnet(new byte[]{(byte) 192, (byte) 168, (byte) 223, 1}, local, 24));
        assertTrue(NdiLanNetwork.sameSubnet(new byte[]{(byte) 192, (byte) 168, (byte) 223, 1}, local, 23));
        assertFalse(NdiLanNetwork.sameSubnet(new byte[16], local, 24));
        assertFalse(NdiLanNetwork.sameSubnet(local, local, 33));
    }
}
