#ifndef ENGINE_WAYS_H_
#define ENGINE_WAYS_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "engine/engine.h"
#include "engine/ways.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
}

namespace engine {

struct Way {
  std::string id;
  std::string name;
  std::string state;
};

void BindWays(content::RenderFrameHost* frame,
              mojo::PendingReceiver<mojom::Ways> receiver);
std::vector<Way> WaysOf(content::RenderFrameHost* frame, bool make);
bool PickWay(content::RenderFrameHost* frame,
             const std::string& id,
             EngineRequest question);
void WatchWays(content::RenderFrameHost* frame, base::RepeatingClosure moved);
bool HoldWay(content::BrowserContext* context,
             const std::string& id,
             base::OnceCallback<void(bool)> go);
void TellUsed(EngineRequest question,
              const std::string& way,
              const std::string& passkey);

}

#endif
