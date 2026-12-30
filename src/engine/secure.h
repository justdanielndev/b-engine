#ifndef ENGINE_SECURE_H_
#define ENGINE_SECURE_H_

#include <cstdint>
#include <memory>
#include <string_view>

#include "engine/engine.h"

class GURL;

namespace content {
class NavigationThrottleRegistry;
class URLLoaderRequestInterceptor;
class WebContents;
}

namespace engine {

void WatchNavigation(content::NavigationThrottleRegistry& registry);
void StopClock(int64_t navigation);
void StopClock(EngineTab tab, std::string_view host);
void ForgetTyped(EngineTab tab);
void KeepPlain(EngineTab tab, const GURL& url);
std::unique_ptr<content::URLLoaderRequestInterceptor> Upgrade(
    int64_t navigation);
bool Upgrading(content::WebContents* contents);
bool IsPlainOnly(const GURL& url);

}

#endif
