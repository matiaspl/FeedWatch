// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.net.wifi.WifiManager;
import android.content.Context;
import android.util.Log;
import android.view.Choreographer;
import android.view.View;
import android.widget.Toast;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.util.Locale;
import java.util.concurrent.TimeUnit;

import pl.matiaspl.feedwatchplus.MainActivity;
import pl.matiaspl.feedwatchplus.R;
import pl.matiaspl.feedwatchplus.StreamVideoActivity;
import pl.matiaspl.feedwatchplus.StreamVideoRunner;
import pl.matiaspl.feedwatchplus.databinding.StreamVideoActivityBinding;
import pl.matiaspl.feedwatchplus.settings.SettingsStore;
import pl.matiaspl.feedwatchplus.stats.RateMeter;
import pl.matiaspl.feedwatchplus.stats.StreamStats;
import pl.matiaspl.feedwatchplus.view.base.DecoderSurface;
import pl.matiaspl.feedwatchplus.view.base.OpenGLVideoView;

public final class StreamNDIVideoRunner implements StreamVideoRunner, Choreographer.FrameCallback {
    private final StreamVideoActivity activity;
    private final StreamVideoActivityBinding binding;
    private final OpenGLVideoView view;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final float[] levels = new float[4];
    private final long[] buffer = new long[4];
    private final RateMeter incoming = new RateMeter(), outgoing = new RateMeter(), bitrate = new RateMeter();
    private NdiSource source;
    private volatile Session current;
    // The selected router stays connected while separate sessions play its targets.
    private Session routingSession;
    private String routeName;
    private boolean running, audioEnabled;
    private boolean lowBandwidth;
    private long started, reconnects;
    private int tally = -1;

    public StreamNDIVideoRunner(NdiSource source, StreamVideoActivityBinding binding, StreamVideoActivity activity) {
        this.source = source;
        this.binding = binding;
        this.activity = activity;
        view = binding.openGLVideoView;
        view.setOnVideoRectChangedListener(rect -> {
            binding.framingHelperOverlayView.setFramingRect(rect);
            binding.tallyOverlayView.setVideoRect(rect);
        });
    }

    @Override public void start() {
        running = true;
        audioEnabled = new SettingsStore().isAudioEnabled();
        switchSource(source);
        Choreographer.getInstance().postFrameCallback(this);
    }

    public void switchSource(NdiSource next) {
        source = next;
        lowBandwidth = new SettingsStore().getNdiBandwidthMode() == SettingsStore.BANDWIDTH_LOW;
        reconnects = 0;
        started = SystemClock.elapsedRealtime();
        main.removeCallbacksAndMessages(null);
        stopRouting();
        activity.onNdiBandwidthChanged(lowBandwidth);
        if (running) connect(source, true);
    }

    public void setBandwidthMode(int mode) {
        new SettingsStore().setNdiBandwidthMode(mode);
        switchSource(source);
    }

    private void connect(NdiSource endpoint, boolean followRouting) {
        disconnect();
        Session session = new Session(endpoint, followRouting);
        current = session;
        session.player.setGain(new SettingsStore().getNdiAudioLevel(source.getAudioLevelKey()).getGain());
        setAudioEnabled(audioEnabled);
        session.start();
    }

    private void disconnect() {
        Session old = current;
        current = null;
        if (old != null) {
            if (old != routingSession) old.stopNetwork();
            old.stopPlayback();
        }
        view.setDecoderSurface(null);
        view.setVisibility(View.INVISIBLE);
        tally = -1;
        binding.tallyOverlayView.updateTally(false, false);
        activity.onTallyState(false, false);
    }

    private void stopRouting() {
        if (routingSession != null) routingSession.stopNetwork();
        routingSession = null;
        routeName = null;
    }

    private void onRoute(Session router, String name) {
        if (current != router && routingSession != router) return;
        routingSession = router;
        if (name.equals(routeName)) return;
        routeName = name;
        disconnect();
        activity.onStreamSignalLost();
        if (!name.isEmpty()) openRoute(router, name);
    }

    private void openRoute(Session router, String name) {
        if (routingSession != router || !name.equals(routeName) || current != null) return;
        NdiSource target = MainActivity.findDiscoveredNdiSource(name);
        if (target == null) {
            main.postDelayed(() -> openRoute(router, name), 1000);
        } else if (!target.getUrlAddress().equals(router.endpoint.getUrlAddress())) {
            Log.i("FeedWatch", "Following NDI route to " + target.getSourceName());
            connect(target, false);
        }
    }

    @Override public void stopStream() {
        running = false;
        Choreographer.getInstance().removeFrameCallback(this);
        main.removeCallbacksAndMessages(null);
        stopRouting();
        disconnect();
    }

