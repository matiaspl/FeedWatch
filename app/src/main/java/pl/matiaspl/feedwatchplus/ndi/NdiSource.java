// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import pl.matiaspl.feedwatchplus.sources.VideoSource;

public class NdiSource implements VideoSource {

    // Used by saved manual sources and their existing stable keys.
    public static final String MANUAL_OMT_PREFIX = "omt://";

    private final String name;

    private final String urlAddress;
    private final boolean omt;

    public NdiSource(String name, String urlAddress) {
        this(name, urlAddress, false);
    }

    NdiSource(String name, String urlAddress, boolean omt) {
        this.omt = omt;
        this.name = name == null ? "" : name;
        this.urlAddress = urlAddress == null ? "" : urlAddress;
    }

    @Override
    public String getSourceName() {
        return omt && name.equals(MANUAL_OMT_PREFIX + urlAddress) ? urlAddress : name;
    }

    @Override
    public String getStableKey() {
        return (omt ? "omt:" : "ndi:") + name;
    }

    public String getAudioLevelKey() {
        return name;
    }

    public boolean isOmt() { return omt; }

    public String getUrlAddress() {
        return urlAddress;
    }

    /**
     * @return the address of the machine sending the source, without the port, or null if it is not known
     */
    public String getHost() {
        if (urlAddress.startsWith("[")) {
            // IPv6: [address]:port
            int end = urlAddress.indexOf(']');
            return end > 1 ? urlAddress.substring(1, end) : null;
        }
        int port = urlAddress.lastIndexOf(':');
        String host = port >= 0 ? urlAddress.substring(0, port) : urlAddress;
        return host.isEmpty() ? null : host;
    }

    // No native close needed anymore
    public void close() {
        // no-op
    }
}
