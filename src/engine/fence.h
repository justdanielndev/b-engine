#ifndef ENGINE_FENCE_H_
#define ENGINE_FENCE_H_

#include <string>
#include <string_view>

class GURL;

namespace network {
class URLLoaderFactoryBuilder;
}

namespace url {
class Origin;
}

namespace engine {

bool MayReach(const url::Origin& addon, const GURL& url);
std::string BoundsOf(const std::string& id);
void FenceIn(const url::Origin& addon,
             network::URLLoaderFactoryBuilder& builder);

}

#endif
