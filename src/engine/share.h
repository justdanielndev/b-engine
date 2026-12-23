#ifndef ENGINE_SHARE_H_
#define ENGINE_SHARE_H_

#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/mojom/webshare/webshare.mojom.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

void BindShare(content::RenderFrameHost* frame,
               mojo::PendingReceiver<blink::mojom::ShareService> receiver);

}

#endif
