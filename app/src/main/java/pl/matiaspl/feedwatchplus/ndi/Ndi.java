// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import android.content.Context;

public final class Ndi {
    public static void initialize(Context context) {
        System.loadLibrary("ndi-wrapper");
    }
}
