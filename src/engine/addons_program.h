#ifndef ENGINE_ADDONS_PROGRAM_H_
#define ENGINE_ADDONS_PROGRAM_H_

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/weak_ptr.h"
#include "extensions/browser/api/messaging/message_port.h"

namespace content {
class BrowserContext;
}

namespace extensions {
struct PortId;
}

namespace engine {

std::unique_ptr<extensions::MessagePort> OpenProgram(
    content::BrowserContext* context,
    base::WeakPtr<extensions::MessagePort::ChannelDelegate> channel,
    const std::string& addon,
    const extensions::PortId& port,
    const std::string& name);
void ForgetPrograms(content::BrowserContext* context, std::string_view addon);

}

#endif
