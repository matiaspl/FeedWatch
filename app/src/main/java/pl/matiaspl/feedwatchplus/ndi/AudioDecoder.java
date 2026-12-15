// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import android.media.AudioFormat;
import android.media.MediaCodec;
import android.media.MediaFormat;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Converts the first stereo pair (or dual mono) to the planar floats used by Oboe. */
final class AudioDecoder implements AutoCloseable {
    private final NdiAudioPlayer player;
    private final MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
    private MediaCodec codec;
    private ByteBuffer planes, config;
    private int tag, rate, channels, outputRate, outputChannels;
    private boolean floats;

    AudioDecoder(NdiAudioPlayer player) { this.player = player; }

    private static ByteBuffer nativeBuffer(int size) {
        return ByteBuffer.allocateDirect(size).order(ByteOrder.nativeOrder());
    }

    void submit(NdiReceiver.Packet p) throws IOException {
        boolean pcm = p.name().equals("fowt") || p.name().equals("sowt");
        if (pcm) {
            close();
            write(p.data, p.extra, p.width, 1, p.name().equals("fowt"));
            return;
        }
        if (codec == null || tag != p.tag || rate != p.width || channels != p.height
                || !java.util.Objects.equals(config, p.extra)) {
            close();
            tag = p.tag;
            outputRate = rate = p.width;
            outputChannels = channels = p.height;
            floats = false;
            boolean opus = p.name().equals("Opus");
            String mime = opus ? MediaFormat.MIMETYPE_AUDIO_OPUS : MediaFormat.MIMETYPE_AUDIO_AAC;
            MediaFormat format = MediaFormat.createAudioFormat(mime, rate, channels);
            config = NdiReceiver.Packet.copy(config, p.extra);
            if (opus) {
                if (channels > 2) throw new IOException("Missing Opus channel mapping");
                ByteBuffer head = nativeBuffer(19);
                head.put("OpusHead".getBytes(java.nio.charset.StandardCharsets.US_ASCII))
                        .put((byte)1).put((byte)channels).putShort((short)0).putInt(rate).putShort((short)0).put((byte)0);
                head.flip();
                format.setByteBuffer("csd-0", head);
                format.setByteBuffer("csd-1", nativeBuffer(8));
                ByteBuffer preroll = nativeBuffer(8);
                preroll.putLong(0, 80_000_000L);
                format.setByteBuffer("csd-2", preroll);
            } else {
                if (tag != 255 || config == null) throw new IOException("Missing AAC configuration");
                format.setByteBuffer("csd-0", config.duplicate());
            }
            codec = MediaCodec.createDecoderByType(mime);
            codec.configure(format, null, null, 0);
            codec.start();
        }
        int index = codec.dequeueInputBuffer(10000);
        if (index < 0) throw new IOException("Audio decoder stalled");
        int length = p.data.remaining();
        codec.getInputBuffer(index).put(p.data);
        codec.queueInputBuffer(index, 0, length, p.pts / 10, 0);
        drain();
    }

    void drain() {
        while (codec != null) {
            int index = codec.dequeueOutputBuffer(info, 0);
            if (index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                MediaFormat out = codec.getOutputFormat();
                outputRate = out.getInteger(MediaFormat.KEY_SAMPLE_RATE);
                outputChannels = out.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
                floats = out.containsKey(MediaFormat.KEY_PCM_ENCODING)
                        && out.getInteger(MediaFormat.KEY_PCM_ENCODING) == AudioFormat.ENCODING_PCM_FLOAT;
            } else if (index >= 0) {
                try {
                    if (info.size > 0) write(codec.getOutputBuffer(index), null, outputRate, outputChannels, floats);
                } finally {
                    codec.releaseOutputBuffer(index, false);
                }
            } else break;
        }
    }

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
        if (codec != null) codec.release();
        codec = null;
    }
}
