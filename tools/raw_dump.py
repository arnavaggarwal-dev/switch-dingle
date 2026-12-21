"""Print the raw bytes the 8BitDo dongle sends, in hex, whenever any byte changes (and which bytes changed).

Needs the dongle on the WinUSB driver (Zadig) and:  pip install pyusb libusb-package
Run:  python tools/raw_dump.py     (Ctrl+C to stop)
"""
import libusb_package
import usb.core
import usb.util
from usb.backend import libusb1

backend = libusb1.get_backend(find_library=libusb_package.find_library)
dev = usb.core.find(idVendor=0x2DC8, backend=backend)
if dev is None:
    raise SystemExit("dongle (vendor 2DC8) not found - plugged in? driver swapped to WinUSB with Zadig?")
dev.set_configuration()
intf = dev.get_active_configuration()[(0, 0)]


def ep(direction):
    return usb.util.find_descriptor(
        intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == direction)


ep_in, ep_out = ep(usb.util.ENDPOINT_IN), ep(usb.util.ENDPOINT_OUT)
print(f"IN 0x{ep_in.bEndpointAddress:02X}  OUT 0x{ep_out.bEndpointAddress:02X}")

last = None
while True:
    try:
        data = bytes(ep_in.read(ep_in.wMaxPacketSize, timeout=1000))
    except usb.core.USBTimeoutError:
        continue
    if data != last:
        diff = [i for i in range(len(data)) if last is None or i >= len(last) or data[i] != last[i]]
        last = data
        print(data.hex(" "), " changed bytes:", diff)
#Xbox B -> switches byte10 from 00 to 02, release changes it back
#Xbox A -> switches byte10 from 00 to 01, release changes it back
#Xbox X -> switches byte10 from 00 to 04, release changes it back
#Xbox Y -> switches byte10 from 00 to 08, release changes it back
#Xbox + -> switches byte10 from 00 to 80, release changes it back
#Xbox - -> switches byte10 from 00 to 40, release changes it back
#Xbox UP -> switches byte11 from 00 to 04, release changes it back
#Xbox DOWN -> switches byte11 from 00 to 14, release changes it back
#Xbox RIGHT -> switches byte11 from 00 to 0c, release changes it back
#Xbox LEFT -> switches byte11 from 00 to 1c, release changes it back
        #