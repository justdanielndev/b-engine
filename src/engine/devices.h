#ifndef ENGINE_DEVICES_H_
#define ENGINE_DEVICES_H_

#include <string_view>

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
void ForgetDevices(std::string_view host);

}

#endif
