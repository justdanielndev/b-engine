#ifndef ENGINE_SNAP_H_
#define ENGINE_SNAP_H_

#include "engine/engine.h"

namespace content {
class WebContents;
}

namespace engine {

void WatchArrivals(content::WebContents* contents);
void About(content::WebContents* contents,
           void* context,
           EngineTextDone done);
void Snap(content::WebContents* contents,
          EngineTab tab,
          int width,
          double least,
          void* context,
          EngineSnapDone done);

}

#endif
