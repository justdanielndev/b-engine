#ifndef ENGINE_SECURE_H_
#define ENGINE_SECURE_H_

#include <cstdint>
#include <memory>

namespace content {
class NavigationThrottleRegistry;
class URLLoaderRequestInterceptor;
class WebContents;
}

namespace engine {

void WatchNavigation(content::NavigationThrottleRegistry& registry);
std::unique_ptr<content::URLLoaderRequestInterceptor> Upgrade(
    int64_t navigation);
bool Upgrading(content::WebContents* contents);

}

#endif
