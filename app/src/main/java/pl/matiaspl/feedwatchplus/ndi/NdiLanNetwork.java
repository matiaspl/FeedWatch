package pl.matiaspl.feedwatchplus.ndi;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.LinkAddress;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;

import java.net.InetAddress;
import java.net.UnknownHostException;

/** Select the Wi-Fi network for directly attached NDI endpoints. */
final class NdiLanNetwork {
    private NdiLanNetwork() {}

    static long forHost(Context context, String host) {
        if (host == null || !(host.contains(":") || host.matches("[0-9.]+"))) return 0;
        try {
            InetAddress address = InetAddress.getByName(host);
            if (address.isLoopbackAddress() || address.isAnyLocalAddress()) return 0;
            ConnectivityManager cm = context.getSystemService(ConnectivityManager.class);
            if (cm == null) return 0;
            for (Network network : cm.getAllNetworks()) {
                NetworkCapabilities caps = cm.getNetworkCapabilities(network);
                if (caps == null || !caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                        || caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) continue;
                LinkProperties properties = cm.getLinkProperties(network);
                if (properties == null) continue;
                for (LinkAddress local : properties.getLinkAddresses()) {
                    if (sameSubnet(address.getAddress(), local.getAddress().getAddress(), local.getPrefixLength()))
                        return network.getNetworkHandle();
                }
            }
        } catch (UnknownHostException | SecurityException ignored) {
            // Let the default network handle endpoints we cannot classify.
        }
        return 0;
    }

    static boolean sameSubnet(byte[] address, byte[] local, int prefix) {
        if (address.length != local.length || prefix < 0 || prefix > address.length * 8) return false;
        for (int bit = 0; bit < prefix; bit++) {
            int mask = 1 << (7 - bit % 8);
            if ((address[bit / 8] & mask) != (local[bit / 8] & mask)) return false;
        }
        return true;
    }
}
