#include "engine/edits.h"

#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "content/public/browser/back_forward_cache.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/fields.mojom.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "extensions/common/constants.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"
#include "ui/gfx/geometry/point_f.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr size_t kLongestStyle = 1 << 20;
constexpr size_t kMostSites = 2000;
constexpr base::TimeDelta kOften = base::Milliseconds(500);

std::map<std::string, std::string, std::less<>>& Styles() {
  static base::NoDestructor<std::map<std::string, std::string, std::less<>>>
      all;
  return *all;
}

using Hosts = std::set<std::string, std::less<>>;

Hosts& Freed() {
  static base::NoDestructor<Hosts> all;
  return *all;
}

Hosts& Lettered() {
  static base::NoDestructor<Hosts> all;
  return *all;
}

struct Letters {
  bool hide = false;
  bool ever = false;
};

Letters& Lettering() {
  static Letters all;
  return all;
}

bool IsIn(const Hosts& all, const GURL& url) {
  if (all.empty() || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  if (all.contains("*")) {
    return true;
  }
  const std::string host = url.GetHost();
  for (std::string_view rest = host; !rest.empty();) {
    if (all.contains(rest)) {
      return true;
    }
    const size_t dot = rest.find('.');
    if (dot == std::string_view::npos) {
      return false;
    }
    rest.remove_prefix(dot + 1);
  }
  return false;
}

bool ReadHosts(EngineText sites, Hosts& to) {
  Hosts next;
  bool whole = true;
  for (std::string_view one :
       base::SplitStringPiece(View(sites), " \n", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const GURL url("https://" + std::string(one) + "/");
    if ((one == "*" || (url.is_valid() && url.GetHost() == one)) &&
        next.size() < kMostSites) {
      next.emplace(one);
    } else {
      whole = false;
    }
  }
  if (whole || !next.empty()) {
    to = std::move(next);
  }
  return whole;
}

bool& Used() {
  static bool used = false;
  return used;
}

std::string StyleFor(const GURL& url) {
  if ((!url.SchemeIsHTTPOrHTTPS() &&
       !url.SchemeIs(extensions::kExtensionScheme)) ||
      Styles().empty()) {
    return std::string();
  }
  std::string whole;
  const std::string host = url.GetHost();
  const auto everywhere = Styles().find("*");
  std::string_view rest = host;
  while (!rest.empty()) {
    if (const auto found = Styles().find(rest); found != Styles().end()) {
      whole = found->second + "\n" + whole;
    }
    const size_t dot = rest.find('.');
    if (dot == std::string_view::npos) {
      break;
    }
    rest.remove_prefix(dot + 1);
  }
  if (everywhere != Styles().end() && url.SchemeIsHTTPOrHTTPS()) {
    whole = everywhere->second + "\n" + whole;
  }
  return whole;
}

void Tell(content::RenderFrameHost* frame,
          const std::string& style,
          bool now) {
  if (!frame->IsRenderFrameLive()) {
    return;
  }
  mojo::AssociatedRemote<mojom::Edits> edits;
  frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
  edits->Wear(style, now);
}

}

void HoldFrames(content::RenderFrameHost* frame, bool on) {
  if (frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Edits> edits;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
    edits->Hold(on);
  }
}

void StillFrame(content::RenderFrameHost* frame, bool on) {
  if (frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Edits> edits;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
    edits->Still(on);
  }
}

void HideFonts(bool on) {
  Lettering().hide = on;
  Lettering().ever |= on;
}

bool HidesFonts() {
  return Lettering().hide;
}

void Dress(content::NavigationHandle* handle) {
  if (handle->IsSameDocument() || handle->IsServedFromBackForwardCache() ||
      handle->IsPrerenderedPageActivation()) {
    return;
  }
  content::RenderFrameHost* frame = handle->GetRenderFrameHost();
  const bool free = IsIn(Freed(), handle->GetURL());
  if ((free || Lettering().ever) && frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Edits> edits;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
    edits->Allow(free,
                 !HidesFonts() || IsIn(Lettered(), handle->GetURL()),
                 handle->GetURL().SchemeIsHTTPOrHTTPS());
  }
  if (KeepsShots() && handle->IsInMainFrame() && frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Edits> edits;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
    edits->Holds();
  }
  if (!Used() ||
      handle->GetWebContents()->GetBrowserContext()->IsOffTheRecord()) {
    return;
  }
  Tell(handle->GetRenderFrameHost(), StyleFor(handle->GetURL()), false);
}

Picking::Picking(Tab* tab) : tab_(tab) {
  Listen();
  again_.Start(FROM_HERE, kOften, this, &Picking::Listen);
}

Picking::~Picking() {
  for (auto& [id, hear] : ears_) {
    if (auto* frame = content::RenderFrameHost::FromID(id)) {
      frame->GetRenderWidgetHost()->RemoveMouseEventCallback(hear);
    }
  }
}

void Picking::Listen() {
  tab_->web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [this](content::RenderFrameHost* frame) {
        content::RenderWidgetHost* widget = frame->GetRenderWidgetHost();
        const content::GlobalRenderFrameHostId id = frame->GetGlobalId();
        content::RenderFrameHost* parent = frame->GetParentOrOuterDocument();
        if (!widget || ears_.contains(id) ||
            (parent && parent->GetRenderWidgetHost() == widget)) {
          return;
        }
        auto hear = base::BindRepeating(
            [](base::WeakPtr<Picking> picking,
               content::GlobalRenderFrameHostId id,
               const blink::WebMouseEvent& event) {
              return picking && picking->Hear(id, event);
            },
            weak_.GetWeakPtr(), id);
        widget->AddMouseEventCallback(hear);
        ears_.emplace(id, std::move(hear));
      });
}

