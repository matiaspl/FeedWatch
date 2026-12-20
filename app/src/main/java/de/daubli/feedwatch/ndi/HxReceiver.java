package de.daubli.feedwatch.ndi;

/** Optional SDK receiver. Standard NDI continues to use libnoidea. */
public final class HxReceiver {
    public static native boolean supported();
    static native void capture(NdiReceiver sink, String name, String address, boolean lowBandwidth);
}
