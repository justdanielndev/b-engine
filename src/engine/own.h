#ifndef ENGINE_OWN_H_
#define ENGINE_OWN_H_

class GURL;

namespace engine {

extern const char kNext[];

bool IsOwn(const GURL& url);
void SetUpOwn();

}

#endif
