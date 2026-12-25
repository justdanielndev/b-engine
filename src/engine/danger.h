#ifndef ENGINE_DANGER_H_
#define ENGINE_DANGER_H_

#include <string>
#include <vector>

class GURL;

namespace content {
class NavigationThrottleRegistry;
}

namespace engine {

std::vector<std::string> Forms(const GURL& url);
bool KnowsDanger();
void WatchDanger(content::NavigationThrottleRegistry& registry);

}

#endif
