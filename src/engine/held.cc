#include "engine/held.h"

#include <map>

#include "base/no_destructor.h"
#include "content/public/browser/feature_observer_client.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/tab.h"

namespace engine {
namespace {

std::map<content::GlobalRenderFrameHostId, int>& Counts() {
  static base::NoDestructor<std::map<content::GlobalRenderFrameHostId, int>>
      all;
  return *all;
}

class Watch : public content::FeatureObserverClient {
 public:
  void OnStartUsing(content::GlobalRenderFrameHostId id,
                    blink::mojom::ObservedFeatureType) override {
    ++Counts()[id];
    content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
    if (Tab* tab = frame ? Tab::Find(Tab::IdOf(
                               content::WebContents::FromRenderFrameHost(
                                   frame)))
                         : nullptr) {
      tab->Thaw();
    }
  }

  void OnStopUsing(content::GlobalRenderFrameHostId id,
                   blink::mojom::ObservedFeatureType) override {
    auto it = Counts().find(id);
    if (it != Counts().end() && --it->second <= 0) {
      Counts().erase(it);
    }
  }
};

}

content::FeatureObserverClient* Holders() {
  static base::NoDestructor<Watch> watch;
  return watch.get();
}

bool Holds(content::WebContents* contents) {
  bool found = false;
  contents->ForEachRenderFrameHost([&](content::RenderFrameHost* frame) {
    found |= Counts().contains(frame->GetGlobalId());
  });
  return found;
}

}
