package de.daubli.feedwatch.ndi;

import android.content.Context;

public final class Ndi {
    public static void initialize(Context context) {
        System.loadLibrary("ndi-wrapper");
    }
}
