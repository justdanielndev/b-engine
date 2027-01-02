#include <map>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/pane.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/common/api/extension_types.h"
#include "extensions/common/extension.h"
#include "net/base/net_errors.h"
#include "ui/base/page_transition_types.h"

namespace engine {
namespace {

using content::RenderFrameHost;
using content::WebContents;
using extensions::Extension;
using Action = Call::Action;
using Frames = extensions::ExtensionApiFrameIdMap;

bool IsPlain(const GURL& url) {
  return url.is_valid() && !url.is_empty();
}

base::DictValue DescribeFrame(RenderFrameHost* frame) {
  auto value = base::DictValue()
                   .Set("frameId", Frames::GetFrameId(frame))
                   .Set("parentFrameId", Frames::GetParentFrameId(frame))
                   .Set("processId", frame->GetProcess()->GetDeprecatedID())
                   .Set("documentId", Frames::GetDocumentId(frame).ToString())
                   .Set("frameType", ToString(Frames::GetFrameType(frame)))
                   .Set("documentLifecycle",
                        ToString(Frames::GetDocumentLifecycle(frame)));
  if (RenderFrameHost* parent = frame->GetParentOrOuterDocument()) {
    value.Set("parentDocumentId", Frames::GetDocumentId(parent).ToString());
  }
  return value;
}

std::string Kind(content::NavigationHandle* handle) {
  const ui::PageTransition transition = handle->GetPageTransition();
  return ui::PageTransitionCoreTypeIs(transition,
                                      ui::PAGE_TRANSITION_AUTO_TOPLEVEL)
             ? "start_page"
             : ui::PageTransitionGetCoreTransitionString(transition);
}

base::ListValue Extras(content::NavigationHandle* handle) {
  const ui::PageTransition transition = handle->GetPageTransition();
  base::ListValue list;
  if (transition & ui::PAGE_TRANSITION_CLIENT_REDIRECT) {
    list.Append("client_redirect");
  }
  if (handle->WasServerRedirect()) {
    list.Append("server_redirect");
  }
  if (transition & ui::PAGE_TRANSITION_FORWARD_BACK) {
    list.Append("forward_back");
  }
  if (transition & ui::PAGE_TRANSITION_FROM_ADDRESS_BAR) {
    list.Append("from_address_bar");
  }
  return list;
}

class Origin : public content::WebContentsUserData<Origin> {
 public:
  void Keep(base::DictValue details, const GURL& url) {
    details_ = std::move(details);
    url_ = url;
  }

  void SaySoon() {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Origin::Say, weak_.GetWeakPtr()));
  }

 private:
  friend class content::WebContentsUserData<Origin>;
  explicit Origin(WebContents* contents)
      : content::WebContentsUserData<Origin>(*contents) {}

  void Say() {
    base::ListValue args;
    args.Append(std::exchange(details_, {})
                    .Set("tabId", NumberOf(&GetWebContents()))
                    .Set("timeStamp",
                         base::Time::Now().InMillisecondsFSinceUnixEpoch()));
    TellAddons(
        GetWebContents().GetBrowserContext(),
        extensions::events::WEB_NAVIGATION_ON_CREATED_NAVIGATION_TARGET,
        "webNavigation.onCreatedNavigationTarget",
        [&](const Extension&) { return args.Clone(); }, url_);
  }

  base::DictValue details_;
  GURL url_;
  base::WeakPtrFactory<Origin> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Origin);

