#include "engine/addons.h"

#include <map>
#include <utility>
#include <vector>

#include "base/barrier_closure.h"
#include "base/command_line.h"
#include "base/containers/fixed_flat_set.h"
#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/timer/timer.h"
#include "base/one_shot_event.h"
#include "base/process/kill.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "components/keyed_service/content/browser_context_dependency_manager.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/json_pref_store.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/pref_service_factory.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sync/model/string_ordinal.h"
#include "components/user_prefs/user_prefs.h"
#include "components/value_store/value_store_factory.h"
#include "components/value_store/value_store_factory_impl.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/child_process_security_policy.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/service_worker_version_base_info.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/result_codes.h"
#include "engine/addons.mojom.h"
#include "engine/addons_calls.h"
#include "engine/addons_common.h"
#include "engine/addons_inside.h"
#include "engine/addons_program.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/fence.h"
#include "engine/host.h"
#include "engine/pane.h"
#include "engine/roads.h"
#include "engine/tab.h"
#include "engine/tools.h"
#include "extensions/browser/api/cookies/cookies_api_delegate.h"
#include "extensions/browser/api/declarative_net_request/web_contents_helper.h"
#include "extensions/browser/api/extensions_api_client.h"
#include "extensions/browser/api/messaging/messaging_delegate.h"
#include "extensions/browser/api/runtime/runtime_api.h"
#include "extensions/browser/api/runtime/runtime_api_delegate.h"
#include "extensions/browser/api/storage/storage_frontend.h"
#include "extensions/browser/api/storage/value_store_cache.h"
#include "extensions/browser/api/web_request/extension_web_request_event_router.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/browser/app_sorting.h"
#include "extensions/browser/browser_context_lifetime_observer.h"
#include "extensions/browser/browser_context_lifetime_tracker.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_file_task_runner.h"
#include "extensions/browser/extension_host_delegate.h"
#include "extensions/browser/extension_host_registry.h"
#include "extensions/browser/extension_install_prompt_client.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/browser/extension_management_client.h"
#include "extensions/browser/extension_navigation_throttle.h"
#include "content/public/browser/navigation_throttle.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_prefs_factory.h"
#include "extensions/browser/extension_protocols.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_factory.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/extension_system_provider.h"
#include "extensions/browser/extension_user_script_loader.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/extensions_browser_interface_binders.h"
#include "extensions/browser/kiosk/kiosk_delegate.h"
#include "extensions/browser/management_policy.h"
#include "extensions/browser/null_app_sorting.h"
#include "extensions/browser/permissions/active_tab_permission_granter.h"
#include "extensions/browser/permissions/permissions_updater.h"
#include "extensions/browser/permissions_manager.h"
#include "extensions/browser/process_manager_factory.h"
#include "extensions/browser/process_map.h"
#include "extensions/browser/quota_service.h"
#include "extensions/browser/renderer_startup_helper.h"
#include "extensions/browser/safe_browsing_delegate.h"
#include "extensions/browser/screenshot_access.h"
#include "extensions/browser/script_executor.h"
#include "extensions/browser/service_worker/service_worker_host.h"
#include "extensions/browser/service_worker/service_worker_task_queue.h"
#include "extensions/browser/service_worker/service_worker_task_queue_factory.h"
#include "extensions/browser/service_worker_manager.h"
#include "extensions/browser/state_store.h"
#include "extensions/browser/uninstall_reason.h"
#include "extensions/browser/url_loader_factory_manager.h"
#include "extensions/browser/url_request_util.h"
#include "extensions/browser/user_script_manager.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/features/feature_channel.h"
#include "extensions/common/file_util.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/manifest_handlers/content_scripts_handler.h"
#include "extensions/common/manifest_handlers/sandboxed_page_info.h"
#include "extensions/common/mojom/event_router.mojom.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/common/mojom/renderer_host.mojom.h"
#include "extensions/common/mojom/service_worker_host.mojom.h"
#include "extensions/common/mojom/web_request_host.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/switches.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/mojom/ip_address_space.mojom.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"
#include "url/url_constants.h"

namespace engine {
namespace {

using content::BrowserContext;
using extensions::Extension;
using extensions::ExtensionId;
using extensions::ExtensionRegistry;

class Broker;
Broker* g_broker = nullptr;

const Extension* Owner(BrowserContext* context, const GURL& url) {
  return Addons::Serves(context) && url.SchemeIs(extensions::kExtensionScheme)
             ? ExtensionRegistry::Get(context)
                   ->enabled_extensions()
                   .GetExtensionOrAppByURL(url)
             : nullptr;
}

const Extension* Owner(BrowserContext* context,
                       const content::SecurityPrincipal& principal) {
  return Addons::Serves(context) &&
                 principal.SchemeIs(extensions::kExtensionScheme)
             ? ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
                   ExtensionId(principal.GetHost()))
             : nullptr;
}

constexpr base::TimeDelta kRest = base::Seconds(1);
constexpr base::TimeDelta kRemembers = base::Minutes(10);
constexpr size_t kMostRevivals = 3;

void Revive(base::WeakPtr<BrowserContext> context, const ExtensionId& id) {
  static base::NoDestructor<std::map<ExtensionId, std::vector<base::TimeTicks>>>
      before;
  if (!Addons::Serves(context.get()) || !AddonNamed(context.get(), id)) {
    return;
  }
  std::vector<base::TimeTicks>& times = (*before)[id];
  const base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(times,
                [&](base::TimeTicks time) { return now - time > kRemembers; });
  if (times.size() < kMostRevivals) {
    times.push_back(now);
    extensions::ExtensionRegistrar::Get(context.get())->ReloadExtension(id);
  }
}

class Watch : public extensions::ExtensionWebContentsObserver,
              public content::WebContentsUserData<Watch> {
 private:
  friend class content::WebContentsUserData<Watch>;
  explicit Watch(content::WebContents* contents)
      : extensions::ExtensionWebContentsObserver(contents),
        content::WebContentsUserData<Watch>(*contents) {}

  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override {
    if (extensions::GetViewType(web_contents()) !=
        extensions::mojom::ViewType::kExtensionBackgroundPage) {
      return;
    }
    const Extension* addon =
        Owner(browser_context(), web_contents()->GetLastCommittedURL());
    if (addon) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(&Revive, browser_context()->GetWeakPtr(),
                         addon->id()),
          kRest);
    }
  }

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Watch);

class Covered : public content::DocumentUserData<Covered> {
 private:
  friend class content::DocumentUserData<Covered>;
  explicit Covered(content::RenderFrameHost* frame)
      : content::DocumentUserData<Covered>(frame) {}

  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(Covered);

}

bool IsOfTools(const GURL& url) {
  return url.SchemeIs(url::kHttpsScheme) && url.host() == kToolsHost;
}

bool IsCovered(content::RenderFrameHost* frame) {
  return Covered::GetForCurrentDocument(frame->GetOutermostMainFrame());
}

namespace {

bool WantsCover(content::NavigationHandle* handle) {
  return IsShielded(handle->GetURL(), handle->GetResponseHeaders()) ||
         IsOfTools(handle->GetURL());
}

std::set<std::string>& Waiting() {
  static base::NoDestructor<std::set<std::string>> all;
  return *all;
}

std::set<std::string>& Bounded() {
  static base::NoDestructor<std::set<std::string>> all;
  return *all;
}

bool& Waited() {
  static bool waited = false;
  return waited;
}

void Cover(content::RenderFrameHost* frame,
           bool on,
           base::OnceCallback<void(bool)> done) {
  if (frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Cover> cover;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&cover);
    mojom::Cover* raw = cover.get();
    raw->Set(on, base::BindOnce(
                     [](mojo::AssociatedRemote<mojom::Cover> cover,
                        base::OnceCallback<void(bool)> done,
                        bool touched) { std::move(done).Run(touched); },
                     std::move(cover), std::move(done)));
  }
}

constexpr base::TimeDelta kSettled = base::Milliseconds(1100);

