// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaFormat;
import android.os.Build;
import android.util.Log;
import android.view.Surface;

import pl.matiaspl.feedwatchplus.view.base.DecoderSurface;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.Locale;
import java.util.HashMap;
import java.util.Map;

final class HxDecoder implements AutoCloseable {
    private final MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
    private final boolean hevc;
    private final String mime;
    private final DecoderSurface output;
    private MediaCodec codec;
    private Surface surface;
    private byte[][] config;
    private final Map<String, Integer> failures = new HashMap<>();
    private String selected;
    private int outputs;
    String description = "Waiting for keyframe";

    HxDecoder(String name, DecoderSurface output) {
        this.output = output;
        hevc = name.equals("HEVC") || name.equals("AEVC");
        mime = hevc ? MediaFormat.MIMETYPE_VIDEO_HEVC : MediaFormat.MIMETYPE_VIDEO_AVC;
    }

    private static boolean hardware(MediaCodecInfo candidate) {
        if (Build.VERSION.SDK_INT >= 29) return candidate.isHardwareAccelerated();
        String name = candidate.getName().toLowerCase(Locale.ROOT);
        return !name.startsWith("omx.google.") && !name.startsWith("c2.android.")
                && !name.startsWith("c2.google.") && !name.contains(".sw.");
    }

    private void configure(NdiReceiver.Packet p, Surface target) {
        MediaCodecInfo[] codecs = new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos();
        for (boolean preferHardware : new boolean[]{true, false}) {
            for (MediaCodecInfo candidate : codecs) {
                if (failures.getOrDefault(candidate.getName(), 0) >= 2) continue;
                if (candidate.isEncoder() || hardware(candidate) != preferHardware
                        || !Arrays.asList(candidate.getSupportedTypes()).contains(mime)) continue;
                try {
                    // NDI reports the visible height. Alpha HX appends an equally tall luma mask.
                    int codedHeight = p.alpha() ? p.height * 2 : p.height;
                    MediaFormat format = MediaFormat.createVideoFormat(mime, p.width, codedHeight);
                    for (int i = 0; i < config.length; i++) format.setByteBuffer("csd-" + i, ByteBuffer.wrap(config[i]));
                    MediaCodecInfo.CodecCapabilities caps = candidate.getCapabilitiesForType(mime);
                    if (!caps.isFormatSupported(format)) continue;
                    if (Build.VERSION.SDK_INT >= 30 && caps.isFeatureSupported("low-latency"))
                        format.setInteger(MediaFormat.KEY_LOW_LATENCY, 1);
                    format.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, Math.max(p.width * codedHeight, p.data.remaining()));
                    codec = MediaCodec.createByCodecName(candidate.getName());
                    codec.configure(format, target, null, 0);
                    codec.start();
                    surface = target;
                    selected = candidate.getName();
                    outputs = 0;
                    description = (preferHardware ? "HW " : "SW ") + codec.getName();
                    Log.i("FeedWatch", description);
                    return;
                } catch (IOException | RuntimeException e) {
                    Log.w("FeedWatch", "Cannot start " + candidate.getName(), e);
                    close();
                }
            }
        }
        throw new UnsupportedOperationException("No compatible decoder for " + mime);
    }

    boolean submit(NdiReceiver.Packet p, Surface target, long presentationUs,
            java.util.function.IntConsumer presented) {
        if (surface != target) close();
        if (p.key() || p.extra != null) {
            byte[][] next = AnnexB.config(hevc, p.extra, p.data);
            if (next != null && !Arrays.deepEquals(next, config)) {
                close();
                failures.clear();
                config = next;
            }
        }
        if (codec == null) {
            if (target == null || !p.key() || config == null) return false;
            configure(p, target);
        }
        // A slow first output or a busy Surface is normal. Drain output while
        // waiting so the decoder can recycle its buffers without a restart.
        int index = -1;
        for (int attempt = 0; attempt < 20 && index < 0; attempt++) {
            index = codec.dequeueInputBuffer(10000);
            if (index < 0) presented.accept(drain(target));
        }
        if (index < 0) {
            failed("input stalled");
            return false;
        }
        ByteBuffer input = codec.getInputBuffer(index);
        int size = p.data.remaining();
        if (input.remaining() < size) {
            failed("access unit exceeds input buffer");
            return false;
        }
        input.put(p.data);
        codec.queueInputBuffer(index, 0, size, presentationUs, 0);
        return true;
    }

    int drain(Surface current) {
        if (current != surface) close();
        int count = 0;
        while (codec != null) {
            int index = codec.dequeueOutputBuffer(info, 0);
            if (index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                MediaFormat format = codec.getOutputFormat();
                output.setFullColorRange(format.containsKey(MediaFormat.KEY_COLOR_RANGE)
                        && format.getInteger(MediaFormat.KEY_COLOR_RANGE) == MediaFormat.COLOR_RANGE_FULL);
                continue;
            }
            if (index == MediaCodec.INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (index < 0) break;
            long now = System.nanoTime();
            long due = info.presentationTimeUs * 1000;
            codec.releaseOutputBuffer(index, Math.max(now, Math.min(due, now + 250_000_000L)));
            if (++outputs == 50) failures.remove(selected);
            count++;
        }
        return count;
    }

    // A component may accept the format but never produce usable output.
    // Retry once, then try the next decoder at a random access point.
    void failed(String reason) {
        if (codec != null) {
            failures.put(selected, failures.getOrDefault(selected, 0) + 1);
            Log.w("FeedWatch", selected + ": " + reason + " after " + outputs + " frames");
            close();
        }
    }

    @Override public void close() {
        if (codec != null) codec.release();
        codec = null;
        surface = null;
    }
}
