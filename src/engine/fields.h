#ifndef ENGINE_FIELDS_H_
#define ENGINE_FIELDS_H_

#include "engine/fields.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

void BindFields(content::RenderFrameHost* frame,
                mojo::PendingReceiver<mojom::Fields> receiver);

}

#endif