class Shown : public content::WebContentsObserver,
              public content::WebContentsUserData<Shown> {
 public:
  extensions::ScriptExecutor* scripts() { return &scripts_; }

  bool covered() {
    return IsCovered(web_contents()->GetPrimaryMainFrame());
  }

  void CoverNow() {
    AddSite(web_contents()->GetBrowserContext(),
            web_contents()->GetLastCommittedURL(), false);
    Covered::CreateForCurrentDocument(web_contents()->GetPrimaryMainFrame());
    web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [this](content::RenderFrameHost* frame) {
          Expecting(frame, true);
          Cover(frame, true,
                base::BindOnce(&Shown::Clean, weak_.GetWeakPtr(),
                               web_contents()
                                   ->GetPrimaryMainFrame()
                                   ->GetWeakDocumentPtr()));
        });
  }

  bool Relocks(content::NavigationHandle* handle) {
    return relocks_ && handle->IsInPrimaryMainFrame() &&
           handle->GetNavigationEntry() &&
           handle->GetNavigationEntry()->GetUniqueID() == relocks_;
  }

 private:
  friend class content::WebContentsUserData<Shown>;
  explicit Shown(content::WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Shown>(*contents),
        scripts_(contents),
        rules_(contents) {
    contents->ForEachRenderFrameHost(
        [this](content::RenderFrameHost* frame) { Name(frame); });
  }

  void Clean(content::WeakDocumentPtr page, bool touched) {
    if (touched) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(&Shown::Afresh, weak_.GetWeakPtr(), std::move(page)),
          kSettled);
    }
  }

  void Afresh(content::WeakDocumentPtr page) {
    content::RenderFrameHost* frame = page.AsRenderFrameHostIfValid();
    if (relocks_ || !frame || !frame->IsInPrimaryMainFrame()) {
      return;
    }
    content::NavigationController& history = web_contents()->GetController();
    content::NavigationEntry* entry = history.GetLastCommittedEntry();
    relocks_ = entry->GetUniqueID();
    if (entry->GetHasPostData()) {
      history.Reload(content::ReloadType::NORMAL, true);
    } else {
      history.SetNeedsReload();
      history.LoadIfNecessary();
    }
  }

  void RenderFrameCreated(content::RenderFrameHost* frame) override {
    Name(frame);
    if (frame->GetParentOrOuterDocument() && IsCovered(frame)) {
      Cover(frame, true, base::DoNothing());
    }
  }

  void RenderFrameDeleted(content::RenderFrameHost* frame) override {
    NotExpecting(frame);
  }

  void ReadyToCommitNavigation(content::NavigationHandle* handle) override {
    if (!handle->IsSameDocument() && !handle->IsPageActivation()) {
      content::RenderFrameHost* parent =
          handle->GetParentFrameOrOuterDocument();
      const bool on = (parent && IsCovering(parent)) || WantsCover(handle) ||
                      Relocks(handle);
      Cover(handle->GetRenderFrameHost(), on, base::DoNothing());
      Expecting(handle->GetRenderFrameHost(), on);
      if (Waited() && handle->GetRenderFrameHost()->IsRenderFrameLive()) {
        mojo::AssociatedRemote<mojom::Cover> cover;
        handle->GetRenderFrameHost()
            ->GetRemoteAssociatedInterfaces()
            ->GetInterface(&cover);
        const bool pane = IsPane(web_contents());
        std::vector<std::string> waiting;
        std::vector<std::string> out;
        for (const scoped_refptr<const Extension>& addon :
             ExtensionRegistry::Get(web_contents()->GetBrowserContext())
                 ->enabled_extensions()) {
          if (IsPaned(addon->id()) != pane) {
            out.push_back(addon->id());
          } else if (!pane && Waiting().contains(addon->id())) {
            waiting.push_back(addon->id());
          }
        }
        cover->Wait(waiting, out);
        base::flat_map<std::string, std::string> bounds;
        for (const std::string& one : Bounded()) {
          bounds.emplace(one, BoundsOf(one));
        }
        cover->Bound(bounds);
      }
      if (!parent && !IsOfTools(handle->GetURL()) && WantsCover(handle)) {
        AddSite(web_contents()->GetBrowserContext(), handle->GetURL(), true);
      }
    }
  }

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (handle->HasCommitted() && !handle->IsSameDocument() &&
        !handle->IsPageActivation() &&
        !handle->GetParentFrameOrOuterDocument()) {
      if (WantsCover(handle) || Relocks(handle)) {
        Covered::CreateForCurrentDocument(handle->GetRenderFrameHost());
      }
      relocks_ = 0;
    }
  }

  void Name(content::RenderFrameHost* frame) {
    if (!frame->IsRenderFrameLive()) {
      return;
    }
    if (auto* local =
            Watch::FromWebContents(web_contents())->GetLocalFrame(frame)) {
      local->SetTabId(
          sessions::SessionTabHelper::IdForTab(BehindPane(web_contents()))
              .id());
    }
  }

  extensions::ScriptExecutor scripts_;
  extensions::declarative_net_request::WebContentsHelper rules_;
  int relocks_ = 0;
  base::WeakPtrFactory<Shown> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Shown);

content::WebContents* Reachable(BrowserContext* context, int id) {
  content::WebContents* found = TabNumbered(context, id);
  return found && !IsCovered(found->GetPrimaryMainFrame()) ? found : nullptr;
}

class Messages : public extensions::MessagingDelegate {
 public:
  PolicyPermission IsNativeMessagingHostAllowed(
      BrowserContext* context,
      const std::string& name) override {
    return PolicyPermission::ALLOW_ALL;
  }

  std::unique_ptr<extensions::MessagePort> CreateReceiverForNativeApp(
      BrowserContext* context,
      base::WeakPtr<extensions::MessagePort::ChannelDelegate> channel,
      content::RenderFrameHost* source,
      const extensions::ExtensionId& addon,
      const extensions::PortId& port,
      const std::string& name,
      bool all,
      const extensions::SigningCertificates& certificates,
      std::string* problem) override {
    return OpenProgram(context, std::move(channel), addon, port, name);
  }

  std::optional<base::DictValue> MaybeGetTabInfo(
      content::WebContents* contents) override {
    contents = BehindPane(contents);
    if (!contents || !IsListed(contents) ||
        !Shown::FromWebContents(contents)) {
      return std::nullopt;
    }
    base::DictValue tab = DescribeTab(contents, nullptr);
    if (!Shown::FromWebContents(contents)->covered()) {
      tab.Set("url", contents->GetLastCommittedURL().spec());
      tab.Set("title", contents->GetTitle());
    }
    return tab;
  }

  content::WebContents* GetWebContentsByTabId(BrowserContext* context,
                                              int id) override {
    return Reachable(context, id);
  }
};

class Stores : public extensions::CookiesApiDelegate {
 public:
  std::vector<CookieStoreContext> GetCookieStoreContexts(
      BrowserContext& context,
      bool private_too) override {
    std::vector<int> tabs;
    Tab::ForEach(base::BindRepeating(
        [](std::vector<int>* tabs, content::WebContents* contents) {
          if (IsListed(contents)) {
            tabs->push_back(NumberOf(contents));
          }
        },
        &tabs));
    std::vector<CookieStoreContext> list;
    list.push_back({raw_ref<BrowserContext>(context), std::move(tabs)});
    return list;
  }
};

