#ifndef ENGINE_ADDONS_INSIDE_H_
#define ENGINE_ADDONS_INSIDE_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/values.h"
#include "engine/engine.h"
#include "engine/ways.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_function_histogram_value.h"
#include "extensions/browser/extension_function_registry.h"
#include "extensions/common/extension_id.h"
#include "services/network/public/mojom/cors_origin_pattern.mojom-forward.h"
#include "url/gurl.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
class WebContents;
}

namespace extensions {
class Extension;
class ExtensionInstallPromptClient;
class ManagementAPIDelegate;
class ValueStoreCache;
}

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace value_store {
class ValueStoreFactory;
}

namespace net {
class HttpResponseHeaders;
}

class PrefService;

namespace engine {

class Call : public ExtensionFunction {
 public:
  using Action = ResponseAction;
  using Body = ResponseAction (*)(Call&);

  explicit Call(Body body) : body_(body) {}

  Action None() { return RespondNow(NoArguments()); }
  Action Give(base::Value value) {
    return RespondNow(WithArguments(std::move(value)));
  }
  Action Fail(std::string problem) {
    return RespondNow(Error(std::move(problem)));
  }
  Action Later() { return did_respond() ? AlreadyResponded() : RespondLater(); }
  Action Bad() { return ValidationFailure(this); }
  void Finish(base::Value value) {
    if (!did_respond()) {
      Respond(WithArguments(std::move(value)));
    }
  }
  void FinishEmpty() {
    if (!did_respond()) {
      Respond(NoArguments());
    }
  }
  void Lose(std::string problem) {
    if (!did_respond()) {
      Respond(Error(std::move(problem)));
    }
  }

  const base::DictValue* Dict(size_t at) const {
    return at < args().size() ? args()[at].GetIfDict() : nullptr;
  }
  std::optional<int> Number(size_t at) const {
    return at < args().size() ? args()[at].GetIfInt() : std::nullopt;
  }
  const base::Value* Any(size_t at) const {
    return at < args().size() && !args()[at].is_none() ? &args()[at] : nullptr;
  }

 private:
  ~Call() override = default;

  ResponseAction Run() override { return body_(*this); }

  const Body body_;
};

template <Call::Body kBody>
Call::Action Patient(Call& call) {
  const bool held = HoldWay(
      call.browser_context(), call.extension_id(),
      base::BindOnce(
          [](scoped_refptr<Call> call, bool go) {
            if (!go || !call->browser_context()) {
              call->Lose("The window can't be opened.");
            } else if (!call->did_respond()) {
              kBody(*call).Execute();
            }
          },
          base::WrapRefCounted(&call)));
  return held ? call.Later() : kBody(call);
}

template <Call::Body kBody>
scoped_refptr<ExtensionFunction> MakeCall() {
  return base::MakeRefCounted<Call>(kBody);
}

template <Call::Body kBody>
void AddCall(ExtensionFunctionRegistry* registry,
             const char* name,
             extensions::functions::HistogramValue value) {
  registry->Register({&MakeCall<kBody>, name, value});
}

using ArgsFor = base::FunctionRef<std::optional<base::ListValue>(
    const extensions::Extension& addon)>;

void TellAddons(content::BrowserContext* context,
                extensions::events::HistogramValue value,
                const std::string& name,
                ArgsFor args,
                const GURL& url = GURL());
void TellAddon(content::BrowserContext* context,
               const extensions::Extension& addon,
               extensions::events::HistogramValue value,
               const std::string& name,
               base::ListValue args,
               bool clicked,
               const GURL& url = GURL());

bool IsCovered(content::RenderFrameHost* frame);
bool IsCovering(content::RenderFrameHost* frame);
bool IsCoveredSite(const GURL& url);
void AddClosed(std::vector<network::mojom::CorsOriginPatternPtr>* list);
bool IsShielded(const GURL& url, const net::HttpResponseHeaders* headers);
void Expecting(content::RenderFrameHost* frame, bool covered);
void NotExpecting(content::RenderFrameHost* frame);
void KeepSites(user_prefs::PrefRegistrySyncable* registry);
void ReadSites(PrefService* prefs);
void AddonsSettled(bool all);
void AddSite(content::BrowserContext* context, const GURL& url, bool keep);
bool IsListed(content::WebContents* contents);
int NumberOf(content::WebContents* contents);
content::WebContents* TabNumbered(content::BrowserContext* context, int id);
const extensions::Extension* AddonNamed(content::BrowserContext* context,
                                        const extensions::ExtensionId& id);

bool MayRead(content::WebContents* contents,
             const extensions::Extension& addon);
base::DictValue DescribeTab(content::WebContents* contents,
                            const extensions::Extension* reader);
int WindowOf(EngineTab tab);
content::WebContents* FrontTab(int window);
int FocusedWindow();
int LastWindow();
int WindowFor(Call& call);
int WindowForSender(content::WebContents* sender);
std::vector<EngineTab> TabsIn(int window);
void WatchTab(content::WebContents* contents);
void UnwatchTab(content::WebContents* contents);
void UnwatchPaths(content::WebContents* contents);
bool IsOfTools(const GURL& url);
EngineTab OpenFor(content::BrowserContext* context,
                  const GURL& url,
                  EngineTab from,
                  const EngineOpening& how);
void AddTabCalls(ExtensionFunctionRegistry* registry);
void AddOldCalls(ExtensionFunctionRegistry* registry);

void WatchPaths(content::WebContents* contents);
void AddWebCalls(ExtensionFunctionRegistry* registry);

void ReadMenus(content::BrowserContext* context,
               const extensions::Extension& addon);
void DropMenus(const extensions::ExtensionId& id);
void AddMenuCalls(ExtensionFunctionRegistry* registry);

base::ListValue KeysOf(const extensions::Extension& addon);
void DropKeys(const extensions::ExtensionId& id);
void AddKeyCalls(ExtensionFunctionRegistry* registry);

bool AddonNoticed(content::BrowserContext* context,
                  std::string_view id,
                  bool clicked);
void DropNotices(const extensions::ExtensionId& id);
void AddNoticeCalls(ExtensionFunctionRegistry* registry);

base::DictValue HeldBy(const extensions::ExtensionId& id);
void ReadHolds(content::BrowserContext* context,
               const extensions::Extension& addon);
void DropHolds(const extensions::ExtensionId& id);
void AddPrivacyCalls(ExtensionFunctionRegistry* registry);

extensions::ManagementAPIDelegate* MakeManager();
std::unique_ptr<extensions::ValueStoreCache> MakeSyncStores(
    scoped_refptr<value_store::ValueStoreFactory> factory);
std::unique_ptr<extensions::ValueStoreCache> MakeManagedStores();
std::unique_ptr<extensions::ExtensionInstallPromptClient> MakeConsent();
void SureOfAddons(bool on);
void ForgetAddon(content::BrowserContext* context, const std::string& id);
void ReadAddon(content::BrowserContext* context,
               const base::FilePath& folder,
               bool may_ask,
               base::OnceCallback<void(const std::string& id,
                                       const std::string& problem)> done);

EngineTab OpenerOf(content::WebContents* popup);
bool Press(content::WebContents* contents,
           const extensions::Extension& addon,
           bool clicked,
           bool only_popup);
void CountActions(content::BrowserContext* context,
                  const extensions::Extension& addon,
                  int tab,
                  int count,
                  bool clear);
void ForgetButton(content::BrowserContext* context, int tab);
void AddButtonCalls(ExtensionFunctionRegistry* registry);

}

#endif
