package de.daubli.feedwatch.ndi;

import android.content.Context;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.util.Log;
import java.util.ArrayDeque;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

@SuppressWarnings("deprecation") // resolveService is available on API 25.
public final class NdiFinder implements NsdManager.DiscoveryListener {
    private final NsdManager manager;
    private final Map<String, NdiSource> sources = new LinkedHashMap<>();
    private final Map<String, NsdServiceInfo> active = new LinkedHashMap<>();
    private final ArrayDeque<NsdServiceInfo> pending = new ArrayDeque<>();
    private volatile NdiSource[] snapshot = {};
    private final ExecutorService lookups = Executors.newFixedThreadPool(2);
    private final Map<String, List<NdiSource>> directory = new LinkedHashMap<>();
    private final Map<String, Long> lastAttempt = new LinkedHashMap<>();
    private String extra;
    private boolean resolving, closed, started;

    public NdiFinder(Context context, String extra) {
        manager = context.getApplicationContext().getSystemService(NsdManager.class);
        this.extra = extra;
    }

    public synchronized void setExtraIps(String addresses) {
        if (!java.util.Objects.equals(extra, addresses)) {
            directory.clear();
            lastAttempt.clear();
            extra = addresses;
        }
    }

    public synchronized void waitForSources(int timeout) {
        if (closed) return;
        if (!started && manager != null) {
            try {
                manager.discoverServices("_ndi._tcp.", NsdManager.PROTOCOL_DNS_SD, this);
                started = true;
            } catch (RuntimeException e) {
                Log.w("NDI", "Discovery unavailable", e);
            }
        }
        if (extra != null) for (String item : extra.split(",")) {
            String host = item.trim();
            if (host.isEmpty() || host.contains(":")) continue;
            long now = android.os.SystemClock.elapsedRealtime();
            Long last = lastAttempt.get(host);
            if (last != null && now - last < 15000) continue;
            lastAttempt.put(host, now);
            lookups.execute(() -> refreshHost(host, now));
        }
        try {
            wait(timeout);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    private void refreshHost(String host, long attempt) {
        List<NdiSource> found;
        try {
            found = NdiHostDirectory.query(host);
        } catch (java.io.IOException | org.xml.sax.SAXException |
                 javax.xml.parsers.ParserConfigurationException | SecurityException e) {
            Log.d("NDI", "No directory for " + host, e);
            found = java.util.Collections.emptyList();
        }
        synchronized (this) {
            if (closed || !Long.valueOf(attempt).equals(lastAttempt.get(host))) return;
            directory.put(host, found);
            notifyAll();
        }
    }

    public synchronized NdiSource[] getCurrentSources() {
        Map<String, NdiSource> result = new LinkedHashMap<>();
        for (NdiSource s : sources.values()) result.put(s.getUrlAddress(), s);
        if (extra != null) for (String item : extra.split(",")) {
            String name = item.trim();
            if (name.isEmpty()) continue;
            List<NdiSource> found = directory.get(name);
            if (found != null && !found.isEmpty()) {
                for (NdiSource s : found) result.putIfAbsent(s.getUrlAddress(), s);
                continue;
            }
            String address = endpoint(name);
            result.putIfAbsent(address, new NdiSource(name, address));
        }
        snapshot = result.values().toArray(new NdiSource[0]);
        return snapshot;
    }

    static String endpoint(String host) {
        return host.contains(":") ? host : host + ":5961";
    }

    public NdiSource getFromQueriedSources(String name) {
        for (NdiSource s : snapshot) if (name.equals(s.getSourceName())) return s;
        throw new IllegalArgumentException("Source disappeared: " + name);
    }

    @Override public synchronized void onServiceFound(NsdServiceInfo info) {
        if (closed) return;
        active.put(info.getServiceName(), info);
        pending.add(info);
        resolveNext();
    }

    // Older Android NSD implementations accept only one outstanding resolution.
    private void resolveNext() {
        while (!closed && !resolving && !pending.isEmpty()) {
            NsdServiceInfo item = pending.remove();
            String name = item.getServiceName();
            if (active.get(name) != item) continue;
            resolving = true;
            try {
                manager.resolveService(item, new NsdManager.ResolveListener() {
                    @Override public void onServiceResolved(NsdServiceInfo info) {
                        synchronized (NdiFinder.this) {
                            if (!closed && active.get(name) == item && info.getHost() != null) {
                                String host = info.getHost().getHostAddress();
                                if (host.contains(":")) host = "[" + host + "]";
                                sources.put(name, new NdiSource(name, host + ":" + info.getPort()));
                                NdiFinder.this.notifyAll();
                            }
                            resolving = false;
                            resolveNext();
                        }
                    }
                    @Override public void onResolveFailed(NsdServiceInfo info, int code) {
                        synchronized (NdiFinder.this) {
                            resolving = false;
                            resolveNext();
                        }
                    }
                });
            } catch (RuntimeException e) {
                resolving = false;
                Log.w("NDI", "Cannot resolve " + name, e);
            }
        }
    }

    @Override public synchronized void onServiceLost(NsdServiceInfo info) {
        active.remove(info.getServiceName());
        sources.remove(info.getServiceName());
        notifyAll();
    }

    @Override public synchronized void onStartDiscoveryFailed(String type, int error) { started = false; }
    @Override public void onStopDiscoveryFailed(String type, int error) {}
    @Override public void onDiscoveryStarted(String type) {}
    @Override public synchronized void onDiscoveryStopped(String type) { started = false; }

    public synchronized void close() {
        closed = true;
        lookups.shutdownNow();
        notifyAll();
        if (started) {
            try { manager.stopServiceDiscovery(this); }
            catch (IllegalArgumentException ignored) { /* already stopped */ }
        }
    }
}
