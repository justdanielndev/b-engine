#ifndef ENGINE_BADGE_H_
#define ENGINE_BADGE_H_

#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/mojom/badging/badging.mojom.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

void BindBadge(content::RenderFrameHost* frame,
               mojo::PendingReceiver<blink::mojom::BadgeService> receiver);
void IgnoreBadge(mojo::PendingReceiver<blink::mojom::BadgeService> receiver);

}

#endif
