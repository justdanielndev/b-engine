#ifndef ENGINE_HELD_H_
#define ENGINE_HELD_H_

namespace content {
class FeatureObserverClient;
class WebContents;
}

namespace engine {

content::FeatureObserverClient* Holders();
bool Holds(content::WebContents* contents);

}

#endif
