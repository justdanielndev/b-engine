#include "engine/ways_page.h"

#include <string>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/functional/callback_helpers.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "engine/ways.mojom.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_ways.h"

namespace engine {
namespace {

class Link : public content::RenderFrameObserver,
             public content::RenderFrameObserverTracker<Link> {
 public:
  explicit Link(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<Link>(frame) {}

  mojom::Ways* host() {
    if (!host_) {
      render_frame()->GetBrowserInterfaceBroker().GetInterface(
          host_.BindNewPipeAndPassReceiver());
      host_.reset_on_disconnect();
    }
    return host_.get();
  }

 private:
  void DidCreateNewDocument() override { host_.reset(); }
  void OnDestruct() override { delete this; }

  mojo::Remote<mojom::Ways> host_;
};

mojom::Ways* HostOf(blink::WebLocalFrame* web) {
  content::RenderFrame* frame = content::RenderFrame::FromWebFrame(web);
  if (!frame) {
    return nullptr;
  }
  Link* link = Link::Get(frame);
  return (link ? link : new Link(frame))->host();
}

void Here(blink::WebLocalFrame* web,
          const std::vector<std::string>& make,
          const std::vector<std::string>& use) {
  if (mojom::Ways* host = HostOf(web)) {
    host->Here(make, use);
  }
}

void Picked(blink::WebLocalFrame* web,
            base::OnceCallback<void(const std::string&)> done) {
  mojom::Ways* host = HostOf(web);
  if (!host) {
    std::move(done).Run(std::string());
    return;
  }
  host->Picked(mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(done),
                                                           std::string()));
}

void Over(blink::WebLocalFrame* web,
          bool silent,
          const std::string& passkey,
          base::OnceClosure done) {
  mojom::Ways* host = HostOf(web);
  if (!host) {
    std::move(done).Run();
    return;
  }
  host->Over(silent, passkey,
             mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(done)));
}

void Look(blink::WebLocalFrame* web) {
  if (mojom::Ways* host = HostOf(web)) {
    host->Look();
  }
}

void Told(blink::WebLocalFrame* web, const std::string& id, bool has) {
  if (mojom::Ways* host = HostOf(web)) {
    host->Told(id, has);
  }
}

void Drop(blink::WebLocalFrame* web) {
  if (mojom::Ways* host = HostOf(web)) {
    host->Drop();
  }
}

constexpr blink::WaysLink kLink = {&Here, &Picked, &Over, &Look, &Told, &Drop};

}

void StartWays() {
  if (base::CommandLine::ForCurrentProcess()->HasSwitch("ways")) {
    blink::g_ways = &kLink;
  }
}

}
