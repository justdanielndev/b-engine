#ifndef ENGINE_SEEN_H_
#define ENGINE_SEEN_H_

#include <memory>

#include "base/functional/callback.h"
#include "base/time/time.h"

namespace blink {
class URLLoaderThrottle;
}

namespace content {
class WebContents;
}

namespace engine {

enum class Seen { kNot, kNear, kFar };

using SeenCallback = base::OnceCallback<void(Seen, base::Time)>;

void LookForSeen(content::WebContents* contents, SeenCallback done);
std::unique_ptr<blink::URLLoaderThrottle> OnlySeen(Seen how);
std::unique_ptr<blink::URLLoaderThrottle> NotSeen();

}

#endif
