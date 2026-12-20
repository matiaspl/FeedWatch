// Modified for FeedWatch by the matiaspl fork (application and package identity).
package de.daubli.feedwatch.ndi;

import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;

final class SpeedHQ implements AutoCloseable {
    private static native long open(int tag, int width, int height);
    private static native boolean decode(long handle, ByteBuffer input, int length, int field, ByteBuffer output);
    private static native void close(long handle);

    private final long handle;
    final FourCCType outputType;
    private final ArrayBlockingQueue<ByteBuffer> buffers = new ArrayBlockingQueue<>(3);

    SpeedHQ(NdiReceiver.Packet p) {
        outputType = hasAlpha(p.tag) ? FourCCType.BGRA : FourCCType.UYVY;
        handle = open(p.tag, p.width, p.height);
        if (handle == 0) throw new IllegalArgumentException("Unsupported SpeedHQ format " + p.name());
        int bytesPerPixel = outputType == FourCCType.BGRA ? 4 : 2;
        for (int i = 0; i < 3; i++)
            buffers.add(ByteBuffer.allocateDirect(p.width * p.displayHeight() * bytesPerPixel));
    }

    static boolean hasAlpha(int tag) {
        String name = FourCCType.fourCCToString(tag);
        return name.startsWith("SHQ") && (name.endsWith("1") || name.endsWith("3")
                || name.endsWith("5") || name.endsWith("7") || name.endsWith("9"));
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
