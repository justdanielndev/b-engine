#ifndef ENGINE_DEVICES_H_
#define ENGINE_DEVICES_H_

namespace content {
class BluetoothDelegate;
class HidDelegate;
class SerialDelegate;
class UsbDelegate;
}

namespace engine {

content::BluetoothDelegate* Bluetooth();
content::HidDelegate* Hid();
content::SerialDelegate* Serial();
content::UsbDelegate* Usb();

}

#endif
