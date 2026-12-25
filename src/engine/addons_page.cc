#include "engine/addons_page.h"

#include <memory>
#include <utility>

#include "base/command_line.h"
#include "base/containers/fixed_flat_map.h"
#include "base/no_destructor.h"
#include "chrome/renderer/extensions/api/extension_hooks_delegate.h"
#include "chrome/renderer/extensions/api/tabs_hooks_delegate.h"
#include "content/public/common/isolated_world_ids.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "content/public/renderer/worker_thread.h"
#include "engine/addons.mojom.h"
#include "engine/addons_common.h"
#include "engine/grit/addons_resources.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/features/feature_channel.h"
#include "extensions/common/manifest_handlers/csp_info.h"
#include "extensions/common/manifest_handlers/web_accessible_resources_info.h"
#include "extensions/renderer/api/core_extensions_renderer_api_provider.h"
#include "extensions/renderer/bindings/api_bindings_system.h"
#include "extensions/renderer/dispatcher.h"
#include "extensions/renderer/extensions_renderer_client.h"
#include "extensions/renderer/native_extension_bindings_system.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/resource_bundle_source_map.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "services/service_manager/public/cpp/binder_registry.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/common/security/protocol_handler_security_level.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/web_content_security_policy_struct.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url.h"
#include "third_party/blink/public/web/web_frame.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_security_policy.h"

namespace engine {
namespace {

bool g_on = false;

class Hooks : public extensions::ExtensionsRendererAPIProvider {
 public:
  void RegisterNativeHandlers(
      extensions::ModuleSystem* modules,
      extensions::NativeExtensionBindingsSystem* bindings,
      extensions::V8SchemaRegistry* schemas,
      extensions::ScriptContext* context) const override {}
  void AddBindingsSystemHooks(
      extensions::Dispatcher* dispatcher,
      extensions::NativeExtensionBindingsSystem* bindings) const override {
    bindings->api_system()->RegisterHooksDelegate(
        "tabs", std::make_unique<extensions::TabsHooksDelegate>(
                    bindings->messaging_service()));
    bindings->api_system()->RegisterHooksDelegate(
        "extension", std::make_unique<extensions::ExtensionHooksDelegate>(
                         bindings->messaging_service()));
  }
  void PopulateSourceMap(
      extensions::ResourceBundleSourceMap* sources) const override {
    static constexpr auto kSources =
        base::MakeFixedFlatMap<std::string_view, int>(
            {{"action", IDR_ADDONS_ACTION_JS},
             {"browserAction", IDR_ADDONS_BROWSER_ACTION_JS},
             {"pageAction", IDR_ADDONS_PAGE_ACTION_JS}});
    sources->RegisterSources(kSources);
  }
  void EnableCustomElementAllowlist() const override {}
  void RequireWebViewModules(
      extensions::ScriptContext* context) const override {}
};

class Pages : public extensions::ExtensionsRendererClient {
 public:
  Pages() {
    AddAPIProvider(
        std::make_unique<extensions::CoreExtensionsRendererAPIProvider>());
    AddAPIProvider(std::make_unique<Hooks>());
  }

  bool IsIncognitoProcess() const override { return false; }
  int GetLowestIsolatedWorldId() const override {
    return content::ISOLATED_WORLD_ID_CONTENT_END + 10;
  }
  bool MayRunIn(content::RenderFrame* frame) const override;
  void WillRunIn(content::RenderFrame* frame) override;
};

class Binder : public content::RenderFrameObserver,
               public content::RenderFrameObserverTracker<Binder>,
               public mojom::Cover {
 public:
  explicit Binder(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<Binder>(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Cover>(
        base::BindRepeating(&Binder::Bind, base::Unretained(this)));
    blink::WebFrame* parent = frame->GetWebFrame()->Parent();
    if (parent && parent->IsWebLocalFrame()) {
      const Binder* above = Get(
          content::RenderFrame::FromWebFrame(parent->ToWebLocalFrame()));
      covered_ = next_ = above && above->covered_;
    }
  }

  service_manager::BinderRegistry* registry() { return &registry_; }
  bool covered() const { return covered_; }
  void Touch() { touched_ = true; }

 private:
  void Bind(mojo::PendingAssociatedReceiver<mojom::Cover> receiver) {
    receivers_.Add(this, std::move(receiver));
  }

  void Set(bool on, SetCallback done) override {
    next_ = on;
    covered_ |= on;
    std::move(done).Run(touched_);
  }

  void DidCreateNewDocument() override {
    covered_ = next_;
    touched_ = false;
  }

  void OnDestruct() override { delete this; }

  void OnInterfaceRequestForFrame(
      const std::string& name,
      mojo::ScopedMessagePipeHandle* pipe) override {
    registry_.TryBindInterface(name, pipe);
  }

  bool covered_ = false;
  bool next_ = false;
  bool touched_ = false;
  mojo::AssociatedReceiverSet<mojom::Cover> receivers_;
  service_manager::BinderRegistry registry_;
};

bool Pages::MayRunIn(content::RenderFrame* frame) const {
  const Binder* binder = Binder::Get(frame);
  return binder && !binder->covered();
}

void Pages::WillRunIn(content::RenderFrame* frame) {
  if (Binder* binder = Binder::Get(frame)) {
    binder->Touch();
  }
}

extensions::ExtensionsRendererClient* All() {
  return extensions::ExtensionsRendererClient::Get();
}

}

void AddonRenderer::StartAddons() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(kAddons)) {
    return;
  }
  g_on = true;
  SetUpAddons();
  extensions::SetCurrentChannel(version_info::Channel::STABLE);
  static base::NoDestructor<Pages> pages;
  extensions::ExtensionsRendererClient::Set(pages.get());
  pages->RenderThreadStarted();
  blink::WebSecurityPolicy::RegisterURLSchemeAsExtension(
      blink::WebString::FromAscii(extensions::kExtensionScheme));
}

