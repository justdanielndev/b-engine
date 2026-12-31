#ifndef ENGINE_FENCE_H_
#define ENGINE_FENCE_H_

#include <string>
#include <string_view>

class GURL;

namespace content {
class NavigationThrottleRegistry;
}

namespace network {
class URLLoaderFactoryBuilder;
}

namespace url {
class Origin;
}

namespace engine {

bool MayReach(const url::Origin& addon, const GURL& url);
void FenceFrames(content::NavigationThrottleRegistry& registry);
std::string BoundsOf(const std::string& id);
void FenceIn(const url::Origin& addon,
             network::URLLoaderFactoryBuilder& builder);

}

#endif