    @Override public void shutdown() {
        stopStream();
        activity.finish();
    }

    @Override public void setAudioEnabled(boolean enabled) {
        audioEnabled = enabled;
        Session s = current;
        if (s == null) return;
        s.delay = 0;
        s.rx.enabled = false;
        s.rx.audio.clear();
        if (enabled) {
            s.rx.enabled = s.player.start();
            if (!s.rx.enabled) message("Audio output unavailable");
        } else s.player.stop();
    }

    @Override public void setNdiAudioLevel(NdiAudioLevel level) {
        if (current != null) current.player.setGain(level.getGain());
    }

    private void message(String text) {
        Toast.makeText(activity, text, Toast.LENGTH_LONG).show();
    }

    @Override public void doFrame(long now) {
        if (!running) return;
        Session s = current;
        if (s != null) {
            if (s.rx.enabled) {
                s.player.takeLevels(levels);
                activity.onAudioLevels(levels[0], levels[1], levels[2], levels[3], s.player.isReceiving());
                long latency = s.player.getOutputLatencyNanos();
                if (latency > 0) s.delay = s.delay == 0 ? latency : s.delay + (latency - s.delay) / 32;
            }
            if (tally != s.rx.tally) {
                tally = s.rx.tally;
                binding.tallyOverlayView.updateTally((tally & 1) != 0, (tally & 2) != 0);
                activity.onTallyState((tally & 1) != 0, (tally & 2) != 0);
            }
        }
        Choreographer.getInstance().postFrameCallback(this);
    }

    // One session owns all resources for one TCP connection. No packets cross reconnects.
    private final class Session {
        final NdiSource endpoint;
        final boolean low = lowBandwidth;
        final long opened = SystemClock.elapsedRealtime();
        final NdiReceiver rx;
        final NdiAudioPlayer player;
        final Thread video = new Thread(this::playVideo, "NDI-video");
        final Thread audio = new Thread(this::playAudio, "NDI-audio");
        final Thread network = new Thread(this::receive, "NDI-capture");
        volatile long delay, shown, audioOffset;
        volatile String decoder = StreamStats.UNKNOWN;
        volatile String format = StreamStats.UNKNOWN;
        private DecoderSurface target;
        private HxDecoder hx;
        private SpeedHQ shq;
        private VmxDecoder vmx;
        private int vmxFlags;
        private final OmtReceiver omt;
        private volatile boolean playbackStopped;
        private int width, height, displayHeight, tag;
        private float fps;
        private boolean formatPending;
        private long nextReport;

        Session(NdiSource endpoint, boolean followRouting) {
            this.endpoint = endpoint;
            rx = new NdiReceiver(followRouting ? name -> main.post(() -> onRoute(this, name)) : null);
            player = new NdiAudioPlayer(endpoint);
            omt = endpoint.isOmt() ? new OmtReceiver(rx) : null;
        }

        void start() {
            video.start();
            audio.start();
            network.start();
        }

        void stopNetwork() {
            rx.stopped = true;
            network.interrupt();
            if (omt != null) omt.close();
        }

        void stopPlayback() {
            playbackStopped = true;
            rx.enabled = false;
            video.interrupt();
            audio.interrupt();
            player.close();
        }

        void receive() {
            WifiManager.WifiLock wifiLock = null;
            try {
                if (omt == null) {
                    int port = portOf(endpoint);
                    long network = NdiLanNetwork.forHost(activity, endpoint.getHost());
                    if (network != 0) {
                        WifiManager wifi = (WifiManager) activity.getApplicationContext()
                                .getSystemService(Context.WIFI_SERVICE);
                        if (wifi != null) {
                            try {
                                wifiLock = wifi.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "FeedWatch:NDI");
                                wifiLock.acquire();
                            } catch (SecurityException e) {
                                Log.w("FeedWatch", "Wi-Fi performance lock unavailable", e);
                            }
                        }
                    }
                    rx.capture(endpoint.getHost(), port, false, low, network);
                    if (!rx.stopped && rx.retryWithSpeedHqRows) {
                        Log.i("FeedWatch", "Retrying NDI with SpeedHQ row support: " + endpoint.getSourceName());
                        rx.capture(endpoint.getHost(), port, true, low, network);
                    }
                } else {
                    omt.capture(endpoint.getHost(), portOf(endpoint));
                }
            } catch (IOException | RuntimeException e) {
                if (!rx.stopped) Log.w("FeedWatch", "Receive failed", e);
            } finally {
                if (wifiLock != null && wifiLock.isHeld()) wifiLock.release();
            }
            if (!rx.stopped) main.post(this::onDisconnected);
        }