class Paths : public content::WebContentsObserver,
              public content::WebContentsUserData<Paths> {
 private:
  friend class content::WebContentsUserData<Paths>;
  explicit Paths(WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Paths>(*contents) {}

  void Say(extensions::events::HistogramValue value,
           const std::string& name,
           const GURL& url,
           base::DictValue details) {
    details.Set("tabId", NumberOf(web_contents()));
    details.Set("url", url.spec());
    details.Set("timeStamp", base::Time::Now().InMillisecondsFSinceUnixEpoch());
    base::ListValue args;
    args.Append(std::move(details));
    TellAddons(
        web_contents()->GetBrowserContext(), value, name,
        [&](const Extension&) { return args.Clone(); }, url);
  }

  void Failed(RenderFrameHost* frame, const GURL& url, int error) {
    Say(extensions::events::WEB_NAVIGATION_ON_ERROR_OCCURRED,
        "webNavigation.onErrorOccurred", url,
        DescribeFrame(frame).Set("error", net::ErrorToString(error)));
  }

  bool IsSilent(content::NavigationHandle* handle) {
    RenderFrameHost* parent = handle->GetParentFrameOrOuterDocument();
    return !IsPlain(handle->GetURL()) || (parent && IsCovering(parent));
  }

  void DidStartNavigation(content::NavigationHandle* handle) override {
    if (handle->IsSameDocument() || IsSilent(handle)) {
      return;
    }
    auto details = base::DictValue()
                       .Set("frameId", Frames::GetFrameId(handle))
                       .Set("parentFrameId", Frames::GetParentFrameId(handle))
                       .Set("processId", -1)
                       .Set("frameType", ToString(Frames::GetFrameType(handle)))
                       .Set("documentLifecycle",
                            ToString(Frames::GetDocumentLifecycle(handle)));
    if (RenderFrameHost* parent = handle->GetParentFrameOrOuterDocument()) {
      details.Set("parentDocumentId", Frames::GetDocumentId(parent).ToString());
    }
    Say(extensions::events::WEB_NAVIGATION_ON_BEFORE_NAVIGATE,
        "webNavigation.onBeforeNavigate", handle->GetURL(), std::move(details));
  }

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (IsSilent(handle)) {
      return;
    }
    if (!handle->HasCommitted()) {
      if (RenderFrameHost* frame =
              RenderFrameHost::FromID(handle->GetPreviousRenderFrameHostId());
          frame && !IsCovering(frame)) {
        Failed(frame, handle->GetURL(), handle->GetNetErrorCode());
      }
      return;
    }
    RenderFrameHost* frame = handle->GetRenderFrameHost();
    if (IsCovering(frame)) {
      return;
    }
    if (handle->IsErrorPage()) {
      Failed(frame, handle->GetURL(), handle->GetNetErrorCode());
      return;
    }
    auto details = DescribeFrame(frame)
                       .Set("transitionType", Kind(handle))
                       .Set("transitionQualifiers", Extras(handle));
    if (!handle->IsSameDocument()) {
      Say(extensions::events::WEB_NAVIGATION_ON_COMMITTED,
          "webNavigation.onCommitted", handle->GetURL(), std::move(details));
    } else if (handle->GetPreviousRenderFrameHostId() == frame->GetGlobalId() &&
               before_[frame->GetGlobalId()].EqualsIgnoringRef(
                   handle->GetURL()) &&
               handle->GetURL().has_ref()) {
      Say(extensions::events::WEB_NAVIGATION_ON_REFERENCE_FRAGMENT_UPDATED,
          "webNavigation.onReferenceFragmentUpdated", handle->GetURL(),
          std::move(details));
    } else {
      Say(extensions::events::WEB_NAVIGATION_ON_HISTORY_STATE_UPDATED,
          "webNavigation.onHistoryStateUpdated", handle->GetURL(),
          std::move(details));
    }
    before_[frame->GetGlobalId()] = handle->GetURL();
  }

  void RenderFrameDeleted(RenderFrameHost* frame) override {
    before_.erase(frame->GetGlobalId());
  }

  void DOMContentLoaded(RenderFrameHost* frame) override {
    const GURL url = frame->GetLastCommittedURL();
    if (IsPlain(url) && !IsCovering(frame) && !frame->IsErrorDocument()) {
      Say(extensions::events::WEB_NAVIGATION_ON_DOM_CONTENT_LOADED,
          "webNavigation.onDOMContentLoaded", url, DescribeFrame(frame));
    }
  }

  void DidFinishLoad(RenderFrameHost* frame, const GURL& url) override {
    if (IsPlain(url) && !IsCovering(frame) && !frame->IsErrorDocument()) {
      Say(extensions::events::WEB_NAVIGATION_ON_COMPLETED,
          "webNavigation.onCompleted", url, DescribeFrame(frame));
    }
  }

  void DidFailLoad(RenderFrameHost* frame,
                   const GURL& url,
                   int error) override {
    if (IsPlain(url) && !IsCovering(frame)) {
      Failed(frame, url, error);
    }
  }

  void DidOpenRequestedURL(WebContents* opened,
                           RenderFrameHost* source,
                           const GURL& url,
                           const content::Referrer& referrer,
                           WindowOpenDisposition disposition,
                           ui::PageTransition transition,
                           bool started_from_context_menu,
                           bool renderer_initiated) override {
    if (!source || IsCovering(source)) {
      return;
    }
    Origin::CreateForWebContents(opened);
    Origin* origin = Origin::FromWebContents(opened);
    origin->Keep(
        base::DictValue()
            .Set("sourceTabId", NumberOf(web_contents()))
            .Set("sourceProcessId", source->GetProcess()->GetDeprecatedID())
            .Set("sourceFrameId", Frames::GetFrameId(source))
            .Set("url", url.possibly_invalid_spec()),
        url);
    if (IsListed(opened)) {
      origin->SaySoon();
    }
  }

  std::map<content::GlobalRenderFrameHostId, GURL> before_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Paths);

