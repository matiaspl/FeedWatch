// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.uvc;

import android.hardware.usb.UsbDevice;
import pl.matiaspl.feedwatchplus.sources.VideoSource;

public class UVCSource implements VideoSource {

    UsbDevice usbDevice;

    public UVCSource(UsbDevice usbDevice) {
        this.usbDevice = usbDevice;
    }

    public UsbDevice getUsbDevice() {
        return usbDevice;
    }

    @Override
    public String getSourceName() {
        return usbDevice.getProductName();
    }

    // vendor and product id instead of the name: the name can be empty, the serial needs USB permission
    @Override
    public String getStableKey() {
        return "uvc:" + usbDevice.getVendorId() + ":" + usbDevice.getProductId();
    }
}
