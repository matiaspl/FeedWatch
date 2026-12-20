// Modified for FeedWatch by the matiaspl fork (application and package identity).
package de.daubli.feedwatch.ndi;

import android.content.Context;

public final class Ndi {
    private static boolean hxDecoders;

    public static void initialize(Context context) {
        // libndi resolves these versioned SONAMEs with dlopen. Load them before
        // ndi-wrapper brings libndi into the Android linker namespace.
        try {
            System.loadLibrary("avutil-ndi");
            System.loadLibrary("avcodec-ndi");
            hxDecoders = true;
        } catch (UnsatisfiedLinkError e) {
            android.util.Log.i("FeedWatch", "HX decoder libraries unavailable: " + e.getMessage());
        }
        System.loadLibrary("ndi-wrapper");
    }

    public static boolean hasHxDecoders() {
        return hxDecoders;
    }
}
