package pl.matiaspl.feedwatchplus;

import android.app.Activity;
import android.app.Application;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import android.widget.Switch;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.IOException;
import java.util.UUID;
import java.util.concurrent.*;

import pl.matiaspl.feedwatchplus.ControlServer.Reply;
import pl.matiaspl.feedwatchplus.ndi.NdiSource;
import pl.matiaspl.feedwatchplus.sources.VideoSource;

final class ControlApi implements Application.ActivityLifecycleCallbacks {
    private static final int PORT = 8765;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService lifecycle = Executors.newSingleThreadExecutor();
    private final SharedPreferences preferences;
    private Activity current;
    private volatile int generation;
    private ControlServer server; // lifecycle thread only

    ControlApi(Application app) {
        preferences = app.getSharedPreferences("remote_control", 0);
        app.registerActivityLifecycleCallbacks(this);
    }

    void configure(SettingsActivity activity) {
        Switch toggle = activity.findViewById(R.id.control_enabled);
        toggle.setChecked(preferences.getBoolean("enabled", false));
        toggle.setOnCheckedChangeListener((button, enabled) -> {
            preferences.edit().putBoolean("enabled", enabled)
                    .putString("token", enabled ? UUID.randomUUID().toString() : null).apply();
            restart();
        });
    }

    private void restart() {
        int session = ++generation;
        String token = preferences.getString("token", null);
        boolean start = current != null && preferences.getBoolean("enabled", false) && token != null;
        display(start ? R.string.control_starting : R.string.control_disabled, "");
        lifecycle.execute(() -> {
            if (server != null) server.close();
            server = null;
            if (!start || session != generation) return;
            try {
                server = new ControlServer(PORT, token, (method, path) -> {
                    FutureTask<Reply> task = new FutureTask<>(() -> {
                        if (session != generation || current == null || current.isFinishing()) return conflict();
                        return route(current, method, path);
                    });
                    main.post(task);
                    try {
                        return task.get(3, TimeUnit.SECONDS);
                    } finally {
                        task.cancel(false);
                    }
                });
                main.post(() -> {
                    if (generation == session) display(R.string.control_running, token);
                });
            } catch (IOException e) {
                main.post(() -> {
                    if (generation == session) display(R.string.control_failed, "");
                });
            }
        });
    }

    private void display(int message, String token) {
        if (current instanceof SettingsActivity) {
            TextView detail = current.findViewById(R.id.control_detail);
            detail.setText(current.getString(message, PORT, token));
        }
    }

    static JSONObject source(VideoSource source) throws JSONException {
        String id = Base64.encodeToString(source.getStableKey().getBytes(java.nio.charset.StandardCharsets.UTF_8),
                Base64.URL_SAFE | Base64.NO_WRAP | Base64.NO_PADDING);
        JSONObject data = new JSONObject().put("id", id).put("name", source.getSourceName());
        if (source instanceof NdiSource) {
            NdiSource network = (NdiSource) source;
            return data.put("type", network.isOmt() ? "omt" : "ndi").put("address", network.getUrlAddress());
        }
        return data.put("type", "usb");
    }

    static Reply conflict() {
        return new Reply(409, "{\"error\":\"command unavailable on this screen\"}");
    }

    static Reply route(Activity activity, String method, String path) throws JSONException {
        StreamVideoActivity player = activity instanceof StreamVideoActivity ? (StreamVideoActivity) activity : null;
        if ("GET".equals(method)) {
            if (path.equals("/v1/status")) {
                JSONObject status = new JSONObject().put("screen", activity.getClass().getSimpleName());
                if (player != null) player.describeStream(status);
                return new Reply(200, status.toString());
            }
            if (path.equals("/v1/sources")) {
                JSONArray list = new JSONArray();
                for (NdiSource s : MainActivity.networkSources()) list.put(source(s));
                return new Reply(200, list.toString());
            }
        } else if ("POST".equals(method)) {
            if (path.startsWith("/v1/play/")) {
                String id = path.substring("/v1/play/".length());
                for (NdiSource s : MainActivity.networkSources()) {
                    if (!source(s).getString("id").equals(id)) continue;
                    if (activity instanceof MainActivity) {
                        ((MainActivity) activity).playRemote(s);
                    } else if (player == null || !player.playRemote(s)) return conflict();
                    return new Reply(202, "{\"accepted\":true}");
                }
                return new Reply(404, "{\"error\":\"unknown source\"}");
            }
            if (path.equals("/v1/stop") || path.matches("/v1/(audio|zebra|focus|grid|waveform|vectorscope)/(on|off)")) {
                if (player == null || !player.control(path)) return conflict();
                return new Reply(202, "{\"accepted\":true}");
            }
        }
        return new Reply(404, "{\"error\":\"unknown route\"}");
    }

    @Override public void onActivityResumed(Activity activity) {
        current = activity;
        restart();
    }

    @Override public void onActivityPaused(Activity activity) {
        if (current == activity) {
            current = null;
            restart();
        }
    }

    @Override public void onActivityCreated(Activity a, Bundle b) {}
    @Override public void onActivityStarted(Activity a) {}
    @Override public void onActivityStopped(Activity a) {}
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) {}
    @Override public void onActivityDestroyed(Activity a) {}
}