class Functions : public extensions::ExtensionsAPIClient {
 public:
  void AddAdditionalValueStoreCaches(
      BrowserContext* context,
      const scoped_refptr<value_store::ValueStoreFactory>& factory,
      extensions::SettingsChangedCallback observer,
      std::map<extensions::settings_namespace::Namespace,
               raw_ptr<extensions::ValueStoreCache, DanglingUntriaged>>* stores)
      override {
    (*stores)[extensions::settings_namespace::SYNC] =
        MakeSyncStores(factory).release();
    (*stores)[extensions::settings_namespace::MANAGED] =
        MakeManagedStores().release();
  }
  bool ShouldHideResponseHeader(const GURL& url,
                                const std::string& name) const override {
    return base::EqualsCaseInsensitiveASCII(name, "page-shield") ||
           ((base::EqualsCaseInsensitiveASCII(name, "set-cookie") ||
             base::EqualsCaseInsensitiveASCII(name, "cookie")) &&
            IsCoveredSite(url));
  }
  bool ShouldHideBrowserNetworkRequest(
      BrowserContext* context,
      const extensions::WebRequestInfo& request) const override {
    content::RenderFrameHost* frame =
        content::RenderFrameHost::FromID(request.global_id);
    if (!Addons::Serves(context) || (frame && IsCovering(frame)) ||
        IsOfTools(request.url)) {
      return true;
    }
    return IsCoveredSite(request.url) &&
           (request.web_request_type ==
                extensions::WebRequestResourceType::MAIN_FRAME ||
            !request.initiator ||
            IsCoveredSite(request.initiator->GetURL()));
  }
  bool SawPage(BrowserContext* context,
               const GURL& url,
               const net::HttpResponseHeaders& headers,
               bool main) override {
    if (!Addons::Serves(context) || !IsShielded(url, &headers)) {
      return false;
    }
    if (main && !headers.IsRedirect(nullptr)) {
      AddSite(context, url, true);
    }
    return true;
  }
  void AddClosedSites(
      std::vector<network::mojom::CorsOriginPatternPtr>* list) override {
    AddClosed(list);
  }
  void UpdateActionCount(BrowserContext* context,
                         const ExtensionId& id,
                         int tab,
                         int count,
                         bool clear) override {
    const Extension* addon = AddonNamed(context, id);
    if (addon) {
      CountActions(context, *addon, tab, count, clear);
    }
  }
  void ClearActionCount(BrowserContext* context,
                        const Extension& addon) override {
    CountActions(context, addon, extensions::ExtensionAction::kDefaultTabId, 0,
                 false);
  }
  extensions::CookiesApiDelegate* GetCookiesApiDelegate() override {
    return &stores_;
  }
  extensions::ManagementAPIDelegate* CreateManagementAPIDelegate()
      const override {
    return MakeManager();
  }
  extensions::MessagingDelegate* GetMessagingDelegate() override {
    return &messages_;
  }

 private:
  Messages messages_;
  Stores stores_;
};

class Lifetimes : public extensions::BrowserContextLifetimeTracker {
 public:
  void StartObserving(
      BrowserContext& context,
      extensions::BrowserContextLifetimeObserver& observer) override {}
  void StopObserving(
      extensions::BrowserContextLifetimeObserver& observer) override {}
};

class Rules : public extensions::ExtensionManagementClient {
 public:
  bool UpdatesFromWebstore(const Extension& addon) override { return false; }
  bool IsInstallationExplicitlyAllowed(const ExtensionId& id) override {
    return true;
  }
  bool IsForceInstalledInLowTrustEnvironment(const Extension& addon) override {
    return false;
  }
  const extensions::URLPatternSet& GetPolicyBlockedHosts(
      const Extension* addon) override {
    return extensions::URLPatternSet::Empty();
  }
  const extensions::URLPatternSet& GetPolicyAllowedHosts(
      const Extension* addon) override {
    return extensions::URLPatternSet::Empty();
  }
  bool UsesDefaultPolicyHostRestrictions(const Extension* addon) override {
    return true;
  }
  bool BlocklistedByDefault() const override { return false; }
  GURL GetEffectiveUpdateURL(const Extension& addon) override { return {}; }
  bool IsAllowedManifestType(extensions::Manifest::Type type,
                             const std::string& id) const override {
    return type == extensions::Manifest::Type::kExtension;
  }
  extensions::ManagedInstallationMode GetInstallationMode(
      const Extension* addon) override {
    return extensions::ManagedInstallationMode::kAllowed;
  }
  extensions::ManagedInstallationMode GetInstallationMode(
      const ExtensionId& id,
      const std::string& update_url) override {
    return extensions::ManagedInstallationMode::kAllowed;
  }
  bool IsInstallationExplicitlyBlocked(const ExtensionId& id) override {
    return false;
  }
  const std::string BlockedInstallMessage(const ExtensionId& id) override {
    return {};
  }
  bool IsPermissionSetAllowed(
      const Extension* addon,
      const extensions::PermissionSet& permissions) override {
    return true;
  }
  bool IsPermissionSetAllowed(
      const ExtensionId& id,
      const std::string& update_url,
      const extensions::PermissionSet& permissions) override {
    return true;
  }
};

class Alone : public extensions::KioskDelegate {
 public:
  bool IsAutoLaunchedKioskApp(const ExtensionId& id) const override {
    return false;
  }
};

class Platform : public extensions::RuntimeAPIDelegate {
 public:
  explicit Platform(BrowserContext* context) : context_(context) {}

  void AddUpdateObserver(extensions::UpdateObserver* observer) override {}
  void RemoveUpdateObserver(extensions::UpdateObserver* observer) override {}
  void ReloadExtension(const ExtensionId& id) override {
    extensions::ExtensionRegistrar::Get(context_)->ReloadExtension(id);
  }
  bool CheckForUpdates(const ExtensionId& id,
                       UpdateCheckCallback callback) override {
    return false;
  }
  void OpenURL(const GURL& url) override {}
  bool GetPlatformInfo(extensions::api::runtime::PlatformInfo* info) override {
#if BUILDFLAG(IS_MAC)
    info->os = extensions::api::runtime::PlatformOs::kMac;
#else
    info->os = extensions::api::runtime::PlatformOs::kLinux;
#endif
    info->arch = extensions::api::runtime::PlatformArch::kArm64;
    info->nacl_arch = extensions::api::runtime::PlatformNaclArch::kArm;
    return true;
  }
  bool RestartDevice(std::string* error) override { return false; }
  void OpenOptionsPage(const Extension* addon,
                       BrowserContext* context,
                       base::OnceCallback<void(bool)> callback) override {
    std::move(callback).Run(EngineOpenAddonOptions(Text(addon->id())));
  }

 private:
  const raw_ptr<BrowserContext> context_;
};

class Keeper : public extensions::ExtensionHostDelegate {
 public:
  void OnExtensionHostCreated(content::WebContents* contents) override {
    Client::Get()->Dress(contents->GetBrowserContext(),
                         contents->GetMutableRendererPrefs());
    extensions::ExtensionsBrowserClient::Get()
        ->CreateExtensionWebContentsObserver(contents);
  }
  void CreateTab(std::unique_ptr<content::WebContents> contents,
                 const GURL& url,
                 const ExtensionId& id,
                 WindowOpenDisposition disposition,
                 const blink::mojom::WindowFeatures& features,
                 bool clicked) override {
    const EngineOpening how = {EngineInFront, clicked, 0, 0, 0, 0};
    const EngineTab tab = Tab::Adopt(std::move(contents));
    if (!Host().opened(0, tab, &how)) {
      Tab::Close(tab);
    }
  }
  void ProcessMediaAccessRequest(content::WebContents* contents,
                                 const content::MediaStreamRequest& request,
                                 content::MediaResponseCallback callback,
                                 const Extension* addon) override {
    std::move(callback).Run(
        blink::mojom::StreamDevicesSet(),
        blink::mojom::MediaStreamRequestResult::PERMISSION_DENIED, nullptr);
  }
  bool CheckMediaAccessPermission(content::RenderFrameHost* frame,
                                  const url::Origin& origin,
                                  blink::mojom::MediaStreamType type,
                                  const Extension* addon) override {
    return false;
  }
  content::PictureInPictureResult EnterPictureInPicture(
      content::WebContents* contents) override {
    return content::PictureInPictureResult::kNotSupported;
  }
  void ExitPictureInPicture() override {}
};

class Installs : public extensions::ExtensionRegistrar::Delegate {
 public:
  explicit Installs(BrowserContext* context) : context_(context) {}