        private void onDisconnected() {
            if (current == this && !endpoint.isOmt() && !low
                    && new SettingsStore().getNdiBandwidthMode() == SettingsStore.BANDWIDTH_AUTO
                    && SystemClock.elapsedRealtime() - opened < 10_000) {
                lowBandwidth = true;
                activity.onNdiBandwidthChanged(true);
                Log.i("FeedWatch", "Retrying NDI with low bandwidth after early disconnect");
            }
            if (routingSession == this) {
                stopRouting();
            } else if (current != this) {
                return;
            }
            disconnect();
            Session router = routingSession;
            String name = routeName;
            main.postDelayed(() -> {
                if (!running || current != null) return;
                reconnects++;
                if (router != null) openRoute(router, name);
                else if (routingSession == null) connect(source, true);
            }, 1000);
        }

        private int portOf(NdiSource source) {
            String address = source.getUrlAddress();
            return Integer.parseInt(address.substring(address.lastIndexOf(':') + 1));
        }

        void playAudio() {
            boolean warned = false;
            try (AudioDecoder codec = new AudioDecoder(player)) {
                while (!playbackStopped) {
                    NdiReceiver.Packet p = rx.audio.ready.poll(10, TimeUnit.MILLISECONDS);
                    try {
                        if (!rx.enabled) codec.close();
                        else if (p == null) codec.drain();
                        else {
                            codec.submit(p);
                            if (p.pts > 0) audioOffset = p.arrival - p.pts * 100;
                        }
                    } catch (IOException | RuntimeException e) {
                        codec.close();
                        rx.audio.dropped.incrementAndGet();
                        if (!warned) {
                            warned = true;
                            Log.w("FeedWatch", "Audio decoding failed", e);
                            main.post(() -> { if (current == this) message("Audio decoding failed"); });
                        }
                    } finally {
                        if (p != null) rx.audio.recycle(p);
                    }
                }
            } catch (InterruptedException stopped) {
                Thread.currentThread().interrupt();
            }
        }

        void resetVideo() {
            if (hx != null) hx.close();
            if (shq != null) shq.close();
            if (vmx != null) vmx.close();
            vmx = null;
            hx = null;
            shq = null;
            target = null;
        }

        void configure(NdiReceiver.Packet p) {
            resetVideo();
            tag = p.tag;
            width = p.width;
            height = p.height;
            displayHeight = p.displayHeight();
            fps = p.fps;
            format = p.name();
            formatPending = true;
            if (omt != null) {
                vmxFlags = p.flags;
                vmx = new VmxDecoder(p);
                decoder = "SW libvmx";
            } else if (p.hx()) {
                target = new DecoderSurface(width, height, p.alpha(), view::requestRender);
                hx = new HxDecoder(format, target);
            } else {
                if (!format.matches("SHQ[027]") || width % 2 != 0 || (long)width * displayHeight > 33554432)
                    throw new UnsupportedOperationException("Unsupported format " + format);
                shq = new SpeedHQ(p);
                decoder = "SW FFmpeg";
            }
            DecoderSurface output = target;
            main.post(() -> {
                if (current != this) return;
                view.setVisibility(View.VISIBLE);
                view.setDecoderSurface(output);
                player.limitBufferForVideo();
            });
        }

        void presented(int count) {
            if (count == 0) return;
            if (formatPending) {
                formatPending = false;
                int w = width, h = displayHeight;
                String name = format;
                float rate = fps;
                main.post(() -> { if (current == this) activity.onVideoFormat(w, h, rate, name); });
            }
            shown += count;
            long now = SystemClock.elapsedRealtime();
            if (now >= nextReport) {
                Log.d("FeedWatch", format + " received=" + rx.frames + " submitted=" + shown
                        + " dropped=" + rx.video.dropped.get() + " queue=" + rx.video.ready.size()
                        + " audioDelayMs=" + delay / 1_000_000);
                nextReport = now + 60_000;
            }
        }

