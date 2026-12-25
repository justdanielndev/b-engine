#ifndef ENGINE_AWAY_H_
#define ENGINE_AWAY_H_

namespace content {
class NavigationThrottleRegistry;
}

namespace engine {

void WatchAway(content::NavigationThrottleRegistry& registry);

}

#endif
