package pl.matiaspl.feedwatchplus.ndi;

import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/** OMT 1.0 TCP framing. The playback queues copy frames before the receive buffer is reused. */
final class OmtReceiver {
    static final int VMX1 = 0x31584d56;
    static final int PREMULTIPLIED_ALPHA = 64;
    private static final int FPA1 = 0x31415046;
    private static final int FLOAT_PCM = 0x74776f66;
    private static final int MAX_FRAME = 32 * 1024 * 1024;
    private final NdiReceiver sink;
    private volatile Socket connection;
    private byte[] payload = new byte[4096];

    OmtReceiver(NdiReceiver sink) { this.sink = sink; }

    void capture(String host, int port) throws IOException {
        try (Socket socket = new Socket()) {
            connection = socket;
            if (sink.stopped) return;
            socket.connect(new InetSocketAddress(host, port), 2000);
            socket.setSoTimeout(3000);
            OutputStream output = socket.getOutputStream();
            subscribe(output, "Video");
            subscribe(output, "Audio");
            subscribe(output, "Metadata");
            DataInputStream input = new DataInputStream(new BufferedInputStream(socket.getInputStream()));
            byte[] header = new byte[16];
            while (!sink.stopped) {
                input.readFully(header);
                ByteBuffer fields = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN);
                int version = fields.get() & 255;
                int type = fields.get() & 255;
                long pts = fields.getLong();
                int metadata = fields.getShort() & 65535;
                int length = fields.getInt();
                if (version != 1 || length < metadata || length > MAX_FRAME)
                    throw new IOException("Invalid OMT frame header");
                if (payload.length < length) payload = new byte[length];
                input.readFully(payload, 0, length);
                sink.connected = true;
                ByteBuffer frame = ByteBuffer.wrap(payload, 0, length - metadata).order(ByteOrder.LITTLE_ENDIAN);
                if (type == 2) video(frame, pts);
                else if (type == 4) audio(frame, pts);
                else if (type == 1) tally(frame);
            }
        } finally {
            connection = null;
        }
    }

    private static void subscribe(OutputStream output, String media) throws IOException {
        byte[] xml = ("<OMTSubscribe " + media + "=\"true\" />\0").getBytes(StandardCharsets.UTF_8);
        ByteBuffer frame = ByteBuffer.allocate(16 + xml.length).order(ByteOrder.LITTLE_ENDIAN);
        frame.put((byte) 1).put((byte) 1).putLong(0).putShort((short) 0).putInt(xml.length).put(xml);
        output.write(frame.array());
    }

    private void video(ByteBuffer frame, long pts) {
        if (frame.remaining() <= 32 || frame.getInt() != VMX1) return;
        int width = frame.getInt(), height = frame.getInt();
        int n = frame.getInt(), d = frame.getInt();
        frame.getFloat(); // display aspect ratio
        int flags = frame.getInt();
        int colorSpace = frame.getInt();
        if (width <= 0 || (width & 1) != 0 || height <= 0 || (long) width * height > 8_847_360
                || n <= 0 || d <= 0 || (flags & 8) != 0) return;
        int packetFlags = 1 | (colorSpace == 601 ? 16 : colorSpace == 709 ? 32 : 0);
        if ((flags & 2) != 0) {
            packetFlags |= 4; // NdiReceiver.Packet.alpha()
            if ((flags & 4) != 0) packetFlags |= PREMULTIPLIED_ALPHA;
        }
        sink.video(VMX1, width, height, n, d, packetFlags, pts, pts, pts, frame.slice(), null);
    }

    private void audio(ByteBuffer frame, long pts) {
        if (frame.remaining() < 24 || frame.getInt() != FPA1) return;
        int rate = frame.getInt(), samples = frame.getInt(), channels = frame.getInt();
        int active = frame.getInt();
        frame.getInt(); // reserved
        if (rate < 8000 || rate > 192000 || samples <= 0 || samples > 8192
                || channels < 1 || channels > 32) return;
        int validMask = channels == 32 ? -1 : (1 << channels) - 1;
        int bytes = samples * Float.BYTES;
        if ((active & ~validMask) != 0 || frame.remaining() != Integer.bitCount(active) * bytes) return;
        ByteBuffer empty = ByteBuffer.allocate(bytes);
        ByteBuffer left = (active & 1) == 0 ? empty : plane(frame, bytes);
        ByteBuffer right = channels == 1 ? null : (active & 2) == 0 ? empty : plane(frame, bytes);
        sink.audio(FLOAT_PCM, rate, channels == 1 ? 1 : 2, pts, left, right);
    }

    private static ByteBuffer plane(ByteBuffer frame, int bytes) {
        ByteBuffer plane = frame.slice();
        plane.limit(bytes);
        frame.position(frame.position() + bytes);
        return plane;
    }

    private void tally(ByteBuffer frame) {
        if (frame.remaining() < 9 || frame.remaining() > 256) return;
        String xml = new String(payload, 0, frame.remaining(), StandardCharsets.UTF_8);
        if (xml.startsWith("<OMTTally "))
            sink.tally(xml.contains("Program==\"true\""), xml.contains("Preview=\"true\""));
    }

    void close() {
        Socket socket = connection;
        if (socket != null) {
            try { socket.close(); }
            catch (IOException ignored) { /* already closed */ }
        }
    }
}
