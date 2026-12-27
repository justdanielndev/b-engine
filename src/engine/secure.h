#ifndef ENGINE_SECURE_H_
#define ENGINE_SECURE_H_

#include <cstdint>
#include <memory>

#include "engine/engine.h"

class GURL;

namespace content {
class NavigationThrottleRegistry;
class URLLoaderRequestInterceptor;
class WebContents;
}

namespace engine {

void WatchNavigation(content::NavigationThrottleRegistry& registry);
void StopClock(EngineTab tab);
void KeepPlain(EngineTab tab, const GURL& url);
std::unique_ptr<content::URLLoaderRequestInterceptor> Upgrade(
    int64_t navigation);
bool Upgrading(content::WebContents* contents);

}

#endif
