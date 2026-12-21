// Modified for FeedWatch by the matiaspl fork (application and package identity).
package de.daubli.feedwatch.ndi;

import android.util.Xml;

import java.io.IOException;
import java.io.StringReader;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.function.Consumer;

import org.xmlpull.v1.XmlPullParser;
import org.xmlpull.v1.XmlPullParserException;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.atomic.AtomicLong;

/** JNI callbacks borrow packet memory only for the duration of a call. */
final class NdiReceiver {
    static final class Packet {
        ByteBuffer data, extra;
        int tag, width, height, flags, size;
        float fps;
        long pts, dts, timecode, arrival;
        int field() { return (flags >> 8) & 3; }
        int displayHeight() { return field() == 0 ? height : height * 2; }
        boolean alpha() { return (flags & 4) != 0; }
        String name() { return FourCCType.fourCCToString(tag); }

        static ByteBuffer copy(ByteBuffer old, ByteBuffer source) {
            if (source == null) return null;
            if (old == null || old.capacity() < source.remaining())
                old = ByteBuffer.allocateDirect(source.remaining());
            old.clear();
            old.put(source);
            old.flip();
            return old;
        }

        void fill(int tag, int width, int height, long pts, ByteBuffer payload, ByteBuffer config) {
            arrival = System.nanoTime();
            this.tag = tag;
            this.width = width;
            this.height = height;
            this.pts = pts;
            size = payload.remaining() + (config == null ? 0 : config.remaining());
            data = copy(data, payload);
            extra = copy(extra, config);
        }
    }

    static final class Queue {
        final ArrayBlockingQueue<Packet> ready, free;
        final AtomicLong dropped = new AtomicLong();
        private final AtomicLong used = new AtomicLong();
        private final long budget, slotLimit;
        Queue(int capacity, long budget) {
            this.budget = budget;
            slotLimit = budget / (capacity + 2);
            ready = new ArrayBlockingQueue<>(capacity);
            free = new ArrayBlockingQueue<>(capacity + 2);
            for (int i = 0; i < capacity + 2; i++) free.add(new Packet());
        }
        boolean full(int bytes) {
            return ready.remainingCapacity() == 0 || used.get() + bytes > budget;
        }

        void enqueue(Packet p) {
            used.addAndGet(p.size);
            ready.add(p);
        }

        void recycle(Packet p) {
            used.addAndGet(-p.size);
            // Do not permanently grow every pooled slot to the largest keyframe.
            if (p.data.capacity() > slotLimit) p.data = null;
            if (p.extra != null && p.extra.capacity() > 65536) p.extra = null;
            free.add(p);
        }

        void clear() {
            Packet p;
            while ((p = ready.poll()) != null) {
                recycle(p);
                dropped.incrementAndGet();
            }
        }
    }

    // Cover a 500 ms audio delay at 60 fps with room for decoder startup.
    final Queue video = new Queue(40, 64L << 20);
    final Queue audio = new Queue(32, 4L << 20);
    volatile boolean stopped, enabled, connected;
    volatile long sdkFallbackAt;
    volatile boolean unsupportedVideo;
    volatile String unsupportedCodec;
    volatile long frames, bytes;
    volatile int tally;
    private final Consumer<String> onRoute;
    private boolean routingOnly;

    NdiReceiver(Consumer<String> onRoute) {
        this.onRoute = onRoute;
    }

    native void capture(String host, int port, boolean lowBandwidth, long networkHandle);

    private int control() {
        if (stopped || (sdkFallbackAt != 0 && (unsupportedVideo ||
                (frames == 0 && android.os.SystemClock.elapsedRealtime() >= sdkFallbackAt)))) return -1;
        connected = true;
        return 0;
    }

    void video(int tag, int w, int h, int n, int d, int flags, long pts, long dts, long timecode,
            ByteBuffer data, ByteBuffer extra) {
        if (routingOnly) return;
        if (sdkFallbackAt != 0 && !FourCCType.fourCCToString(tag).matches("SHQ[0-579]")) {
            unsupportedCodec = FourCCType.fourCCToString(tag);
            unsupportedVideo = true;
            return;
        }
        frames++;
        bytes += data.remaining();
        if (stopped || w <= 0 || h <= 0 || w > 8192 || h > 16384 || data.remaining() > 32 * 1024 * 1024) return;
        if (video.full(data.remaining() + (extra == null ? 0 : extra.remaining()))) {
            video.clear();
        }
        Packet p = video.free.remove();
        p.fill(tag, w, h, pts, data, extra);
        p.fps = d > 0 ? (float)n / d : 0;
        p.flags = flags;
        p.dts = dts;
        p.timecode = timecode;
        video.enqueue(p);
    }

    void audio(int tag, int rate, int channels, long pts, ByteBuffer data, ByteBuffer extra) {
        if (routingOnly || stopped || channels < 1 || channels > 16 || rate < 1) return;
        if (!enabled) return;
        int size = data.remaining() + (extra == null ? 0 : extra.remaining());
        if (size > 1024 * 1024) return;
        if (audio.full(size)) audio.clear();
        Packet p = audio.free.remove();
        p.fill(tag, rate, channels, pts, data, extra);
        audio.enqueue(p);
    }

    void routing(ByteBuffer data) {
        if (onRoute == null || stopped) return;
        try {
            XmlPullParser xml = Xml.newPullParser();
            xml.setInput(new StringReader(StandardCharsets.UTF_8.decode(data).toString()));
            if (xml.nextTag() == XmlPullParser.START_TAG && "ndi_routing".equals(xml.getName())) {
                String name = xml.getAttributeValue(null, "name");
                if (name != null) {
                    routingOnly = true;
                    onRoute.accept(name);
                }
            }
        } catch (IOException | XmlPullParserException ignored) {
            // Ignore malformed routing metadata and keep receiving the current source.
        }
    }

    void tally(boolean program, boolean preview) {
        tally = (program ? 1 : 0) | (preview ? 2 : 0);
    }
}
