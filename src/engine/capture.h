#ifndef ENGINE_CAPTURE_H_
#define ENGINE_CAPTURE_H_

#include <memory>
#include <string>

#include "content/public/browser/media_stream_request.h"
#include "engine/engine.h"

namespace content {
class WebContents;
}

namespace engine {

uint32_t Capturing(EngineTab tab);
void StopCapture(EngineTab tab, bool shown = false);
void Capture(EngineTab tab,
             content::WebContents* contents,
             const content::MediaStreamRequest& request,
             content::MediaResponseCallback callback);

}

#endif