base::DictValue Known(RenderFrameHost* frame) {
  return DescribeFrame(frame)
      .Set("url", frame->GetLastCommittedURL().spec())
      .Set("errorOccurred", frame->IsErrorDocument());
}

Action GetFrame(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  if (!wish) {
    return call.Bad();
  }
  RenderFrameHost* frame = nullptr;
  if (const std::string* document = wish->FindString("documentId")) {
    const Frames::DocumentId id = Frames::DocumentIdFromString(*document);
    frame = id ? Frames::Get()->GetRenderFrameHostByDocumentId(id) : nullptr;
  } else if (WebContents* contents = ForAddon(
                 TabNumbered(call.browser_context(),
                             wish->FindInt("tabId").value_or(-1)),
                 call.extension_id())) {
    frame = Frames::GetRenderFrameHostById(
        contents, wish->FindInt("frameId").value_or(0));
  }
  if (!frame || frame->GetBrowserContext() != call.browser_context() ||
      IsCovering(frame) || !IsPlain(frame->GetLastCommittedURL())) {
    return call.Give(base::Value());
  }
  base::DictValue value = Known(frame);
  value.Remove("frameId");
  value.Remove("processId");
  return call.Give(base::Value(std::move(value)));
}

Action GetAllFrames(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  WebContents* contents =
      wish ? ForAddon(TabNumbered(call.browser_context(),
                                  wish->FindInt("tabId").value_or(-1)),
                      call.extension_id())
           : nullptr;
  if (!contents || IsCovering(contents->GetPrimaryMainFrame())) {
    return call.Give(base::Value());
  }
  base::ListValue list;
  contents->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&](RenderFrameHost* frame) {
        if (IsPlain(frame->GetLastCommittedURL())) {
          list.Append(Known(frame));
        }
      });
  return call.Give(base::Value(std::move(list)));
}

}

void WatchPaths(WebContents* contents) {
  Paths::CreateForWebContents(contents);
  if (Origin* origin = Origin::FromWebContents(contents)) {
    origin->SaySoon();
  }
}

void UnwatchPaths(WebContents* contents) {
  contents->RemoveUserData(Paths::UserDataKey());
}

void AddWebCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&GetFrame>(registry, "webNavigation.getFrame",
                     WEBNAVIGATION_GETFRAME);
  AddCall<&GetAllFrames>(registry, "webNavigation.getAllFrames",
                         WEBNAVIGATION_GETALLFRAMES);
}

}
