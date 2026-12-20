package de.daubli.feedwatch.ndi;

import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;

/** Copies SDK frames before the SDK releases their storage. */
final class RawBgra {
    final FourCCType outputType = FourCCType.BGRA;
    private final ArrayBlockingQueue<ByteBuffer> buffers = new ArrayBlockingQueue<>(3);

    ByteBuffer frame(NdiReceiver.Packet packet) {
        int size = packet.width * packet.displayHeight() * 4;
        if (packet.data.remaining() != size) return null;
        ByteBuffer out = buffers.poll();
        if (out == null) return null;
        out.clear();
        out.put(packet.data.duplicate()).flip();
        return out;
    }

    RawBgra(int width, int height) {
        for (int i = 0; i < 3; i++) buffers.add(ByteBuffer.allocateDirect(width * height * 4));
    }

    void recycle(ByteBuffer frame) { buffers.offer(frame); }
}
