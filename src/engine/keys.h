#ifndef ENGINE_KEYS_H_
#define ENGINE_KEYS_H_

#include "engine/hidden.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

void GiveKeys(content::RenderFrameHost* frame,
              mojo::PendingReceiver<mojom::Keys> receiver);
bool LacksKeys(content::RenderFrameHost* page);
void BindRefusals(content::RenderFrameHost* frame,
                  mojo::PendingReceiver<mojom::Refusals> receiver);

}

#endif
