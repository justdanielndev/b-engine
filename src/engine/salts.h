#ifndef ENGINE_SALTS_H_
#define ENGINE_SALTS_H_

#include <string>
#include <string_view>

#include "base/functional/callback_forward.h"

namespace base {
class Time;
}

namespace blink {
class StorageKey;
}

namespace engine {

void SaltFor(const std::string& space,
             const blink::StorageKey& key,
             base::OnceCallback<void(const std::string&)> done);
void ForgetSalts(std::string_view domain, base::Time from);

}

#endif
