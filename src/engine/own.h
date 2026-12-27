#ifndef ENGINE_OWN_H_
#define ENGINE_OWN_H_

#include <stdint.h>

class GURL;

namespace content {
class NavigationHandle;
}

namespace engine {

extern const char kNewest[];
extern const char kNext[];
extern const char kNotYet[];

bool IsOwn(const GURL& url);
void KeepGiven(content::NavigationHandle* handle);
bool MovesItself(int64_t navigation);
void SetUpOwn();

}

#endif
