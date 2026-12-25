#include <string>

#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/pane.h"
#include "engine/tab.h"
#include "extensions/browser/api/execute_code_function.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/url_constants.h"

namespace engine {
namespace {

using Action = Call::Action;

constexpr char kGone[] = "No tab to run this in.";

class Inject : public extensions::ExecuteCodeFunction {
 public:
  Inject(bool adds_style, bool removes_style)
      : adds_style_(adds_style), removes_style_(removes_style) {}

 private:
  ~Inject() override = default;

  InitResult Init() override {
    if (init_result_) {
      return *init_result_;
    }
    if (args().size() < 2 || !args()[1].is_dict()) {
      return set_init_result(VALIDATION_FAILURE);
    }
    details_ = extensions::api::extension_types::InjectDetails::FromValue(
        args()[1].GetDict());
    if (!details_) {
      return set_init_result(VALIDATION_FAILURE);
    }
    tab_ = args()[0].is_int()
               ? args()[0].GetInt()
               : NumberOf(FrontTab(WindowForSender(GetSenderWebContents())));
    if (!Target()) {
      return set_init_result_error(kGone);
    }
    set_host_id(extensions::mojom::HostID(
        extensions::mojom::HostID::HostType::kExtensions, extension_id()));
    return set_init_result(SUCCESS);
  }

  bool ShouldInsertCSS() const override { return adds_style_; }
  bool ShouldRemoveCSS() const override { return removes_style_; }

  bool CanExecuteScriptOnPage(std::string* error) override {
    content::WebContents* contents = Target();
    content::RenderFrameHost* frame =
        contents ? extensions::ExtensionApiFrameIdMap::GetRenderFrameHostById(
                       contents,
                       details_->frame_id.value_or(
                           extensions::ExtensionApiFrameIdMap::kTopFrameId))
                 : nullptr;
    if (!frame) {
      *error = kGone;
      return false;
    }
    GURL url = frame->GetLastCommittedURL();
    if (url.SchemeIs(url::kAboutScheme) &&
        details_->match_about_blank.value_or(false)) {
      url = GURL(frame->GetLastCommittedOrigin().Serialize());
    }
    return !url.is_valid() ||
           extension()->permissions_data()->CanAccessPage(url, tab_, error);
  }

  extensions::ScriptExecutor* GetScriptExecutor(std::string* error) override {
    content::WebContents* contents = Target();
    if (!contents) {
      *error = kGone;
      return nullptr;
    }
    return extensions::ExtensionsBrowserClient::Get()->GetScriptExecutorForTab(
        *contents);
  }

  bool IsWebView() const override { return false; }
  int GetRootFrameId() const override {
    return extensions::ExtensionApiFrameIdMap::kTopFrameId;
  }
  const GURL& GetWebViewSrc() const override { return GURL::EmptyGURL(); }

  content::WebContents* Target() const {
    content::WebContents* found = TabNumbered(browser_context(), tab_);
    return found && !IsCovered(found->GetPrimaryMainFrame())
               ? ForAddon(found, extension_id())
               : nullptr;
  }

  const bool adds_style_;
  const bool removes_style_;
  int tab_ = -1;
};

template <bool kAdds, bool kRemoves>
scoped_refptr<ExtensionFunction> MakeInject() {
  return base::MakeRefCounted<Inject>(kAdds, kRemoves);
}

Action GetSelected(Call& call) {
  content::WebContents* contents =
      FrontTab(call.Number(0).value_or(WindowFor(call)));
  return contents
             ? call.Give(base::Value(DescribeTab(contents, call.extension())))
             : call.Fail("No selected tab");
}

Action GetAllInWindow(Call& call) {
  const int window = call.Number(0).value_or(WindowFor(call));
  base::ListValue list;
  for (EngineTab tab : TabsIn(window)) {
    if (Tab* found = Tab::Find(tab)) {
      list.Append(DescribeTab(found->web_contents(), call.extension()));
    }
  }
  return call.Give(base::Value(std::move(list)));
}

}

void AddOldCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  registry->Register(
      {&MakeInject<false, false>, "tabs.executeScript", TABS_EXECUTESCRIPT});
  registry->Register(
      {&MakeInject<true, false>, "tabs.insertCSS", TABS_INSERTCSS});
  registry->Register(
      {&MakeInject<false, true>, "tabs.removeCSS", TABS_REMOVECSS});
  AddCall<&GetSelected>(registry, "tabs.getSelected", TABS_GETSELECTED);
  AddCall<&GetAllInWindow>(registry, "tabs.getAllInWindow",
                           TABS_GETALLINWINDOW);
}

}
