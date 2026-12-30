#ifndef ENGINE_PICK_HOST_H_
#define ENGINE_PICK_HOST_H_

#include <string>

#include "engine/pick.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class RenderFrameHost;
class WebContents;
}

namespace engine {

void BindPicks(content::RenderFrameHost* frame,
               mojo::PendingReceiver<mojom::Picks> receiver);
void LeavePicks(content::WebContents* contents);
std::string TipOf(content::WebContents* contents);

}

#endif
