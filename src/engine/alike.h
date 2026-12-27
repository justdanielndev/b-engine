#ifndef ENGINE_ALIKE_H_
#define ENGINE_ALIKE_H_

#include <set>
#include <string>

namespace content {
class NavigationThrottleRegistry;
}

namespace engine {

void WatchAlike(content::NavigationThrottleRegistry& registry);
void Acquaint(const std::set<std::string>& sites);

}

#endif
