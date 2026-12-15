// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus;

import android.app.Application;
import android.content.Context;

public class FeedWatchApplication extends Application {

    private static Context context;
    ControlApi controlApi;

    public void onCreate() {
        super.onCreate();
        FeedWatchApplication.context = getApplicationContext();
        controlApi = new ControlApi(this);
    }

    public static Context getAppContext() {
        return FeedWatchApplication.context;
    }
}