  void PreAddExtension(const Extension* addon,
                       const Extension* old) override {
    extensions::PermissionsUpdater updater(context_);
    updater.InitializePermissions(addon);
    updater.GrantActivePermissions(addon);
  }
  void OnAddNewOrUpdatedExtension(const Extension* addon) override {}
  void PostActivateExtension(scoped_refptr<const Extension> addon) override {
    ReadMenus(context_, *addon);
    ReadHolds(context_, *addon);
    Host().addon(Text(addon->id()), 0);
  }
  void PostDeactivateExtension(scoped_refptr<const Extension> addon) override {
    std::vector<EngineTab> own;
    Tab::ForEach(base::BindRepeating(
        [](const Extension* addon, std::vector<EngineTab>* own,
           content::WebContents* contents) {
          if (addon->origin().IsSameOriginWith(
                  contents->GetLastCommittedURL())) {
            own->push_back(Tab::IdOf(contents));
          }
        },
        base::RetainedRef(addon), &own));
    for (EngineTab tab : own) {
      Tab::CloseAndTell(tab);
    }
    DropMenus(addon->id());
    DropKeys(addon->id());
    DropNotices(addon->id());
    DropHolds(addon->id());
    Host().addon(Text(addon->id()), 0);
  }
  void PreUninstallExtension(scoped_refptr<const Extension> addon) override {}
  void PostUninstallExtension(scoped_refptr<const Extension> addon,
                              base::OnceClosure done) override {
    auto both = base::BarrierClosure(
        2, done ? std::move(done) : base::OnceClosure(base::DoNothing()));
    extensions::util::GetStoragePartitionForExtensionId(addon->id(), context_)
        ->ClearDataForOrigin(
            ~content::StoragePartition::REMOVE_DATA_MASK_SHADER_CACHE,
            addon->url(), both);
    extensions::StorageFrontend::Get(context_)->DeleteStorageSoon(addon->id(),
                                                                  both);
  }
  void LoadExtensionForReload(const ExtensionId& id,
                              const base::FilePath& path) override {
    ReadAddon(context_, path, false, base::DoNothing());
  }
  void LoadExtensionForReloadWithQuietFailure(
      const ExtensionId& id,
      const base::FilePath& path) override {
    LoadExtensionForReload(id, path);
  }
  void ShowExtensionDisabledError(const Extension* addon,
                                  bool is_remote_install) override {}
  bool CanEnableExtension(const Extension* addon) override { return true; }
  bool CanDisableExtension(const Extension* addon) override { return true; }
  void GrantActivePermissions(const Extension* addon) override {
    extensions::PermissionsUpdater(context_).GrantActivePermissions(addon);
  }
  void UpdateExternalExtensionAlert() override {}
  void OnExtensionInstalled(const Extension* addon,
                            const syncer::StringOrdinal& page,
                            int flags,
                            base::DictValue rules) override {
    if (!extensions::ExtensionPrefs::Get(context_)->HasPrefForExtension(
            addon->id())) {
      ForgetRoads(std::string_view(), base::Time());
    }
    extensions::ExtensionRegistrar::Get(context_)->AddNewOrUpdatedExtension(
        addon, flags, page, std::string(), std::move(rules));
  }

 private:
  const raw_ptr<BrowserContext> context_;
};

class System : public extensions::ExtensionSystem {
 public:
  explicit System(BrowserContext* context)
      : context_(context),
        installs_(context),
        stores_(base::MakeRefCounted<value_store::ValueStoreFactoryImpl>(
            context->GetPath())),
        state_(context,
               stores_,
               extensions::StateStore::BackendType::STATE,
               false),
        rules_(context,
               stores_,
               extensions::StateStore::BackendType::RULES,
               false),
        scripts_(context,
                 stores_,
                 extensions::StateStore::BackendType::SCRIPTS,
                 false) {}

  void InitForRegularProfile(bool enabled) override {
    workers_ = std::make_unique<extensions::ServiceWorkerManager>(context_);
    user_scripts_ = std::make_unique<extensions::UserScriptManager>(context_);
    extensions::ExtensionRegistrar::Get(context_)->Init(
        &installs_, enabled, base::CommandLine::ForCurrentProcess(),
        context_->GetPath().AppendASCII(extensions::kInstallDirectoryName),
        context_->GetPath().AppendASCII(
            extensions::kUnpackedInstallDirectoryName));
    ready_.Signal();
  }

  void Shutdown() override {
    user_scripts_.reset();
    workers_.reset();
  }

  extensions::ExtensionService* extension_service() override {
    return nullptr;
  }
  extensions::ManagementPolicy* management_policy() override {
    return &policy_;
  }
  extensions::ServiceWorkerManager* service_worker_manager() override {
    return workers_.get();
  }
  extensions::UserScriptManager* user_script_manager() override {
    return user_scripts_.get();
  }
  extensions::StateStore* state_store() override { return &state_; }
  extensions::StateStore* rules_store() override { return &rules_; }
  extensions::StateStore* dynamic_user_scripts_store() override {
    return &scripts_;
  }
  scoped_refptr<value_store::ValueStoreFactory> store_factory() override {
    return stores_;
  }
  extensions::QuotaService* quota_service() override { return &quota_; }
  extensions::AppSorting* app_sorting() override { return &sorting_; }
  const base::OneShotEvent& ready() const override { return ready_; }
  bool is_ready() const override { return ready_.is_signaled(); }
  extensions::ContentVerifier* content_verifier() override { return nullptr; }
  void InstallUpdate(const ExtensionId& id,
                     const std::string& key,
                     const base::FilePath& folder,
                     bool now,
                     InstallUpdateCallback done) override {}
  void PerformActionBasedOnOmahaAttributes(
      const ExtensionId& id,
      const base::DictValue& attributes) override {}

 private:
  const raw_ptr<BrowserContext> context_;
  Installs installs_;
  scoped_refptr<value_store::ValueStoreFactory> stores_;
  extensions::StateStore state_;
  extensions::StateStore rules_;
  extensions::StateStore scripts_;
  extensions::ManagementPolicy policy_;
  extensions::QuotaService quota_;
  extensions::NullAppSorting sorting_;
  std::unique_ptr<extensions::ServiceWorkerManager> workers_;
  std::unique_ptr<extensions::UserScriptManager> user_scripts_;
  base::OneShotEvent ready_;
};

class Systems : public extensions::ExtensionSystemProvider {
 public:
  static Systems* Get() {
    static base::NoDestructor<Systems> systems;
    return systems.get();
  }

  extensions::ExtensionSystem* GetForBrowserContext(
      BrowserContext* context) override {
    return static_cast<System*>(GetServiceForBrowserContext(context, true));
  }

 private:
  friend class base::NoDestructor<Systems>;

  Systems();

  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      BrowserContext* context) const override {
    return std::make_unique<System>(context);
  }
  BrowserContext* GetBrowserContextToUse(
      BrowserContext* context) const override {
    return Addons::Serves(context) ? context : nullptr;
  }
  bool ServiceIsCreatedWithBrowserContext() const override { return true; }
};

class Broker : public extensions::ExtensionsBrowserClient {
 public:
  Broker() {
    AddAPIProvider(std::make_unique<Calls>());
    extensions::SetCurrentChannel(version_info::Channel::STABLE);
  }

  void Know(BrowserContext* context) { context_ = context; }
  void Leave(BrowserContext* context) { leaving_ |= context_ == context; }
  void Forget(BrowserContext* context) {
    if (context_ == context) {
      context_ = nullptr;
      leaving_ = false;
    }
  }
  bool Serves(BrowserContext* context) const {
    return context && context == context_;
  }