void AddonRenderer::AddFrame(content::RenderFrame* frame) {
  if (g_on) {
    All()->RenderFrameCreated(frame, (new Binder(frame))->registry());
  }
}

void AddonRenderer::WebViewCreated(blink::WebView* view,
                                   bool by_page,
                                   const url::Origin* top) {
  if (g_on) {
    All()->WebViewCreated(view, top);
  }
}

bool AddonRenderer::AllowPopup() {
  return g_on && All()->AllowPopup();
}

bool AddonRenderer::ShouldNotifyServiceWorkerOnWebSocketActivity(
    v8::Local<v8::Context> context) {
  return g_on &&
         extensions::Dispatcher::ShouldNotifyServiceWorkerOnWebSocketActivity(
             context);
}

blink::ProtocolHandlerSecurityLevel
AddonRenderer::GetProtocolHandlerSecurityLevel(const url::Origin& origin) {
  return g_on ? All()->GetProtocolHandlerSecurityLevel()
              : blink::ProtocolHandlerSecurityLevel::kStrict;
}

void AddonRenderer::WillSendRequest(blink::WebLocalFrame* frame,
                                    ui::PageTransition transition,
                                    const blink::WebURL& upstream,
                                    const blink::WebURL& target,
                                    const net::SiteForCookies& site,
                                    const url::Origin* initiator,
                                    GURL* changed) {
  if (g_on) {
    All()->WillSendRequest(frame, transition, upstream, target, site, initiator,
                           changed);
  }
}

void AddonRenderer::RunScriptsAtDocumentStart(content::RenderFrame* frame) {
  if (g_on) {
    All()->RunScriptsAtDocumentStart(frame);
  }
}

void AddonRenderer::RunScriptsAtDocumentEnd(content::RenderFrame* frame) {
  if (g_on) {
    All()->RunScriptsAtDocumentEnd(frame);
  }
}

void AddonRenderer::RunScriptsAtDocumentIdle(content::RenderFrame* frame) {
  if (g_on) {
    All()->RunScriptsAtDocumentIdle(frame);
  }
}

void AddonRenderer::DidInitializeServiceWorkerContextOnWorkerThread(
    blink::WebServiceWorkerContextProxy* proxy,
    const GURL& scope,
    const GURL& script) {
  if (g_on) {
    All()->dispatcher()->DidInitializeServiceWorkerContextOnWorkerThread(
        proxy, scope, script);
  }
}

void AddonRenderer::WillEvaluateServiceWorkerOnWorkerThread(
    blink::WebServiceWorkerContextProxy* proxy,
    v8::Local<v8::Context> context,
    int64_t version,
    const GURL& scope,
    const GURL& script,
    const blink::ServiceWorkerToken& token) {
  if (g_on) {
    All()->dispatcher()->WillEvaluateServiceWorkerOnWorkerThread(
        proxy, context, version, scope, script, token);
  }
}

void AddonRenderer::DidStartServiceWorkerContextOnWorkerThread(
    int64_t version,
    const GURL& scope,
    const GURL& script,
    const blink::ServiceWorkerToken& token) {
  if (g_on) {
    All()->dispatcher()->DidStartServiceWorkerContextOnWorkerThread(
        version, scope, script, token);
  }
}

void AddonRenderer::WillDestroyServiceWorkerContextOnWorkerThread(
    v8::Local<v8::Context> context,
    int64_t version,
    const GURL& scope,
    const GURL& script,
    const blink::ServiceWorkerToken& token) {
  if (g_on) {
    All()->dispatcher()->WillDestroyServiceWorkerContextOnWorkerThread(
        context, version, scope, script, token);
  }
}

bool AddonRenderer::IsSafeRedirectTarget(
    const GURL& upstream,
    const GURL& target,
    const std::optional<url::Origin>& initiator) {
  if (!target.SchemeIs(extensions::kExtensionScheme)) {
    return true;
  }
  if (!g_on) {
    return false;
  }
  const scoped_refptr<const extensions::Extension> addon =
      extensions::RendererExtensionRegistry::Get()
          ->GetRefCountedExtensionOrAppByURL(target, true);
  return addon &&
         (extensions::WebAccessibleResourcesInfo::
              IsResourceWebAccessibleRedirect(addon.get(), target, initiator,
                                              upstream) ||
          addon->guid() == upstream.GetHost());
}

void AddonRenderer::AppendContentSecurityPolicy(
    const blink::WebURL& url,
    std::vector<blink::WebContentSecurityPolicyHeader>* list) {
  if (!g_on) {
    return;
  }
  const GURL address(url);
  const scoped_refptr<const extensions::Extension> addon =
      extensions::RendererExtensionRegistry::Get()
          ->GetRefCountedExtensionOrAppByURL(address);
  if (!addon) {
    return;
  }
  if (const std::optional<std::string_view> least =
          extensions::CSPInfo::GetMinimumCSPToAppend(
              *addon, address.GetPath(),
              content::WorkerThread::GetCurrentId() != 0)) {
    list->push_back({blink::WebString::FromUtf8(*least),
                     network::mojom::ContentSecurityPolicyType::kEnforce,
                     network::mojom::ContentSecurityPolicySource::kHTTP});
  }
}

}
