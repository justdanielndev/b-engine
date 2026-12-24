#ifndef ENGINE_CARRY_H_
#define ENGINE_CARRY_H_

#include <string>
#include <string_view>

#include "base/functional/callback_forward.h"

namespace content {
class WebContents;
}

namespace engine {

void Pack(content::WebContents* contents,
          std::string history,
          base::OnceCallback<void(const std::string&)> done);
void Unpack(content::WebContents* contents,
            std::string_view text,
            base::OnceCallback<void(std::string history)> done);

}

#endif
