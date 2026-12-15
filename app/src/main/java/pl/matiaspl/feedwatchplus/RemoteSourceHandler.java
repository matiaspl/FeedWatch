// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus;

import androidx.annotation.Nullable;

// TODO (TODO.md, remote control): retain the activity registry for local switching.
final class RemoteSourceHandler {

    // the newest stream, in front or playing audio with the screen off; cleared when it is destroyed
    @Nullable
    private static StreamVideoActivity streamActivity;

    static void setStreamActivity(StreamVideoActivity activity) {
        streamActivity = activity;
    }

    /**
     * @return the newest stream, unless it was closed
     */
    @Nullable
    static StreamVideoActivity getStreamActivity() {
        return streamActivity;
    }

    static void clearStreamActivity(StreamVideoActivity activity) {
        if (streamActivity == activity) {
            streamActivity = null;
        }
    }

}
