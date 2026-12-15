package pl.matiaspl.feedwatchplus.ndi;

import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;

final class VmxDecoder implements AutoCloseable {
    static native boolean supported();
    private static native long open(int width, int height, int colorSpace);
    private static native boolean decode(long handle, ByteBuffer input, int length, ByteBuffer output, boolean alpha);
    private static native void close(long handle);

    private final long handle;
    final FourCCType outputType;
    private final ArrayBlockingQueue<ByteBuffer> buffers = new ArrayBlockingQueue<>(3);

    VmxDecoder(NdiReceiver.Packet packet) {
        outputType = (packet.flags & OmtReceiver.PREMULTIPLIED_ALPHA) != 0
                ? FourCCType.BGRA_PREMULTIPLIED : FourCCType.BGRA;
        int colorSpace = (packet.flags & 16) != 0 ? 601
                : (packet.flags & 32) != 0 ? 709 : packet.height > 576 ? 709 : 601;
        for (int i = 0; i < 3; i++)
            buffers.add(ByteBuffer.allocateDirect(packet.width * packet.height * 4));
        handle = open(packet.width, packet.height, colorSpace);
        if (handle == 0) throw new IllegalArgumentException("libvmx cannot open this format");
    }

    ByteBuffer frame(NdiReceiver.Packet packet) {
        ByteBuffer output = buffers.poll();
        if (output == null) return null;
        output.clear();
        if (decode(handle, packet.data, packet.data.remaining(), output, packet.alpha())) return output;
        recycle(output);
        return null;
    }

    void recycle(ByteBuffer frame) { buffers.offer(frame); }
    @Override public void close() { close(handle); }
}
