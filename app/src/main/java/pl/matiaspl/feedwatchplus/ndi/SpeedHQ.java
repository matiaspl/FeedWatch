// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;

final class SpeedHQ implements AutoCloseable {
    private static native long open(int tag, int width, int height);
    private static native boolean decode(long handle, ByteBuffer input, int length, int field, ByteBuffer output);
    private static native void close(long handle);

    private final long handle;
    private final ArrayBlockingQueue<ByteBuffer> buffers = new ArrayBlockingQueue<>(3);

    SpeedHQ(NdiReceiver.Packet p) {
        handle = open(p.tag, p.width, p.height);
        if (handle == 0) throw new IllegalArgumentException("Unsupported SpeedHQ format " + p.name());
        for (int i = 0; i < 3; i++) buffers.add(ByteBuffer.allocateDirect(p.width * p.displayHeight() * 2));
    }

    ByteBuffer frame(NdiReceiver.Packet p) {
        ByteBuffer output = buffers.poll();
        if (output == null) return null;
        output.clear();
        if (decode(handle, p.data, p.data.remaining(), p.field(), output)) return output;
        recycle(output);
        return null;
    }

    void recycle(ByteBuffer frame) { buffers.offer(frame); }
    @Override public void close() { close(handle); }
}
