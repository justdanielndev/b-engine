#ifndef ENGINE_TIDY_H_
#define ENGINE_TIDY_H_

class GURL;

namespace content {
class NavigationThrottleRegistry;
}

namespace engine {

GURL Tidied(const GURL& url, bool labels);
void KeepTidy(content::NavigationThrottleRegistry& registry);

}

#endif