  void Init() override {}
  bool IsShuttingDown() override { return !context_ || leaving_; }
  bool AreExtensionsDisabled(const base::CommandLine& line,
                             BrowserContext* context) override {
    return !Serves(context);
  }
  bool IsValidContext(void* context) override {
    return context && context == context_ && !leaving_;
  }
  bool IsSameContext(BrowserContext* first, BrowserContext* second) override {
    return first == second;
  }
  bool HasOffTheRecordContext(BrowserContext* context) override {
    return false;
  }
  BrowserContext* GetOffTheRecordContext(BrowserContext* context) override {
    return nullptr;
  }
  BrowserContext* GetOriginalContext(BrowserContext* context) override {
    return context;
  }
  BrowserContext* GetContextRedirectedToOriginal(
      BrowserContext* context) override {
    return Mine(context);
  }
  BrowserContext* GetContextRedirectedToOriginalWithoutAshInternals(
      BrowserContext* context) override {
    return Mine(context);
  }
  BrowserContext* GetContextOwnInstance(BrowserContext* context) override {
    return Mine(context);
  }
  BrowserContext* GetContextForOriginalOnly(BrowserContext* context) override {
    return Mine(context);
  }
  bool AreExtensionsDisabledForContext(BrowserContext* context) override {
    return !Serves(context);
  }
  bool IsGuestSession(BrowserContext* context) const override { return false; }
  bool IsExtensionIncognitoEnabled(const ExtensionId& id,
                                   BrowserContext* context) const override {
    return false;
  }
  bool IsExtensionIncognitoEnabled(const Extension* addon,
                                   BrowserContext* context) const override {
    return false;
  }
  bool CanExtensionCrossIncognito(const Extension* addon,
                                  BrowserContext* context) const override {
    return false;
  }
  extensions::BrowserContextLifetimeTracker* GetBrowserContextLifetimeTracker()
      override {
    return &lifetimes_;
  }
  base::FilePath GetBundleResourcePath(const network::ResourceRequest& request,
                                       const base::FilePath& folder,
                                       int* id) const override {
    *id = 0;
    return {};
  }
  void LoadResourceFromResourceBundle(
      const network::ResourceRequest& request,
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      const base::FilePath& path,
      int id,
      scoped_refptr<net::HttpResponseHeaders> headers,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      BrowserContext* context) override {}
  bool AllowCrossRendererResourceLoad(
      const network::ResourceRequest& request,
      network::mojom::RequestDestination destination,
      ui::PageTransition transition,
      content::ChildProcessId process,
      bool is_incognito,
      const Extension* addon,
      const extensions::ExtensionSet& addons,
      const extensions::ProcessMap& map,
      const GURL& upstream) override {
    bool allowed = false;
    return extensions::url_request_util::AllowCrossRendererResourceLoad(
               request, destination, transition, process, is_incognito, addon,
               addons, map, upstream, &allowed) &&
           allowed;
  }
  void GetEarlyExtensionPrefsObservers(
      BrowserContext* context,
      std::vector<extensions::EarlyExtensionPrefsObserver*>* observers)
      const override {}
  extensions::ProcessManagerDelegate* GetProcessManagerDelegate()
      const override {
    return nullptr;
  }
  mojo::PendingRemote<network::mojom::URLLoaderFactory>
  GetControlledFrameEmbedderURLLoader(const url::Origin& origin,
                                      content::FrameTreeNodeId frame,
                                      BrowserContext* context) override {
    return {};
  }
  std::unique_ptr<extensions::ExtensionHostDelegate>
  CreateExtensionHostDelegate() override {
    return std::make_unique<Keeper>();
  }
  bool DidVersionUpdate(BrowserContext* context) override { return false; }
  void PermitExternalProtocolHandler() override {}
  bool IsInDemoMode() override { return false; }
  bool IsScreensaverInDemoMode(const std::string& id) override {
    return false;
  }
  bool IsRunningInForcedAppMode() override { return false; }
  bool IsAppModeForcedForApp(const ExtensionId& id) override { return false; }
  bool IsLoggedInAsPublicAccount() override { return false; }
  extensions::ExtensionSystemProvider* GetExtensionSystemFactory() override {
    return Systems::Get();
  }
  void RegisterBrowserInterfaceBindersForFrame(
      mojo::BinderMapWithContext<content::RenderFrameHost*>* map,
      content::RenderFrameHost* frame,
      const Extension* addon) const override {
    extensions::PopulateExtensionFrameBinders(map, frame, addon);
  }
  std::unique_ptr<extensions::RuntimeAPIDelegate> CreateRuntimeAPIDelegate(
      BrowserContext* context) const override {
    return std::make_unique<Platform>(context);
  }
  const extensions::ComponentExtensionResourceManager*
  GetComponentExtensionResourceManager() override {
    return nullptr;
  }
  void BroadcastEventToRenderers(
      extensions::events::HistogramValue value,
      const std::string& name,
      scoped_refptr<const extensions::EventArgs> args,
      bool private_too) override {
    if (context_) {
      extensions::EventRouter::Get(context_)->BroadcastEvent(
          std::make_unique<extensions::Event>(value, name, std::move(args)));
    }
  }
  extensions::ExtensionCache* GetExtensionCache() override { return nullptr; }
  bool IsBackgroundUpdateAllowed() override { return false; }
  bool IsMinBrowserVersionSupported(const std::string& version) override {
    return true;
  }
  void CreateExtensionWebContentsObserver(
      content::WebContents* contents) override {
    if (Serves(contents->GetBrowserContext())) {
      Watch::CreateForWebContents(contents);
      Watch::FromWebContents(contents)->Initialize();
    }
  }
  extensions::ExtensionWebContentsObserver* GetExtensionWebContentsObserver(
      content::WebContents* contents) override {
    return Watch::FromWebContents(contents);
  }
  void GetTabAndWindowIdForWebContents(content::WebContents* contents,
                                       int* tab,
                                       int* window) override {
    contents = BehindPane(contents);
    if (!contents) {
      *tab = *window = -1;
      return;
    }
    *tab = sessions::SessionTabHelper::IdForTab(contents).id();
    *window =
        sessions::SessionTabHelper::IdForWindowContainingTab(contents).id();
  }
  bool IsValidTabId(BrowserContext* context,
                    int id,
                    bool private_too,
                    content::WebContents** contents) const override {
    content::WebContents* found = Reachable(context, id);
    if (contents) {
      *contents = found;
    }
    return found;
  }
  extensions::ScriptExecutor* GetScriptExecutorForTab(
      content::WebContents& contents) override {
    Shown* shown = Shown::FromWebContents(&contents);
    return shown && !shown->covered() ? shown->scripts() : nullptr;
  }
  content::WebContents* ForAddon(content::WebContents* contents,
                                 const std::string& id) override {
    return engine::ForAddon(contents, id);
  }
  extensions::KioskDelegate* GetKioskDelegate() override { return &alone_; }
  std::unique_ptr<extensions::ExtensionInstallPromptClient>
  CreateInstallPromptForNativeWindow(
      gfx::NativeWindow window,
      BrowserContext& context,
      std::unique_ptr<extensions::InstallPromptData> prompt) override {
    return MakeConsent();
  }
  extensions::SafeBrowsingDelegate* GetSafeBrowsingDelegate() override {
    return &safety_;
  }
  std::string GetApplicationLocale() override {
    return Languages().substr(0, Languages().find(','));
  }
  extensions::ExtensionManagementClient* GetExtensionManagementClient(
      BrowserContext* context) override {
    return &rules_;
  }
  bool IsExtensionEnabled(const ExtensionId& id,
                          BrowserContext* context) const override {
    return Serves(context) &&
           extensions::ExtensionRegistrar::Get(context)->IsExtensionEnabled(
               id);
  }
  base::expected<void, extensions::ScreenshotAccessError>
  IsScreenshotRestricted(content::WebContents* contents) const override {
    Shown* shown = Shown::FromWebContents(contents);
    if (!shown || shown->covered()) {
      return base::unexpected(
          extensions::ScreenshotAccessError::kDisabledByPreferences);
    }
    return base::ok();
  }
  void SignalContentScriptsLoaded(BrowserContext* context) override {
    for (base::OnceClosure& each : std::exchange(waiting_, {})) {
      std::move(each).Run();
    }
  }

  void WhenReady(const Extension* addon, base::OnceClosure done) {
    if (extensions::ContentScriptsInfo::GetContentScripts(addon).empty() ||
        extensions::ExtensionSystem::Get(context_)
            ->user_script_manager()
            ->GetUserScriptLoaderForExtension(addon->id())
            ->HasLoadedScripts()) {
      std::move(done).Run();
    } else {
      waiting_.push_back(std::move(done));
    }
  }

 private:
  BrowserContext* Mine(BrowserContext* context) const {
    return Serves(context) ? context : nullptr;
  }

  raw_ptr<BrowserContext> context_ = nullptr;
  std::vector<base::OnceClosure> waiting_;
  Functions functions_;
  Lifetimes lifetimes_;
  bool leaving_ = false;
  Rules rules_;
  Alone alone_;
  extensions::SafeBrowsingDelegate safety_;
};

Systems::Systems()
    : extensions::ExtensionSystemProvider(
          "ExtensionSystem",
          BrowserContextDependencyManager::GetInstance()) {
  DependsOn(extensions::EventRouterFactory::GetInstance());
  DependsOn(extensions::ExtensionHostRegistry::GetFactory());
  DependsOn(extensions::ExtensionPrefsFactory::GetInstance());
  DependsOn(extensions::ExtensionRegistryFactory::GetInstance());
  DependsOn(extensions::ProcessManagerFactory::GetInstance());
  DependsOn(extensions::RendererStartupHelperFactory::GetInstance());
  DependsOn(extensions::ServiceWorkerTaskQueueFactory::GetInstance());
}