bool Picking::Hear(content::GlobalRenderFrameHostId id,
                   const blink::WebMouseEvent& event) {
  using Type = blink::WebInputEvent::Type;
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
  if (!frame) {
    return true;
  }
  if (event.GetType() == Type::kMouseMove && !busy_ && !chosen_) {
    Look(frame, event.PositionInWidget(), false);
  } else if (event.GetType() == Type::kMouseDown &&
             event.button == blink::WebMouseEvent::Button::kLeft) {
    Look(frame, event.PositionInWidget(), true);
  }
  return true;
}

void Picking::Look(content::RenderFrameHost* frame,
                   const gfx::PointF& at,
                   bool chosen) {
  busy_ = true;
  chosen_ = chosen;
  mojo::AssociatedRemote<mojom::Edits> edits;
  frame->GetRemoteAssociatedInterfaces()->GetInterface(&edits);
  auto* asked = edits.get();
  asked->At(at,
            mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                base::BindOnce(
                    [](mojo::AssociatedRemote<mojom::Edits> edits,
                       base::WeakPtr<Picking> picking,
                       content::GlobalRenderFrameHostId id, bool chosen,
                       const std::string& what) {
                      if (picking) {
                        picking->Found(id, chosen, what);
                      }
                    },
                    std::move(edits), weak_.GetWeakPtr(),
                    frame->GetGlobalId(), chosen),
                std::string()));
}

void Picking::Found(content::GlobalRenderFrameHostId id,
                    bool chosen,
                    const std::string& what) {
  busy_ = false;
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
  std::optional<base::DictValue> found =
      base::JSONReader::ReadDict(what, base::JSON_PARSE_RFC);
  if (!frame || !found || !frame->GetView() || (chosen_ && !chosen)) {
    chosen_ = false;
    return;
  }
  chosen_ = false;
  const gfx::PointF corner = frame->GetView()->TransformPointToRootCoordSpaceF(
      gfx::PointF(found->FindDouble("x").value_or(0),
                  found->FindDouble("y").value_or(0)));
  const double right = corner.x() - found->FindDouble("x").value_or(0);
  const double down = corner.y() - found->FindDouble("y").value_or(0);
  found->Set("x", corner.x());
  found->Set("y", corner.y());
  if (base::ListValue* larger = found->FindList("larger")) {
    for (base::Value& one : *larger) {
      if (base::DictValue* each = one.GetIfDict()) {
        each->Set("x", each->FindDouble("x").value_or(0) + right);
        each->Set("y", each->FindDouble("y").value_or(0) + down);
      }
    }
  }
  found->Set("site", frame->GetLastCommittedOrigin()
                         .GetTupleOrPrecursorTupleIfOpaque()
                         .GetURL()
                         .spec());
  found->Set("chosen", chosen);
  std::string text = base::WriteJson(*found).value_or(std::string());
  if (text != found_) {
    found_ = std::move(text);
    tab_->Changed(EnginePicked);
  }
}

}

bool EngineStyle(EngineText site, EngineText style) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string name(engine::View(site));
  const GURL url("https://" + name + "/");
  const std::string text(engine::View(style));
  auto& all = engine::Styles();
  if ((name != "*" && (!url.is_valid() || url.GetHost() != name)) ||
      text.size() > engine::kLongestStyle || !base::IsStringUTF8(text) ||
      (all.size() >= engine::kMostSites && !all.contains(name) &&
       !text.empty())) {
    return false;
  }
  engine::Used() = true;
  if (text.empty()) {
    all.erase(name);
  } else {
    all.insert_or_assign(name, text);
  }
  engine::Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
    if (contents->GetBrowserContext()->IsOffTheRecord()) {
      return;
    }
    contents->GetController().GetBackForwardCache().Flush();
    contents->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [](content::RenderFrameHost* frame) {
          engine::Tell(frame,
                       engine::StyleFor(
                           frame->GetLastCommittedOrigin().GetURL()),
                       true);
        });
  }));
  return true;
}

bool EnginePick(EngineTab tab, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  return found && found->Pick(on);
}

bool EngineFree(EngineText sites) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::ReadHosts(sites, engine::Freed());
}

bool EngineFonts(EngineText sites) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::ReadHosts(sites, engine::Lettered());
}
