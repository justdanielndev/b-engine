#include "engine/pick_page.h"

#include <utility>

#include "base/command_line.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "content/public/renderer/render_frame.h"
#include "engine/pick.h"
#include "engine/pick.mojom.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace engine {
namespace {

mojo::Remote<mojom::Picks> HostOf(blink::WebLocalFrame* web) {
  mojo::Remote<mojom::Picks> host;
  if (content::RenderFrame* frame = content::RenderFrame::FromWebFrame(web)) {
    frame->GetBrowserInterfaceBroker().GetInterface(
        host.BindNewPipeAndPassReceiver());
  }
  return host;
}

class Link : public PickLink, public mojom::Picked {
 public:
  Link(blink::WebLocalFrame* web,
       mojo::Remote<mojom::Picks> host,
       PickKind kind,
       const gfx::Rect& box,
       const std::string& detail,
       PickSaid said)
      : host_(std::move(host)), said_(std::move(said)) {
    const auto runner =
        web->GetTaskRunner(blink::TaskType::kInternalUserInteraction);
    host_->Open(kind, box, detail, picking_.BindNewPipeAndPassReceiver(runner),
                heard_.BindNewPipeAndPassRemote(runner));
    heard_.set_disconnect_handler(
        base::BindOnce(&Link::Said, base::Unretained(this), false, true, ""));
  }

  void Change(const gfx::Rect& box, const std::string& detail) override {
    picking_->Change(box, detail);
  }

 private:
  void Said(bool good, bool over, const std::string& text) override {
    if (over) {
      heard_.reset();
    }
    PickSaid said = said_;
    said.Run(good, over, text);
  }

  mojo::Remote<mojom::Picks> host_;
  PickSaid said_;
  mojo::Remote<mojom::Picking> picking_;
  mojo::Receiver<mojom::Picked> heard_{this};
};

std::unique_ptr<PickLink> Open(blink::WebLocalFrame* web,
                               PickKind kind,
                               const gfx::Rect& box,
                               const std::string& detail,
                               PickSaid said) {
  mojo::Remote<mojom::Picks> host = HostOf(web);
  return host ? std::make_unique<Link>(web, std::move(host), kind, box, detail,
                                       std::move(said))
              : nullptr;
}

void Tip(blink::WebLocalFrame* web,
         const gfx::Rect& box,
         const std::string& text,
         bool from_right) {
  static base::NoDestructor<
      std::pair<blink::DocumentToken, mojo::Remote<mojom::Picks>>>
      last;
  const blink::DocumentToken page = web->GetDocument().Token();
  if (last->first != page || !last->second || !last->second.is_connected()) {
    if (text.empty()) {
      return;
    }
    last->first = page;
    last->second = HostOf(web);
  }
  if (last->second) {
    last->second->Tip(box, text, from_right);
  }
}

}

void StartPicks() {
  const base::CommandLine* line = base::CommandLine::ForCurrentProcess();
  if (line->HasSwitch("picks")) {
    g_pick = &Open;
  }
  if (line->HasSwitch("tips")) {
    g_tip = &Tip;
  }
}

}
