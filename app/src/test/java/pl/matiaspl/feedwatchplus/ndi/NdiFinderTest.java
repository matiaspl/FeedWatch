// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import static org.junit.Assert.*;
import java.nio.ByteBuffer;
import org.junit.Test;

public class NdiFinderTest {
    @Test public void manualEndpoints() {
        assertEquals("camera.local:5961", NdiFinder.endpoint("camera.local"));
        assertEquals("10.0.0.2:5965", NdiFinder.endpoint("10.0.0.2:5965"));
    }

    @Test public void combinesParameterSetsWithoutConsumingPayload() {
        ByteBuffer data = ByteBuffer.wrap(new byte[]{0,0,1,104,4,0,0,0,1,101,6});
        byte[][] config = AnnexB.config(false, ByteBuffer.wrap(new byte[]{0,0,1,103,3}), data);
        assertArrayEquals(new byte[]{0,0,0,1,103,3}, config[0]);
        assertArrayEquals(new byte[]{0,0,0,1,104,4}, config[1]);
        assertEquals(0, data.position());
        assertNull(AnnexB.config(false, null, data));
        byte[][] hevc = AnnexB.config(true, null, ByteBuffer.wrap(new byte[]{0,0,1,64,1,0,0,1,66,2,0,0,1,68,3}));
        assertArrayEquals(new byte[]{0,0,0,1,64,1,0,0,0,1,66,2,0,0,0,1,68,3}, hevc[0]);
    }

    @Test public void copiesBorrowedMemoryAndResyncsOnOverflow() {
        NdiReceiver receiver = new NdiReceiver(null);
        ByteBuffer data = ByteBuffer.wrap(new byte[]{7});
        receiver.video(0, 10, 10, 25, 1, 3, 0, 0, 0, data, null);
        data.put(0, (byte)42);
        assertEquals(7, receiver.video.ready.peek().data.get(0));
        int capacity = receiver.video.ready.remainingCapacity() + 1;
        for (int i = 0; i < capacity; i++)
            receiver.video(0, 10, 10, 25, 1, 2, i, i, i, (ByteBuffer) data.duplicate().rewind(), null);
        assertTrue(receiver.request.get());
        assertTrue(receiver.video.ready.isEmpty());
        receiver.video(0, 10, 10, 25, 1, 3, 0, 0, 0, (ByteBuffer) data.duplicate().rewind(), null);
        assertEquals(1, receiver.video.ready.size());
    }

    @Test public void queueBudgetIsRestoredWhenFramesAreReturned() {
        NdiReceiver.Queue q = new NdiReceiver.Queue(4, 16);
        NdiReceiver.Packet p = q.free.remove();
        p.fill(0, 0, 0, 0, ByteBuffer.allocate(9), ByteBuffer.allocate(2));
        q.enqueue(p);
        assertTrue(q.full(6));
        q.clear();
        assertFalse(q.full(16));
        assertNull(p.data);
    }

    @Test public void timestampAndMute() {
        assertEquals(12000, StreamNDIVideoRunner.dueNanos(9000, 100, 1000, 1000));
        assertEquals(9000, StreamNDIVideoRunner.dueNanos(9000, 100, 1000, 0));
        assertEquals(10000, StreamNDIVideoRunner.dueNanos(9000, 1000000000, 1000, 1000));
    }
}
