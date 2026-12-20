// Modified for FeedWatch by the matiaspl fork (application and package identity).
package de.daubli.feedwatch.ndi;


import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Converts the first stereo pair (or dual mono) to the planar floats used by Oboe. */
final class AudioDecoder implements AutoCloseable {
    private final NdiAudioPlayer player;
    private ByteBuffer planes;

    AudioDecoder(NdiAudioPlayer player) { this.player = player; }

    private static ByteBuffer nativeBuffer(int size) {
        return ByteBuffer.allocateDirect(size).order(ByteOrder.nativeOrder());
    }

    void submit(NdiReceiver.Packet p) throws IOException {
        if (!p.name().equals("fowt") && !p.name().equals("sowt"))
            throw new IOException("Unsupported audio format");
        write(p.data, p.extra, p.width, 1, p.name().equals("fowt"));
    }

    void drain() {}

    private void write(ByteBuffer left, ByteBuffer right, int rate, int stride, boolean fp) {
        int bytes = fp ? 4 : 2;
        int n = left.remaining() / (bytes * stride);
        if (planes == null || planes.capacity() < n * 8) planes = nativeBuffer(n * 8);
        left.order(ByteOrder.nativeOrder());
        if (right != null) right.order(ByteOrder.nativeOrder());
        for (int i = 0; i < n; i++) {
            int offset = left.position() + i * stride * bytes;
            ByteBuffer r = right != null ? right : left;
            int other = stride > 1 ? offset + bytes : offset;
            planes.putFloat(i * 4, fp ? left.getFloat(offset) : left.getShort(offset) / 32768f);
            planes.putFloat((n + i) * 4, fp ? r.getFloat(other) : r.getShort(other) / 32768f);
        }
        player.write(planes, n, rate);
    }

    @Override public void close() {

    }
}
