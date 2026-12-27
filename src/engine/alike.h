#ifndef ENGINE_ALIKE_H_
#define ENGINE_ALIKE_H_

#include <string>
#include <vector>

namespace content {
class NavigationThrottleRegistry;
}

namespace engine {

void WatchAlike(content::NavigationThrottleRegistry& registry);
void Acquaint(const std::vector<std::string>& hosts);

}

#endif