const Extension* Worker(BrowserContext* context, const GURL& scope) {
  const Extension* addon = Owner(context, scope);
  return addon && scope == addon->url() &&
                 extensions::BackgroundInfo::IsServiceWorkerBased(addon)
             ? addon
             : nullptr;
}

}

void Addons::SetUp() {
  SetUpAddons();
  content::ChildProcessSecurityPolicy::GetInstance()
      ->RegisterWebSafeIsolatedScheme(extensions::kExtensionScheme);
  g_broker = new Broker;
  extensions::ExtensionsBrowserClient::Set(g_broker);
  SetUpServices();
  Systems::Get();
}

void Addons::TearDown() {
  if (g_broker) {
    g_broker->StartTearDown();
  }
}

bool Addons::Serves(BrowserContext* context) {
  return g_broker && g_broker->Serves(context);
}

std::unique_ptr<PrefService> Addons::Prepare(BrowserContext* context) {
  if (!g_broker) {
    return nullptr;
  }
  auto registry = base::MakeRefCounted<user_prefs::PrefRegistrySyncable>();
  extensions::ExtensionPrefs::RegisterProfilePrefs(registry.get());
  extensions::PermissionsManager::RegisterProfilePrefs(registry.get());
  extensions::RuntimeAPI::RegisterPrefs(registry.get());
  KeepSites(registry.get());
  base::CreateDirectory(context->GetPath());
  PrefServiceFactory factory;
  factory.set_user_prefs(base::MakeRefCounted<JsonPrefStore>(
      context->GetPath().Append("Addons")));
  std::unique_ptr<PrefService> prefs = factory.Create(std::move(registry));
  user_prefs::UserPrefs::Set(context, prefs.get());
  ReadSites(prefs.get());
  g_broker->Know(context);
  return prefs;
}

void Addons::Start(BrowserContext* context) {
  if (Serves(context)) {
    extensions::ExtensionSystem::Get(context)->InitForRegularProfile(true);
  }
}

void Addons::Leave(BrowserContext* context) {
  if (g_broker) {
    g_broker->Leave(context);
  }
}

void Addons::Stop(BrowserContext* context) {
  if (g_broker) {
    g_broker->Forget(context);
  }
}

void Addons::Attach(content::WebContents* contents) {
  BrowserContext* context = contents->GetBrowserContext();
  if (!Serves(context)) {
    return;
  }
  g_broker->CreateExtensionWebContentsObserver(contents);
  if (extensions::GetViewType(contents) ==
      extensions::mojom::ViewType::kExtensionPopup) {
    return;
  }
  extensions::SetViewType(contents, extensions::mojom::ViewType::kTabContents);
  if (IsPane(contents)) {
    Shown::CreateForWebContents(contents);
    return;
  }
  sessions::SessionTabHelper::CreateForWebContents(
      contents,
      base::BindRepeating(
          [](content::WebContents*) -> sessions::SessionTabHelperDelegate* {
            return nullptr;
          }));
  Shown::CreateForWebContents(contents);
  WatchTab(contents);
  extensions::ActiveTabPermissionGranter::CreateForWebContents(
      contents, sessions::SessionTabHelper::IdForTab(contents).id(), context);
}

bool Addons::Relocks(content::NavigationHandle* handle) {
  Shown* shown = Shown::FromWebContents(handle->GetWebContents());
  return shown && shown->Relocks(handle);
}

bool Addons::MayLeave(content::WebContents* contents) {
  return !OpenerOf(contents);
}

void Addons::Hide(content::WebContents* contents) {
  LeavePane(contents);
  if (Shown* shown = Shown::FromWebContents(contents)) {
    shown->CoverNow();
  }
}

