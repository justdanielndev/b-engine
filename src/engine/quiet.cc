#include "engine/quiet.h"

#include <optional>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/isolated_world_ids.h"
#include "engine/edits.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"

namespace engine {
namespace {

constexpr base::TimeDelta kOften = base::Milliseconds(700);
constexpr base::TimeDelta kAfter = base::Milliseconds(300);
constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 9;

constexpr char16_t kOpen[] =
    uR"((() => {
  const shown = e => e.checkVisibility({opacityProperty: true,
                                        visibilityProperty: true});
  const inside = document.activeElement?.closest(
      'dialog, [popover], [role=dialog], [role=menu], [role=listbox]');
  if (inside && shown(inside)) return true;
  for (const e of document.querySelectorAll(
           'dialog[open], [popover]:popover-open, [role=dialog], ' +
           '[role=alertdialog], [role=menu], [role=listbox], ' +
           '[role=tooltip], [aria-modal=true], ' +
           '[aria-haspopup][aria-expanded=true]')) {
    if (shown(e)) return true;
  }
  return false;
})())";

}

Quiet::Quiet(content::WebContents* page)
    : content::WebContentsObserver(page),
      content::WebContentsUserData<Quiet>(*page) {
  content::g_keeps_focus = &Quiet::Keeps;
  host_ = content::DevToolsAgentHost::GetOrCreateFor(page);
  host_->AttachClient(this);
  Listen();
  again_.Start(FROM_HERE, kOften, this, &Quiet::Listen);
}

Quiet::~Quiet() {
  for (auto& [id, hear] : ears_) {
    if (auto* frame = content::RenderFrameHost::FromID(id)) {
      frame->GetRenderWidgetHost()->RemoveMouseEventCallback(hear);
    }
  }
  if (host_) {
    std::exchange(host_, nullptr)->DetachClient(this);
  }
}

void Quiet::Begin(content::WebContents* page) {
  Quiet::CreateForWebContents(page);
  Quiet* quiet = Quiet::FromWebContents(page);
  quiet->on_ = true;
  quiet->Keep();
}

void Quiet::End(content::WebContents* page) {
  if (Quiet* quiet = Quiet::FromWebContents(page)) {
    quiet->on_ = false;
    quiet->Still(false);
    quiet->GoOn();
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Quiet::Rest, quiet->weak_.GetWeakPtr()),
        kAfter);
  }
}

void Quiet::Rest() {
  if (on_) {
    return;
  }
  content::WebContents* page = web_contents();
  content::RenderWidgetHostView* view = page->GetRenderWidgetHostView();
  if (view && !view->HasFocus()) {
    view->GetRenderWidgetHost()->Blur();
  }
  page->RemoveUserData(UserDataKey());
}

bool Quiet::Keeps(content::RenderWidgetHost* widget) {
  content::RenderViewHost* view = content::RenderViewHost::From(widget);
  content::WebContents* page =
      view ? content::WebContents::FromRenderViewHost(view) : nullptr;
  return page && Quiet::FromWebContents(page) &&
         page->GetVisibility() != content::Visibility::HIDDEN;
}

void Quiet::Listen() {
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [this](content::RenderFrameHost* frame) {
        content::RenderWidgetHost* widget = frame->GetRenderWidgetHost();
        const content::GlobalRenderFrameHostId id = frame->GetGlobalId();
        content::RenderFrameHost* parent = frame->GetParentOrOuterDocument();
        if (!widget || ears_.contains(id) ||
            (parent && parent->GetRenderWidgetHost() == widget)) {
          return;
        }
        auto hear = base::BindRepeating(
            [](base::WeakPtr<Quiet> quiet, const blink::WebMouseEvent& event) {
              return quiet && quiet->Hear(event);
            },
            weak_.GetWeakPtr());
        widget->AddMouseEventCallback(hear);
        ears_.emplace(id, std::move(hear));
      });
}

bool Quiet::Hear(const blink::WebMouseEvent& event) {
  using Type = blink::WebInputEvent::Type;
  if (event.GetType() == Type::kMouseLeave) {
    return true;
  }
  if (event.GetType() == Type::kMouseDown && !still_) {
    GoOn();
  }
  return false;
}

void Quiet::Tell(const std::string& method, base::DictValue params) {
  if (!host_) {
    return;
  }
  const std::optional<std::string> text =
      base::WriteJson(base::DictValue()
                          .Set("id", ++last_)
                          .Set("method", method)
                          .Set("params", std::move(params)));
  if (text) {
    host_->DispatchProtocolMessage(this, base::as_byte_span(*text));
  }
}

void Quiet::Keep() {
  content::RenderWidgetHostView* view =
      web_contents()->GetRenderWidgetHostView();
  const gfx::Size size = view ? view->GetVisibleViewportSize() : gfx::Size();
  content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
  if (size.IsEmpty() || kept_ || !frame->IsRenderFrameLive()) {
    return;
  }
  kept_ = true;
  Tell("Emulation.setDeviceMetricsOverride",
       base::DictValue()
           .Set("width", size.width())
           .Set("height", size.height())
           .Set("deviceScaleFactor", 0)
           .Set("mobile", false)
           .Set("dontSetVisibleSize", true));
  frame->ExecuteJavaScriptInIsolatedWorld(
      kOpen, base::BindOnce(&Quiet::Asked, weak_.GetWeakPtr()), kWorld);
}

void Quiet::Asked(base::Value open) {
  if (!open.GetIfBool().value_or(false) && !still_) {
    GoOn();
  }
}

void Quiet::GoOn() {
  if (std::exchange(kept_, false)) {
    Tell("Emulation.clearDeviceMetricsOverride", base::DictValue());
  }
}

void Quiet::Still(bool on) {
  if (std::exchange(still_, on) == on) {
    return;
  }
  if (on) {
    Keep();
  }
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [on](content::RenderFrameHost* frame) { StillFrame(frame, on); });
}

void Quiet::OnVisibilityChanged(content::Visibility visibility) {
  content::RenderWidgetHostView* view =
      web_contents()->GetRenderWidgetHostView();
  if (visibility == content::Visibility::HIDDEN && view && !view->HasFocus()) {
    view->GetRenderWidgetHost()->Blur();
  }
}

void Quiet::DidStartNavigation(content::NavigationHandle* handle) {
  if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument()) {
    Still(false);
    GoOn();
  }
}

void Quiet::RenderFrameHostChanged(content::RenderFrameHost* before,
                                   content::RenderFrameHost* now) {
  Listen();
}

void Quiet::DispatchProtocolMessage(content::DevToolsAgentHost* host,
                                    base::span<const uint8_t> message) {}

void Quiet::AgentHostClosed(content::DevToolsAgentHost* host) {
  host_ = nullptr;
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Quiet);

}
