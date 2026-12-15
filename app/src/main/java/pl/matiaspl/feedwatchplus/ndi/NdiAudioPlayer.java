// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

/**
 * Plays the audio of an NDI source on the device's audio output. The shared receiver
 * fills a jitter buffer: audio held back by Wi-Fi for a moment only changes how full the buffer is. The buffer grows
 * each time it runs empty anyway, further for a source without video. Playback is resampled slightly to follow the
 * measured clock difference between sender and device and to hold the buffer level.
 */
public class NdiAudioPlayer implements AutoCloseable {

    private final long instancePointer;

    public NdiAudioPlayer(NdiSource source) {
        instancePointer = create(source.getSourceName());
    }

    /**
     * Starts playback once the jitter buffer is filled.
     *
     * @return false if no output stream could be opened
     */
    public boolean start() {
        return start(instancePointer);
    }

    public void stop() {
        stop(instancePointer);
    }

    /**
     * Sets the factor the received samples are multiplied by before they are clipped to full scale, see
     * {@link NdiAudioLevel}. Applies to audio received from now on.
     */
    public void setGain(float gain) {
        setGain(instancePointer, gain);
    }

    /**
     * Lowers the jitter buffer's limit once the source turns out to send video too: the video is held back until
     * its audio is heard, and only a few frames can wait. Without video the buffer may grow larger.
     */
    public void limitBufferForVideo() {
        limitBufferForVideo(instancePointer);
    }

    /**
     * Writes the left and right peak levels (0..1) and the left and right mean square of the samples (0..1) played
     * since the last call into {@code levels}, in this order.
     */
    public void takeLevels(float[] levels) {
        takeLevels(instancePointer, levels);
    }

    /**
     * @return true once audio of the source has arrived
     */
    public boolean isReceiving() {
        return isReceiving(instancePointer);
    }

    /**
     * @return the time from audio arriving in the frame sync to hearing it, jitter buffer included, or -1 if not
     *         known (yet)
     */
    public long getOutputLatencyNanos() {
        return outputLatencyNanos(instancePointer);
    }

    /**
     * Writes the jitter buffer's target and what is buffered now (both in milliseconds), how often it ran empty and
     * how many audio frames were dropped on the way into {@code stats}.
     */
    public void getBufferStats(long[] stats) {
        bufferStats(instancePointer, stats);
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        destroy(instancePointer);
    }

    synchronized void write(java.nio.ByteBuffer planes, int count, int rate) {
        if (!closed) push(instancePointer, planes, count, rate);
    }

    private boolean closed;
    private static native void push(long player, java.nio.ByteBuffer planes, int count, int rate);
    private static native long create(String sourceName);

    private static native void destroy(long pPlayer);

    private static native boolean start(long pPlayer);

    private static native void stop(long pPlayer);

    private static native void setGain(long pPlayer, float gain);

    private static native void limitBufferForVideo(long pPlayer);

    private static native void takeLevels(long pPlayer, float[] levels);

    private static native boolean isReceiving(long pPlayer);

    private static native long outputLatencyNanos(long pPlayer);

    private static native void bufferStats(long pPlayer, long[] stats);
}