namespace {

constexpr base::TimeDelta kLongestWait = base::Milliseconds(1500);

int& Adding() {
  static int count = 0;
  return count;
}

class Patience : public content::NavigationThrottle {
 public:
  explicit Patience(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  static std::vector<base::WeakPtr<Patience>>& All() {
    static base::NoDestructor<std::vector<base::WeakPtr<Patience>>> all;
    return *all;
  }

  ThrottleCheckResult WillStartRequest() override {
    if (!Adding()) {
      return PROCEED;
    }
    All().push_back(weak_.GetWeakPtr());
    over_.Start(FROM_HERE, kLongestWait,
                base::BindOnce(&Patience::Go, base::Unretained(this)));
    return DEFER;
  }

  const char* GetNameForLogging() override { return "Patience"; }

  void Go() {
    over_.Stop();
    weak_.InvalidateWeakPtrs();
    Resume();
  }

 private:
  base::OneShotTimer over_;
  base::WeakPtrFactory<Patience> weak_{this};
};

}

void AddonsSettled(bool all) {
  Adding() = all ? 0 : std::max(0, Adding() - 1);
  if (!Adding()) {
    for (const auto& one : std::exchange(Patience::All(), {})) {
      if (one) {
        one->Go();
      }
    }
  }
}

void Addons::Add(BrowserContext* context,
                 const base::FilePath& folder,
                 Done done) {
  if (!Serves(context) || !folder.IsAbsolute()) {
    std::move(done).Run(std::string(), "folder");
    return;
  }
  ++Adding();
  done = std::move(done).Then(base::BindOnce(&AddonsSettled, false));
  ReadAddon(context, folder, true,
            base::BindOnce(
                [](base::WeakPtr<BrowserContext> context, Done done,
                   const std::string& id, const std::string& problem) {
                  const Extension* addon = AddonNamed(context.get(), id);
                  if (addon) {
                    g_broker->WhenReady(
                        addon, base::BindOnce(std::move(done), id, problem));
                  } else {
                    std::move(done).Run(std::string(),
                                        problem.empty() ? "off" : problem);
                  }
                },
                context->GetWeakPtr(), std::move(done)));
}

bool Addons::MaySign(BrowserContext* context,
                     const std::string& id,
                     const std::string& site) {
  const Extension* addon = Serves(context) ? AddonNamed(context, id) : nullptr;
  if (!addon || site == id) {
    return addon;
  }
  const GURL url("https://" + site + "/");
  return url.is_valid() && url.GetHost() == site && !url.HostIsIPAddress() &&
         net::registry_controlled_domains::HostHasRegistryControlledDomain(
             site,
             net::registry_controlled_domains::EXCLUDE_UNKNOWN_REGISTRIES,
             net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES) &&
         addon->permissions_data()->HasHostPermission(url);
}

bool Addons::Waits(BrowserContext* context, const std::string& id, bool on) {
  if (!Serves(context) || !AddonNamed(context, id)) {
    return false;
  }
  if (on) {
    Waited() = true;
    Waiting().insert(id);
  } else {
    Waiting().erase(id);
  }
  return true;
}

bool Addons::KeepOff(BrowserContext* context,
                     const std::string& id,
                     std::string_view sites) {
  const Extension* addon = Serves(context) ? AddonNamed(context, id) : nullptr;
  if (!addon) {
    return false;
  }
  extensions::URLPatternSet off;
  for (std::string_view one :
       base::SplitStringPiece(sites, " \n", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    URLPattern pattern(URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS);
    const GURL url("https://" + std::string(one) + "/");
    if (!url.is_valid() || url.GetHost() != one ||
        pattern.Parse(base::StrCat({"*", "://", "*.", one, "/", "*"})) !=
            URLPattern::ParseResult::kSuccess) {
      return false;
    }
    off.AddPattern(pattern);
  }
  const extensions::URLPatternSet before =
      addon->permissions_data()->policy_blocked_hosts();
  extensions::PermissionsUpdater(context).SetPolicyHostRestrictions(
      addon, off, extensions::URLPatternSet());
  for (const URLPattern& one : before) {
    if (!off.ContainsPattern(one)) {
      ForgetRoads(one.host(), base::Time());
    }
  }
  return true;
}

bool Addons::Needs(const std::string& id, std::string_view words) {
  static constexpr auto kWords = base::MakeFixedFlatSet<std::string_view>(
      {"everything", "fields", "media", "save", "selection", "styles", "text",
       "typing"});
  bool all = false;
  bool fields = false;
  bool save = false;
  bool text = false;
  size_t count = 0;
  for (std::string_view one :
       base::SplitStringPiece(words, " ", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    if (!kWords.contains(one)) {
      return false;
    }
    all |= one == "everything";
    fields |= one == "fields";
    save |= one == "save";
    text |= one == "text";
    ++count;
  }
  if (id.empty()) {
    return false;
  }
  if (!SetPaned(id, fields && !text && !all, save)) {
    return false;
  }
  Waited() = true;
  if (all || !count) {
    Bounded().erase(id);
  } else {
    Bounded().insert(id);
  }
  return true;
}

void Addons::Wake(content::RenderFrameHost* frame) {
  if (Waited() && frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Cover> cover;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&cover);
    cover->Wake();
  }
}

bool Addons::Rest(BrowserContext* context, const std::string& id) {
  if (!Serves(context) || !AddonNamed(context, id)) {
    return false;
  }
  std::vector<content::RenderProcessHost*> own;
  for (auto all = content::RenderProcessHost::AllHostsIterator();
       !all.IsAtEnd(); all.Advance()) {
    content::RenderProcessHost* host = all.GetCurrentValue();
    if (host->GetBrowserContext() == context &&
        extensions::ProcessMap::Get(context)->Contains(id,
                                                       host->GetID())) {
      own.push_back(host);
    }
  }
  for (content::RenderProcessHost* host : own) {
    host->Shutdown(content::RESULT_CODE_KILLED);
  }
  return true;
}

bool Addons::Drop(BrowserContext* context, const std::string& id) {
  SetPaned(id, false, false);
  if (!Serves(context)) {
    return false;
  }
  const bool here =
      ExtensionRegistry::Get(context)->GetInstalledExtension(id);
  if (!here && !extensions::ExtensionPrefs::Get(context)
                    ->GetInstalledExtensionInfo(id)) {
    return false;
  }
  ForgetAddon(context, id);
  return !here ||
         extensions::ExtensionRegistrar::Get(context)->UninstallExtension(
             id, extensions::UNINSTALL_REASON_USER_INITIATED, nullptr);
}

content::StoragePartitionConfig AddonClient::GetStoragePartitionConfigForSite(
    BrowserContext* context,
    const GURL& site) {
  return Addons::Serves(context) &&
                 site.SchemeIs(extensions::kExtensionScheme)
             ? extensions::util::GetStoragePartitionConfigForExtensionId(
                   site.GetHost(), context)
             : content::ContentBrowserClient::GetStoragePartitionConfigForSite(
                   context, site);
}

bool AddonClient::ShouldUseProcessPerSite(
    BrowserContext* context,
    const content::SecurityPrincipal& principal) {
  return Owner(context, principal);
}

bool AddonClient::ShouldUseSpareRenderProcessHost(
    BrowserContext* context,
    const GURL& site,
    std::optional<SpareProcessRefusedByEmbedderReason>& reason) {
  if (site.SchemeIs(extensions::kExtensionScheme)) {
    reason = SpareProcessRefusedByEmbedderReason::ExtensionProcess;
    return false;
  }
  return content::ContentBrowserClient::ShouldUseSpareRenderProcessHost(
      context, site, reason);
}

bool AddonClient::DoesSiteRequireDedicatedProcess(BrowserContext* context,
                                                  const GURL& site) {
  return site.SchemeIs(extensions::kExtensionScheme);
}

bool AddonClient::ShouldAllowCrossProcessSandboxedFrameForPrecursor(
    BrowserContext* context,
    const GURL& precursor,
    const GURL& url) {
  const Extension* addon = Owner(context, precursor);
  return !addon || url.IsAboutSrcdoc() || url.SchemeIs(url::kDataScheme) ||
         extensions::SandboxedPageInfo::IsSandboxedPage(addon, url.GetPath());
}

bool AddonClient::ShouldTreatAsFirstPartyWhenTopLevel(const url::Origin& top,
                                                      bool secure) {
  return secure && top.scheme() == extensions::kExtensionScheme;
}

void AddonClient::OverrideURLLoaderFactoryParams(
    BrowserContext* context,
    const url::Origin& origin,
    bool is_for_isolated_world,
    bool is_for_service_worker,
    network::mojom::URLLoaderFactoryParams* params) {
  if (Addons::Serves(context)) {
    extensions::URLLoaderFactoryManager::OverrideURLLoaderFactoryParams(
        context, origin, is_for_isolated_world, is_for_service_worker, params);
  }
}

AddonClient::LocalNetworkAccessRequestPolicyOverride
AddonClient::ShouldOverrideLocalNetworkAccessRequestPolicy(
    BrowserContext* context,
    const url::Origin& origin) {
  return Addons::Serves(context) &&
                 origin.scheme() == extensions::kExtensionScheme
             ? LocalNetworkAccessRequestPolicyOverride::kForceAllow
             : LocalNetworkAccessRequestPolicyOverride::kDefault;
}

network::mojom::IPAddressSpace AddonClient::DetermineAddressSpaceFromURL(
    const GURL& url) {
  return url.SchemeIs(extensions::kExtensionScheme)
             ? network::mojom::IPAddressSpace::kLoopback
             : network::mojom::IPAddressSpace::kUnknown;
}

bool AddonClient::CanCommitURL(content::RenderProcessHost* process,
                               const GURL& url) {
  if (!url.SchemeIs(extensions::kExtensionScheme)) {
    return true;
  }
  BrowserContext* context = process->GetBrowserContext();
  const Extension* addon = Owner(context, url);
  return addon &&
         (extensions::ProcessMap::Get(context)->Contains(addon->id(),
                                                         process->GetID()) ||
          extensions::SandboxedPageInfo::IsSandboxedPage(addon,
                                                         url.GetPath()));
}

bool AddonClient::IsSuitableHost(content::RenderProcessHost* process,
                                 const content::SecurityPrincipal& principal) {
  BrowserContext* context = process->GetBrowserContext();
  if (!Addons::Serves(context)) {
    return !principal.SchemeIs(extensions::kExtensionScheme);
  }
  const Extension* addon = Owner(context, principal);
  auto* map = extensions::ProcessMap::Get(context);
  return addon ? map->Contains(addon->id(), process->GetID())
               : !map->Contains(process->GetID());
}

bool AddonClient::ShouldEmbeddedFramesTryToReuseExistingProcess(
    content::RenderFrameHost* frame) {
  content::SiteInstance* site = frame->GetSiteInstance();
  return !Owner(site->GetBrowserContext(), site->GetSecurityPrincipal());
}

void AddonClient::SiteInstanceGotProcessAndSite(content::SiteInstance* site) {
  BrowserContext* context = site->GetBrowserContext();
  const Extension* addon = Owner(context, site->GetSecurityPrincipal());
  if (addon && !site->GetSecurityPrincipal().IsSandboxed()) {
    extensions::ProcessMap::Get(context)->Insert(
        addon->id(), site->GetProcess()->GetID());
  }
}

content::AllowServiceWorkerResult AddonClient::AllowServiceWorker(
    const GURL& scope,
    const net::SiteForCookies& site_for_cookies,
    const std::optional<url::Origin>& top,
    const blink::StorageKey& key,
    const GURL& script,
    BrowserContext* context) {
  if (!scope.SchemeIs(extensions::kExtensionScheme)) {
    return content::AllowServiceWorkerResult::Yes();
  }
  const Extension* addon = Owner(context, scope);
  const bool allowed =
      addon &&
      (scope != addon->url() || script.is_empty() ||
       !extensions::BackgroundInfo::IsServiceWorkerBased(addon) ||
       script ==
           extensions::BackgroundInfo::GetBackgroundServiceWorkerScriptURL(
               addon));
  return allowed ? content::AllowServiceWorkerResult::Yes()
                 : content::AllowServiceWorkerResult::No();
}

bool AddonClient::MayDeleteServiceWorkerRegistration(const GURL& scope,
                                                     BrowserContext* context) {
  const Extension* addon = Worker(context, scope);
  if (!addon) {
    return true;
  }
  const base::Version known =
      extensions::ServiceWorkerTaskQueue::Get(context)
          ->RetrieveRegisteredServiceWorkerVersion(addon->id());
  return !known.IsValid() || known != addon->version();
}

bool AddonClient::ShouldTryToUpdateServiceWorkerRegistration(
    const GURL& scope,
    BrowserContext* context) {
  return !Worker(context, scope);
}

void AddonClient::GetAdditionalAllowedSchemesForFileSystem(
    std::vector<std::string>* schemes) {
  schemes->push_back(extensions::kExtensionScheme);
}

void AddonClient::ExposeInterfacesToRenderer(
    service_manager::BinderRegistry* registry,
    blink::AssociatedInterfaceRegistry* associated,
    content::RenderProcessHost* process) {
  if (Addons::Serves(process->GetBrowserContext())) {
    associated->AddInterface<extensions::mojom::RendererHost>(
        base::BindRepeating(&extensions::RendererStartupHelper::BindForRenderer,
                            process->GetID()));
    associated->AddInterface<extensions::mojom::WebRequestHost>(
        base::BindRepeating(&extensions::WebRequestEventRouter::BindForRenderer,
                            process->GetID()));
  }
}

void AddonClient::RegisterAssociatedInterfaceBindersForServiceWorker(
    const content::ServiceWorkerVersionBaseInfo& worker,
    blink::AssociatedInterfaceRegistry& registry) {
  content::RenderProcessHost* process =
      content::RenderProcessHost::FromID(worker.process_id);
  if (!process || !Addons::Serves(process->GetBrowserContext())) {
    return;
  }
  registry.AddInterface<extensions::mojom::RendererHost>(base::BindRepeating(
      &extensions::RendererStartupHelper::BindForRenderer, worker.process_id));
  registry.AddInterface<extensions::mojom::ServiceWorkerHost>(
      base::BindRepeating(&extensions::ServiceWorkerHost::BindReceiver,
                          worker.process_id));
  registry.AddInterface<extensions::mojom::WebRequestHost>(base::BindRepeating(
      &extensions::WebRequestEventRouter::BindForRenderer, worker.process_id));
  registry.AddInterface<extensions::mojom::EventRouter>(base::BindRepeating(
      &extensions::EventRouter::BindForRenderer, worker.process_id));
}

mojo::PendingRemote<network::mojom::URLLoaderFactory>
AddonClient::CreateNonNetworkNavigationURLLoaderFactory(
    const std::string& scheme,
    content::FrameTreeNodeId frame) {
  content::WebContents* contents =
      content::WebContents::FromFrameTreeNodeId(frame);
  return scheme == extensions::kExtensionScheme && contents &&
                 Addons::Serves(contents->GetBrowserContext())
             ? extensions::CreateExtensionNavigationURLLoaderFactory(
                   contents->GetBrowserContext(), false)
             : mojo::PendingRemote<network::mojom::URLLoaderFactory>();
}

void AddonClient::RegisterNonNetworkWorkerMainResourceURLLoaderFactories(
    BrowserContext* context,
    const std::optional<url::Origin>& initiator,
    network::mojom::RequestDestination destination,
    NonNetworkURLLoaderFactoryMap* factories) {
  if (Addons::Serves(context)) {
    factories->emplace(
        extensions::kExtensionScheme,
        extensions::CreateExtensionWorkerMainResourceURLLoaderFactory(
            context, initiator));
  }
}

void AddonClient::RegisterNonNetworkServiceWorkerUpdateURLLoaderFactories(
    BrowserContext* context,
    NonNetworkURLLoaderFactoryMap* factories) {
  if (Addons::Serves(context)) {
    factories->emplace(
        extensions::kExtensionScheme,
        extensions::CreateExtensionServiceWorkerScriptURLLoaderFactory(
            context));
  }
}

void AddonClient::RegisterNonNetworkSubresourceURLLoaderFactories(
    int process,
    int frame,
    const std::optional<url::Origin>& initiator,
    NonNetworkURLLoaderFactoryMap* factories) {
  content::RenderProcessHost* host =
      content::RenderProcessHost::FromID(process);
  if (host && Addons::Serves(host->GetBrowserContext())) {
    factories->emplace(extensions::kExtensionScheme,
                       extensions::CreateExtensionURLLoaderFactory(
                           host->GetID(), frame));
  }
}

void AddonClient::Guard(content::NavigationThrottleRegistry& registry) {
  if (Addons::Serves(registry.GetNavigationHandle()
                         .GetWebContents()
                         ->GetBrowserContext())) {
    registry.AddThrottle(
        std::make_unique<extensions::ExtensionNavigationThrottle>(registry));
    content::NavigationHandle& handle = registry.GetNavigationHandle();
    if (Adding() && handle.IsInPrimaryMainFrame() &&
        handle.GetURL().SchemeIsHTTPOrHTTPS()) {
      registry.AddThrottle(std::make_unique<Patience>(registry));
    }
  }
}

void AddonClient::Bind(
    content::RenderFrameHost* frame,
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {
  if (const Extension* addon =
          Owner(frame->GetBrowserContext(),
                frame->GetSiteInstance()->GetSecurityPrincipal())) {
    g_broker->RegisterBrowserInterfaceBindersForFrame(map, frame, addon);
  }
}

void AddonClient::Bind(content::RenderFrameHost& frame,
                       blink::AssociatedInterfaceRegistry& registry) {
  if (!Addons::Serves(frame.GetBrowserContext())) {
    return;
  }
  const content::ChildProcessId process = frame.GetProcess()->GetID();
  registry.AddInterface<extensions::mojom::RendererHost>(base::BindRepeating(
      &extensions::RendererStartupHelper::BindForRenderer, process));
  registry.AddInterface<extensions::mojom::EventRouter>(base::BindRepeating(
      &extensions::EventRouter::BindForRenderer, process));
  registry.AddInterface<extensions::mojom::LocalFrameHost>(base::BindRepeating(
      [](content::RenderFrameHost* frame,
         mojo::PendingAssociatedReceiver<extensions::mojom::LocalFrameHost>
             receiver) {
        extensions::ExtensionWebContentsObserver::BindLocalFrameHost(
            std::move(receiver), frame);
      },
      &frame));
}

void AddonClient::Mark(content::RenderProcessHost* process,
                       base::CommandLine* line) {
  if (!process || !Addons::Serves(process->GetBrowserContext())) {
    return;
  }
  line->AppendSwitch(kAddons);
  if (extensions::ProcessMap::Get(process->GetBrowserContext())
          ->Contains(process->GetID())) {
    line->AppendSwitch(extensions::switches::kExtensionProcess);
  }
}

void AddSchemes(content::ContentClient::Schemes* schemes) {
  schemes->standard_schemes.push_back(extensions::kExtensionScheme);
  schemes->extension_schemes.push_back(extensions::kExtensionScheme);
  schemes->code_cache_schemes.push_back(extensions::kExtensionScheme);
  schemes->savable_schemes.push_back(extensions::kExtensionScheme);
  schemes->secure_schemes.push_back(extensions::kExtensionScheme);
  schemes->service_worker_schemes.push_back(extensions::kExtensionScheme);
  schemes->cors_enabled_schemes.push_back(extensions::kExtensionScheme);
  schemes->csp_bypassing_schemes.push_back(extensions::kExtensionScheme);
}

}

void EngineAddAddon(EngineText folder, void* context, EngineAddonDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Addons::Add(
      engine::Client::Get()->profile(false),
      base::FilePath(engine::View(folder)),
      base::BindOnce(
          [](void* context, EngineAddonDone done, const std::string& id,
             const std::string& problem) {
            done(context, engine::Text(id), engine::Text(problem));
          },
          base::Unretained(context), base::Unretained(done)));
}

bool EngineDropAddon(EngineText id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Addons::Drop(engine::Client::Get()->profile(false),
                              std::string(engine::View(id)));
}

bool EngineAddonOff(EngineText id, EngineText sites) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Addons::KeepOff(engine::Client::Get()->profile(false),
                                 std::string(engine::View(id)),
                                 engine::View(sites));
}

bool EngineAddonNeeds(EngineText id, EngineText words) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Addons::Needs(std::string(engine::View(id)),
                               engine::View(words));
}

bool EngineAddonWaits(EngineText id, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Addons::Waits(engine::Client::Get()->profile(false),
                               std::string(engine::View(id)), on);
}

bool EngineRestAddon(EngineText id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Addons::Rest(engine::Client::Get()->profile(false),
                              std::string(engine::View(id)));
}