        void playVideo() {
            try {
                while (!playbackStopped) {
                    NdiReceiver.Packet p = rx.video.ready.poll(hx == null ? 100 : 4, TimeUnit.MILLISECONDS);
                    try {
                        if (hx != null) presented(hx.drain(target.surface));
                        if (p == null) continue;
                        if (tag != p.tag || width != p.width || height != p.height || displayHeight != p.displayHeight()
                                || (omt != null && vmxFlags != p.flags)) configure(p);
                        if (fps != p.fps) {
                            fps = p.fps;
                            formatPending = true;
                        }
                        long due = dueNanos(p.arrival, p.pts != 0 ? p.pts : p.timecode, audioOffset, delay);
                        if (hx != null) {
                            // Wait for GL only on startup/context recreation. Keep the keyframe.
                            while (target.surface == null && !playbackStopped) Thread.sleep(5);
                            waitUntil(due - 50_000_000L);
                            if (!hx.submit(p, target.surface, due / 1000, this::presented)) {
                                rx.video.dropped.incrementAndGet();
                                rx.request.set(true);
                            }
                            decoder = hx.description;
                        } else {
                            VmxDecoder vmxOwner = vmx;
                            SpeedHQ owner = shq;
                            ByteBuffer frame = vmxOwner != null ? vmxOwner.frame(p) : owner.frame(p);
                            if (frame == null) {
                                rx.video.dropped.incrementAndGet();
                                continue;
                            }
                            waitUntil(due - 16_000_000L);
                            int w = width, h = displayHeight;
                            main.post(() -> {
                                Runnable recycle = vmxOwner != null
                                        ? () -> vmxOwner.recycle(frame) : () -> owner.recycle(frame);
                                if (current == this)
                                    view.updateFrame(frame, w, h,
                                            vmxOwner != null ? vmxOwner.outputType : FourCCType.UYVY, recycle);
                                else recycle.run();
                            });
                            presented(1);
                        }
                    } catch (IllegalStateException e) {
                        if (hx == null) throw e;
                        Log.w("FeedWatch", "Resetting HX decoder", e);
                        hx.failed("codec error");
                        rx.request.set(true);
                    } finally {
                        if (p != null) rx.video.recycle(p);
                    }
                }
            } catch (InterruptedException stopped) {
                Thread.currentThread().interrupt();
            } catch (RuntimeException e) {
                Log.e("FeedWatch", "Video failed", e);
                main.post(() -> { if (current == this) message("Video unavailable: " + e.getMessage()); });
            } finally {
                resetVideo();
            }
        }
    }

    static long dueNanos(long arrival, long timestamp, long audioOffset, long delay) {
        if (delay <= 0) return arrival;
        long mapped = timestamp * 100 + audioOffset;
        // Some senders use unrelated clocks or omit PTS entirely.
        long base = timestamp > 0 && audioOffset != 0 && Math.abs(mapped - arrival) < 500_000_000L
                ? mapped : arrival;
        return base + Math.min(delay, 500_000_000L);
    }

    private static void waitUntil(long due) throws InterruptedException {
        long left = due - System.nanoTime();
        if (left > 0) TimeUnit.NANOSECONDS.sleep(left);
    }

    @Override public void collectStats(StreamStats stats) {
        Session s = current;
        stats.add(R.string.stats_duration, StreamStats.duration(SystemClock.elapsedRealtime() - started));
        stats.add(R.string.stats_connections, s != null && s.rx.connected ? "1" : "0");
        stats.add(R.string.stats_reconnects, Long.toString(reconnects));
        if (s == null) return;
        NdiReceiver rx = s.rx;
        stats.add(R.string.stats_codec, s.format);
        stats.add(R.string.stats_decoder, s.decoder);
        float rate = bitrate.update(rx.bytes);
        stats.add(R.string.stats_bandwidth, rate < 0 ? StreamStats.UNKNOWN : String.format(Locale.US, "%.2f Mbps", rate * 8e-6));
        stats.add(R.string.stats_received, StreamStats.frameRate(incoming.update(rx.frames)));
        stats.add(R.string.stats_shown, StreamStats.frameRate(outgoing.update(s.shown)));
        stats.add(R.string.stats_frames, StreamStats.count(rx.frames));
        stats.add(R.string.stats_dropped, StreamStats.countOf(rx.video.dropped.get(), rx.frames));
        stats.add(R.string.stats_queue, Integer.toString(rx.video.ready.size()));
        stats.add(R.string.stats_keyframes, Long.toString(rx.requests));
        if (rx.enabled) {
            s.player.getBufferStats(buffer);
            stats.add(R.string.stats_audio_delay, s.delay > 0 ? StreamStats.millis(s.delay / 1e6f) : StreamStats.UNKNOWN);
            stats.add(R.string.stats_audio_buffer, activity.getString(R.string.stats_audio_buffer_value, buffer[1], buffer[0]));
            stats.add(R.string.stats_audio_underruns, StreamStats.count(buffer[2]));
            stats.add(R.string.stats_audio_dropped, StreamStats.count(rx.audio.dropped.get()));
            stats.add(R.string.stats_audio_overflow, StreamStats.count(buffer[3]));
        } else stats.add(R.string.stats_audio_delay, activity.getString(R.string.stats_audio_off));
    }
}
