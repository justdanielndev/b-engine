#include "engine/client.h"

#include <map>
#include <ranges>
#include <utility>

#include "base/barrier_closure.h"
#include "base/command_line.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/functional/function_ref.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/run_loop.h"
#include "base/strings/string_split.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_utils.h"
#include "components/embedder_support/user_agent_utils.h"
#include "components/os_crypt/async/browser/keychain_key_provider.h"
#include "components/os_crypt/async/common/algorithm.mojom.h"
#include "content/public/browser/clipboard_types.h"
#include "content/public/browser/browser_main_parts.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/client_certificate_delegate.h"
#include "content/public/browser/devtools_manager_delegate.h"
#include "content/public/browser/generated_code_cache_settings.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/permission_controller.h"
#include "content/public/browser/permission_descriptor_util.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/service_worker_version_base_info.h"
#include "content/public/browser/dom_storage_context.h"
#include "content/public/browser/session_storage_namespace_handle.h"
#include "content/public/browser/spare_render_process_host_manager.h"
#include "content/public/browser/ssl_status.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/network_quality_observer_factory.h"
#include "content/public/browser/network_service_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_view_delegate.h"
#include "content/public/browser/webid/identity_request_dialog_controller.h"
#include "content/public/browser/overlay_window.h"
#include "content/public/common/content_switches.h"
#include "content/public/common/result_codes.h"
#include "engine/copied.h"
#include "engine/accounts.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/ahead.h"
#include "engine/alike.h"
#include "engine/away.h"
#include "engine/badge.h"
#include "engine/chip.h"
#include "engine/danger.h"
#include "engine/devices.h"
#include "engine/edits.h"
#include "engine/fence.h"
#include "engine/fields.h"
#include "engine/files.h"
#include "engine/fonts.h"
#include "engine/fresh.h"
#include "engine/floating.h"
#include "engine/held.h"
#include "engine/host.h"
#include "engine/keys.h"
#include "engine/listen.h"
#include "engine/media.h"
#include "engine/models.h"
#include "engine/own.h"
#include "engine/pane.h"
#include "engine/passkey.h"
#include "engine/print.h"
#include "engine/profile.h"
#include "engine/pulse.h"
#include "engine/pick_host.h"
#include "engine/ways.h"
#include "engine/ways.mojom.h"
#include "engine/rest.h"
#include "engine/roads.h"
#include "engine/room.h"
#include "engine/salts.h"
#include "engine/sealed.h"
#include "engine/seen.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"
#include "net/proxy_resolution/proxy_config.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "engine/route.h"
#include "engine/safety.h"
#include "engine/saver.h"
#include "engine/screens.h"
#include "engine/secure.h"
#include "engine/serve.h"
#include "engine/share.h"
#include "engine/speller.h"
#include "engine/squeeze.h"
#include "engine/tab.h"
#include "engine/tidy.h"
#include "engine/tools.h"
#include "engine/trust.h"
#include "extensions/common/constants.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/generic_pending_receiver.h"
#include "mojo/public/cpp/bindings/remote_set.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/auth.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/schemeful_site.h"
#include "net/base/url_util.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/internal/trust_store_chrome.h"
#include "net/cert/x509_util.h"
#include "net/http/http_util.h"
#include "net/proxy_resolution/proxy_config_service.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "net/ssl/client_cert_store.h"
#include "net/ssl/ssl_cert_request_info.h"
#include "net/ssl/ssl_info.h"
#include "services/device/public/cpp/geolocation/geolocation_system_permission_manager.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/ssl_config.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/common/peerconnection/webrtc_ip_handling_policy.h"
#include "third_party/blink/public/common/renderer_preferences/renderer_preferences.h"
#include "third_party/blink/public/common/user_agent/user_agent_metadata.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "third_party/blink/public/mojom/persistent_renderer_prefs.mojom.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/native_theme/native_theme.h"
#include "url/url_constants.h"

#if BUILDFLAG(IS_MAC)
#include "base/mac/mac_util.h"
#endif

namespace content {
void WhenKept(StoragePartition* partition, base::OnceClosure done);
}

namespace engine {
namespace {

base::FilePath Web() {
  return Folder().Append("Web");
}

constexpr base::TimeDelta kEnding = base::Seconds(1);
constexpr char kForgets[] = "Forgets";

Client* g_client = nullptr;

base::OnceClosure& Quit() {
  static base::NoDestructor<base::OnceClosure> quit;
  return *quit;
}

class SignIn : public content::LoginDelegate {
 public:
  SignIn(EngineTab tab,
         const net::AuthChallengeInfo& challenge,
         LoginAuthRequiredCallback callback,
         base::OnceCallback<bool(Addons::Offer)> addons)
      : tab_(tab), challenge_(challenge), callback_(std::move(callback)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&SignIn::Start, weak_.GetWeakPtr(),
                                  std::move(addons)));
  }

 private:
  void Start(base::OnceCallback<bool(Addons::Offer)> addons) {
    if (!std::move(addons).Run(
            base::BindOnce(&SignIn::Offered, weak_.GetWeakPtr()))) {
      Ask(tab_, EngineAskSignIn, challenge_.challenger.Serialize(),
          challenge_.realm,
          base::BindOnce(&SignIn::Done, weak_.GetWeakPtr()));
    }
  }

  void Offered(const std::optional<net::AuthCredentials>& credentials,
               bool cancel) {
    if (credentials || cancel) {
      std::move(callback_).Run(credentials);
    } else {
      Start(base::BindOnce([](Addons::Offer) { return false; }));
    }
  }

  void Done(bool yes, const std::string& text) {
    const size_t end = text.find('\0');
    std::optional<net::AuthCredentials> answer;
    if (yes && end != std::string::npos) {
      answer.emplace(base::UTF8ToUTF16(text.substr(0, end)),
                     base::UTF8ToUTF16(text.substr(end + 1)));
    }
    std::move(callback_).Run(answer);
  }

  const EngineTab tab_;
  const net::AuthChallengeInfo challenge_;
  LoginAuthRequiredCallback callback_;
  base::WeakPtrFactory<SignIn> weak_{this};
};

class ProxyLogin : public content::LoginDelegate {
 public:
  explicit ProxyLogin(LoginAuthRequiredCallback callback)
      : callback_(std::move(callback)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&ProxyLogin::Give, weak_.GetWeakPtr()));
  }

 private:
  void Give() { std::move(callback_).Run(Routes::Get().Login()); }

  LoginAuthRequiredCallback callback_;
  base::WeakPtrFactory<ProxyLogin> weak_{this};
};

class GivenKey : public os_crypt_async::KeyProvider {
 private:
  void GetKey(KeyCallback callback) override {
    std::move(callback).Run(
        "given", os_crypt_async::Encryptor::Key(
                     FileKey(), os_crypt_async::mojom::Algorithm::kAES256GCM));
  }

  bool UseForEncryption() override { return true; }
};

class Parts : public content::BrowserMainParts {
 public:
  int PostCreateThreads() override {
    MakeRoom();
    SealDisk();
    SqueezeCode();
    Client::Get()->Start();
    return content::RESULT_CODE_NORMAL_EXIT;
  }

  void WillRunMainMessageLoop(std::unique_ptr<base::RunLoop>& loop) override {
    Quit() = loop->QuitClosure();
    WatchRoom();
    Host().ready();
    Client::Get()->Ready();
    Client::Get()->WatchLine();
    Fresh::Get().Start();
  }

  void PostMainMessageLoopRun() override {
    LeaveRoom();
    Fresh::Get().Stop();
    Tab::CloseAll();
    Client::Get()->Stop();
  }
};

class Wrapping : public blink::mojom::PersistentRendererPrefsService {
 private:
  void SetViewSourceLineWrapping(bool on) override {}
};

void BindWrapping(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::PersistentRendererPrefsService>
        receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<Wrapping>(),
                              std::move(receiver));
}

std::string DomainOf(const GURL& url) {
  const std::string domain =
      net::registry_controlled_domains::GetDomainAndRegistry(
          url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return domain.empty() ? url.GetHost() : domain;
}

ContentSettingsForOneType Allowed(const std::set<GURL>& sites) {
  ContentSettingsForOneType list;
  for (const GURL& site : sites) {
    list.emplace_back(
        ContentSettingsPattern::Wildcard(),
        ContentSettingsPattern::FromURL(site),
        content_settings::ContentSettingToValue(CONTENT_SETTING_ALLOW),
        content_settings::ProviderType::kNone, false);
  }
  return list;
}

constexpr SkColor kRing = SkColorSetRGB(0x00, 0x5f, 0xcc);
constexpr SkColor kDarkRing = SkColorSetRGB(0x10, 0x10, 0x10);

network::mojom::SSLConfigPtr Greeting() {
  static const base::NoDestructor<std::vector<uint8_t>> roots(
      net::x509_util::EncodeTlsRequestedTrustAnchorIDList(
          net::TrustStoreChrome::GetTrustAnchorIDsFromCompiledInRootStore()));
  auto config = network::mojom::SSLConfig::New();
  config->trust_anchor_ids = *roots;
  return config;
}

std::string NameOf(content::BrowserContext* context,
                   content::StoragePartition* partition) {
  return base::StrCat(
      {context->UniqueId(), " ", partition->GetConfig().partition_name()});
}

void ForEachCookies(
    content::BrowserContext* context,
    base::FunctionRef<void(network::mojom::CookieManager*)> act) {
  context->ForEachLoadedStoragePartition(
      [&](content::StoragePartition* partition) {
        act(partition->GetCookieManagerForBrowserProcess());
      });
}

}

class Proxy : public net::ProxyConfigService::Observer {
 public:
  Proxy()
      : service_(net::ProxyConfigService::CreateSystemProxyConfigService(
            base::SequencedTaskRunner::GetCurrentDefault())) {
    service_->AddObserver(this);
  }

  ~Proxy() override { service_->RemoveObserver(this); }

  void Add(network::mojom::NetworkContextParams* params) {
    mojo::PendingRemote<network::mojom::ProxyConfigClient> client;
    params->proxy_config_client_receiver =
        client.InitWithNewPipeAndPassReceiver();
    clients_.Add(std::move(client));
    net::ProxyConfigWithAnnotation config;
    if (service_->GetLatestProxyConfig(&config) !=
        net::ProxyConfigService::CONFIG_PENDING) {
      params->initial_proxy_config = config;
    }
  }

 private:
  void OnProxyConfigChanged(
      const net::ProxyConfigWithAnnotation& config,
      net::ProxyConfigService::ConfigAvailability availability) override {
    if (availability == net::ProxyConfigService::CONFIG_PENDING) {
      return;
    }
    for (auto& client : clients_) {
      client->OnProxyConfigUpdated(
          availability == net::ProxyConfigService::CONFIG_VALID
              ? config
              : net::ProxyConfigWithAnnotation::CreateDirect());
    }
  }

  std::unique_ptr<net::ProxyConfigService> service_;
  mojo::RemoteSet<network::mojom::ProxyConfigClient> clients_;
};

Client* Client::Get() {
  return g_client;
}

Client::Client() {
  g_client = this;
}

Client::~Client() {
  g_client = nullptr;
}

void Client::Start() {
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::GetDeletePathRecursivelyCallback(Folder().Append("Shared")));
  base::CreateDirectory(Web());
  base::SetPosixFilePermissions(Folder(), 0700);
  keep_session_ = !base::PathExists(Folder().Append(kForgets));
  std::vector<std::pair<os_crypt_async::OSCryptAsync::Precedence,
                        std::unique_ptr<os_crypt_async::KeyProvider>>>
      keys;
  if (FileKey().empty()) {
    keys.emplace_back(0,
                      std::make_unique<os_crypt_async::KeychainKeyProvider>());
  } else {
    keys.emplace_back(0, std::make_unique<GivenKey>());
  }
  crypt_ = std::make_unique<os_crypt_async::OSCryptAsync>(std::move(keys));
  location_ = MakeLocation();
  proxy_ = std::make_unique<Proxy>();
  SetUpCertificates();
  OpenRoads();
  Addons::SetUp();
  SetUpOwn();
  SetUpMedia();
}

void Client::Sweep(std::string_view kept) {
  if (!normal_) {
    return;
  }
  auto held = std::make_unique<
      std::vector<scoped_refptr<content::SessionStorageNamespaceHandle>>>();
  const std::vector<std::string> names =
      base::SplitString(kept, " \n", base::TRIM_WHITESPACE,
                        base::SPLIT_WANT_NONEMPTY);
  SweepRests(names);
  normal_->ForEachLoadedStoragePartition(
      [&](content::StoragePartition* partition) {
        content::DOMStorageContext* storage =
            partition->GetDOMStorageContext();
        for (const std::string& name : names) {
          if (IsMemory(name)) {
            held->push_back(storage->RecreateSessionStorage(name));
            held->back()->SetShouldPersist(true);
          }
        }
        storage->StartScavengingUnusedSessionStorage();
      });
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::DoNothingWithBoundArgs(std::move(held)),
      base::Minutes(1));
}

void Client::EndPrivate() {
  if (private_ && !Tab::Uses(private_.get())) {
    ended_.push_back(std::move(private_));
  }
  std::erase_if(ended_, [](const std::unique_ptr<Profile>& profile) {
    if (profile->GetDownloadManager()->InProgressCount()) {
      return false;
    }
    Downloads::Leave(profile.get());
    profile->NotifyWillBeDestroyed();
    for (auto host = content::RenderProcessHost::AllHostsIterator();
         !host.IsAtEnd(); host.Advance()) {
      if (host.GetCurrentValue()->GetBrowserContext() == profile.get()) {
        return false;
      }
    }
    return true;
  });
  if (!ended_.empty()) {
    ending_.Start(FROM_HERE, kEnding, this, &Client::EndPrivate);
  }
}

void Client::Stop() {
  line_teller_.reset();
  KeepRoads();
  ending_.Stop();
  Chip::Get().Stop();
  Addons::TearDown();
  ended_.clear();
  private_.reset();
  normal_.reset();
  line_.reset();
  encryptors_.Clear();
  proxy_.reset();
  crypt_.reset();
}

content::BrowserContext* Client::profile(bool secret) {
  if (!crypt_) {
    return nullptr;
  }
  std::unique_ptr<Profile>& profile = secret ? private_ : normal_;
  if (!profile) {
    profile = std::make_unique<Profile>(secret);
  }
  return profile.get();
}

void Client::Unlock(
    base::OnceCallback<void(scoped_refptr<os_crypt_async::Encryptor>)>
        callback) {
  if (crypt_) {
    crypt_->GetInstance(std::move(callback));
  } else {
    std::move(callback).Run(nullptr);
  }
}

std::unique_ptr<content::BrowserMainParts> Client::CreateBrowserMainParts(
    bool is_integration_test) {
  return std::make_unique<Parts>();
}

std::string Client::GetUserAgent() {
  return embedder_support::GetUserAgent();
}

blink::UserAgentMetadata Client::GetUserAgentMetadata() {
  return embedder_support::GetUserAgentMetadata();
}

std::string Client::GetAcceptLangs(content::BrowserContext* context) {
  const std::string_view all = Languages();
  const size_t first = all.find(',');
  return context->IsOffTheRecord() && first != std::string_view::npos
             ? net::HttpUtil::ExpandLanguageList(all.substr(0, first))
             : std::string(all);
}

void Client::Dress(content::BrowserContext* context,
                   blink::RendererPreferences* preferences) {
  preferences->accept_languages = GetAcceptLangs(context);
  preferences->focus_ring_color = BUILDFLAG(IS_MAC) ? kRing : kDarkRing;
  preferences->caret_blink_interval =
      ui::NativeTheme::GetInstanceForNativeUi()->caret_blink_interval();
  preferences->is_global_privacy_control_setting_enabled =
      do_not_sell_ || context->IsOffTheRecord();
}

std::string Client::GetDefaultDownloadName() {
  return "download";
}

bool Client::IsHandledURL(const GURL& url) {
  return url.is_valid() &&
         (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsWSOrWSS() ||
          url.SchemeIsBlob() || url.SchemeIs(url::kDataScheme) ||
          url.SchemeIs(kAddonScheme));
}

bool Client::ShouldEnableStrictSiteIsolation() {
  return true;
}

bool Client::IsJitDisabledForSite(content::BrowserContext* context,
                                  const GURL& site) {
  return careful_ || std::ranges::contains(std::views::values(careful_sites_),
                                           DomainOf(site));
}

download::QuarantineConnectionCallback
Client::GetQuarantineConnectionCallback() {
  return MarkFiles();
}

bool Client::IsClipboardPasteAllowed(content::RenderFrameHost* frame) {
  content::WebContents* contents =
      content::WebContents::FromRenderFrameHost(frame);
  if (contents->HasRecentInteraction() || MayPaste(frame)) {
    return true;
  }
  return frame->IsFocused() &&
         frame->GetBrowserContext()
                 ->GetPermissionController()
                 ->GetPermissionStatusForCurrentDocument(
                     content::PermissionDescriptorUtil::
                         CreatePermissionDescriptorForPermissionType(
                             blink::PermissionType::CLIPBOARD_READ_WRITE),
                     frame) == blink::mojom::PermissionStatus::GRANTED;
}

bool Client::ShouldPreconnectNavigation(content::RenderFrameHost* frame) {
  if (Tools::Around(content::WebContents::FromRenderFrameHost(frame))) {
    return false;
  }
  return AheadAllowed() && !MayBlock(frame);
}

void Client::GetMediaDeviceIDSalt(
    content::RenderFrameHost* frame,
    const net::SiteForCookies& site,
    const blink::StorageKey& key,
    base::OnceCallback<void(bool, const std::string&)> done) {
  content::BrowserContext* context = frame->GetBrowserContext();
  if (context->IsOffTheRecord() || !Seals()) {
    std::move(done).Run(false, context->UniqueId());
    return;
  }
  SaltFor(frame->GetStoragePartition()->GetConfig().partition_name(),
          frame->GetStorageKey(), base::BindOnce(std::move(done), true));
}

void Client::UpdateRendererPreferencesForWorker(
    content::BrowserContext* context,
    blink::RendererPreferences* preferences) {
  Dress(context, preferences);
  if (context->IsOffTheRecord()) {
    preferences->webrtc_ip_handling_policy =
        blink::mojom::WebRtcIpHandlingPolicy::kDefaultPublicInterfaceOnly;
  }
}

bool Client::AreV8OptimizationsEnabledForSite(
    content::BrowserContext* context,
    const std::optional<base::SafeRef<content::ProcessSelectionUserData>>& data,
    const GURL& site) {
  if (!strangers_ || site.is_empty() || IsOwn(site) ||
      (!site.SchemeIsHTTPOrHTTPS() && !site.SchemeIs(url::kDataScheme))) {
    return true;
  }
  return known_.contains(DomainOf(site));
}

content::GeneratedCodeCacheSettings Client::GetGeneratedCodeCacheSettings(
    content::BrowserContext* context) {
  const base::FilePath path = context->GetPath();
  return content::GeneratedCodeCacheSettings(
      !context->IsOffTheRecord(), RoomForCode(), Seals() ? path.Append("Code") : path);
}

void Client::ConfigureNetworkContextParams(
    content::BrowserContext* context,
    bool in_memory,
    const base::FilePath& relative_partition_path,
    network::mojom::NetworkContextParams* params,
    cert_verifier::mojom::CertVerifierCreationParams* cert_params) {
  params->user_agent = GetUserAgent();
  params->accept_language =
      net::HttpUtil::GenerateAcceptLanguageHeader(GetAcceptLangs(context));
  params->initial_ssl_config = Greeting();
  params->enable_zstd = true;
  params->enforce_chrome_ct_policy = true;
  params->cookie_manager_params = network::mojom::CookieManagerParams::New();
  params->cookie_manager_params->block_third_party_cookies =
      block_cookies_ || context->IsOffTheRecord() ||
      !AddonsAllow(kOthersCookies);
  params->cookie_manager_params
      ->content_settings[ContentSettingsType::COOKIES] =
      Allowed(cookie_sites_);
  if (IsPanePartition(relative_partition_path)) {
    net::ProxyConfig nowhere;
    nowhere.proxy_rules().ParseFromString("socks5://127.0.0.1:1");
    nowhere.proxy_rules().bypass_rules.ParseFromString("<-loopback>");
    params->initial_proxy_config = net::ProxyConfigWithAnnotation(
        nowhere, MISSING_TRAFFIC_ANNOTATION);
    return;
  }
  proxy_->Add(params);
  Routes::Get().Add(params, context->IsOffTheRecord());
  params->split_auth_cache_by_network_anonymization_key = true;
  params->acam_preflight_spec_conformant = true;
  if (in_memory || context->IsOffTheRecord()) {
    return;
  }
  const base::FilePath path = Web().Append(relative_partition_path);
  params->file_paths = network::mojom::NetworkContextFilePaths::New();
  params->file_paths->data_directory = path.Append("Network");
  params->http_cache_max_size = RoomForWeb();
  params->file_paths->http_cache_directory =
      path.Append(Seals() ? "Sealed" : "Cache");
  if (Seals()) {
    params->enable_encrypted_http_cache = true;
    params->encryption_provider = SealCache();
  }
  params->file_paths->cookie_database_name = base::FilePath("Cookies");
  if (Seals()) {
    for (const char* name : {"Reports", "Reports-journal", "Servers"}) {
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
          base::GetDeleteFileCallback(
              path.Append("Network").Append(name)));
    }
  } else {
    params->file_paths->reporting_and_nel_store_database_name =
        base::FilePath("Reports");
    params->file_paths->http_server_properties_file_name =
        base::FilePath("Servers");
  }
  params->file_paths->transport_security_persister_file_name =
      base::FilePath("Security");
  params->enable_encrypted_cookies = true;
  params->persist_session_cookies = keep_session_;
  params->restore_old_session_cookies = keep_session_;
  encryptors_.Add(
      this, params->cookie_encryption_provider.InitWithNewPipeAndPassReceiver());
}

std::vector<base::FilePath> Client::GetNetworkContextsParentDirectory() {
  return {Web()};
}

base::FilePath Client::GetSandboxedStorageServiceDataDirectory() {
  return Folder();
}

base::FilePath Client::GetShaderDiskCacheDirectory() {
  return Folder().Append("Graphics").Append("Pages");
}

base::FilePath Client::GetGrShaderDiskCacheDirectory() {
  return Folder().Append("Graphics").Append("Skia");
}

base::FilePath Client::GetGraphiteDawnDiskCacheDirectory() {
  return Folder().Append("Graphics").Append("Dawn");
}

base::FilePath Client::GetGPUPersistentCacheDirectory() {
  return Folder().Append("Graphics").Append("Kept");
}

bool Client::HandleExternalProtocol(
    const GURL& url,
    base::RepeatingCallback<content::WebContents*()> contents,
    content::FrameTreeNodeId frame,
    content::NavigationUIData* data,
    bool is_primary_main_frame,
    bool is_in_fenced_frame_tree,
    network::mojom::WebSandboxFlags sandbox_flags,
    ui::PageTransition transition,
    bool clicked,
    const std::optional<url::Origin>& origin,
    content::RenderFrameHost* document,
    const net::IsolationInfo& isolation,
    mojo::PendingRemote<network::mojom::URLLoaderFactory>* factory) {
  EngineTab tab = Tab::IdOf(contents.Run());
  using Flags = network::mojom::WebSandboxFlags;
  const auto shut = [&](Flags flag) {
    return (static_cast<int32_t>(sandbox_flags) &
            static_cast<int32_t>(flag)) != 0;
  };
  const bool boxed =
      !is_primary_main_frame && shut(Flags::kPopups) &&
      shut(Flags::kTopNavigation) &&
      shut(Flags::kTopNavigationToCustomProtocols) &&
      shut(Flags::kTopNavigationByUserActivation);
  if (tab && clicked && !is_in_fenced_frame_tree && !boxed) {
    Ask(tab, EngineAskApp, origin ? origin->Serialize() : std::string(),
        url.spec(), base::DoNothing());
  }
  return true;
}

bool Client::MayOpen(const url::Origin& source) const {
  for (std::string_view host = source.host(); !host.empty();) {
    if (popup_sites_.contains(host)) {
      return true;
    }
    const size_t dot = host.find('.');
    host = dot == std::string_view::npos ? std::string_view()
                                         : host.substr(dot + 1);
  }
  return false;
}

bool Client::CanCreateWindow(content::RenderFrameHost* opener,
                             const GURL& opener_url,
                             const GURL& opener_top_level_frame_url,
                             const url::Origin& source,
                             content::mojom::WindowContainerType container,
                             const GURL& target,
                             const content::Referrer& referrer,
                             const std::string& name,
                             WindowOpenDisposition disposition,
                             const blink::mojom::WindowFeatures& features,
                             bool clicked,
                             bool opener_suppressed,
                             bool* no_javascript_access) {
  *no_javascript_access = false;
  if (clicked) {
    return true;
  }
  if (MayOpen(source)) {
    return true;
  }
  if (Tab* tab =
          Tab::Find(Tab::IdOf(content::WebContents::FromRenderFrameHost(
              opener)))) {
    tab->PopupBlocked(target);
  }
  return false;
}

void Client::OpenURL(
    content::SiteInstance* site,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::WebContents*)> callback) {
  content::BrowserContext* context = site->GetBrowserContext();
  const EngineTab id =
      Tab::OpenIn(context->GetStoragePartition(site)->GetConfig(), context);
  const EngineOpening how = {EngineInFront, true, 0, 0, 0, 0};
  Tab* tab = Host().opened(0, id, &how) ? Tab::Find(id) : nullptr;
  if (!tab || !tab->Load(params.url.spec())) {
    Tab::Close(id);
    std::move(callback).Run(nullptr);
    return;
  }
  std::move(callback).Run(tab->web_contents());
}

bool Client::HasErrorPage(int status) {
  return status >= 400 && status < 600;
}

bool Client::IsSecurityLevelAcceptableForWebAuthn(
    content::RenderFrameHost* frame,
    const url::Origin& caller) {
  content::NavigationEntry* entry =
      content::WebContents::FromRenderFrameHost(frame)
          ->GetController()
          .GetLastCommittedEntry();
  return !entry || net::IsLocalhost(entry->GetURL()) ||
         !net::IsCertStatusError(entry->GetSSL().cert_status);
}

#if BUILDFLAG(IS_MAC)
void Client::ShowCaptionSettings(content::RenderFrameHost* frame) {
  base::mac::OpenSystemSettingsPane(
      base::mac::SystemSettingsPane::kAccessibility_Captions);
}
#endif

void Client::AllowCertificateError(
    content::WebContents* contents,
    int error,
    const net::SSLInfo& info,
    const GURL& url,
    bool is_primary_main_frame,
    bool strict,
    base::OnceCallback<void(content::CertificateRequestResultType)> callback) {
  if (!is_primary_main_frame || strict || Upgrading(contents)) {
    std::move(callback).Run(content::CERTIFICATE_REQUEST_RESULT_TYPE_DENY);
    return;
  }
  if (Routes::Get().Doubts(contents, url)) {
    std::move(callback).Run(content::CERTIFICATE_REQUEST_RESULT_TYPE_DENY);
    return;
  }
  AskTrust(contents, error, info, url, std::move(callback));
}

base::OnceClosure Client::SelectClientCertificate(
    content::BrowserContext* context,
    content::ChildProcessId process,
    content::WebContents* contents,
    net::SSLCertRequestInfo* wanted,
    net::ClientCertIdentityList found,
    std::unique_ptr<content::ClientCertificateDelegate> delegate) {
  StopClock(Tab::IdOf(contents), wanted->host_and_port.host());
  return AskIdentity(contents, *wanted, std::move(found), std::move(delegate));
}

std::unique_ptr<net::ClientCertStore> Client::CreateClientCertStore(
    content::BrowserContext* context) {
  return MakeIdentities();
}

void Client::CreateThrottlesForNavigation(
    content::NavigationThrottleRegistry& registry) {
  Guard(registry);
  if (tidy_links_) {
    KeepTidy(registry);
  }
  KeepPane(registry);
  FenceFrames(registry);
  WatchDanger(registry);
  WatchAway(registry);
  WatchAlike(registry);
  WatchNames(registry);
  WatchNavigation(registry);
}

std::vector<std::unique_ptr<blink::URLLoaderThrottle>>
Client::CreateURLLoaderThrottles(
    const network::ResourceRequest& request,
    content::BrowserContext* context,
    const base::RepeatingCallback<content::WebContents*()>& contents,
    content::NavigationUIData* data,
    content::FrameTreeNodeId frame,
    std::optional<int64_t> navigation) {
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> list;
  Tab* tab = request.is_outermost_main_frame
                 ? Tab::Find(Tab::IdOf(contents.Run()))
                 : nullptr;
  if (auto only = tab ? tab->KeptOnly() : nullptr) {
    list.push_back(std::move(only));
  } else if (tab && AnewRest(tab->web_contents())) {
    list.push_back(NotSeen());
  }
  return list;
}

std::vector<std::unique_ptr<content::URLLoaderRequestInterceptor>>
Client::WillCreateURLLoaderRequestInterceptors(
    content::NavigationUIData* data,
    content::FrameTreeNodeId frame,
    int64_t navigation,
    bool keep_plain,
    scoped_refptr<base::SequencedTaskRunner> runner) {
  std::vector<std::unique_ptr<content::URLLoaderRequestInterceptor>> list;
  if (auto answer = AnswerPane(frame)) {
    list.push_back(std::move(answer));
    return list;
  }
  if (auto rest = AnswerRest(
          content::WebContents::FromFrameTreeNodeId(frame))) {
    list.push_back(std::move(rest));
  }
  if (!keep_plain) {
    list.push_back(Upgrade(navigation));
  }
  return list;
}

std::unique_ptr<content::LoginDelegate> Client::CreateLoginDelegate(
    const net::AuthChallengeInfo& challenge,
    content::WebContents* contents,
    content::BrowserContext* context,
    const content::GlobalRequestID& request,
    bool is_primary_main_frame,
    bool is_navigation,
    const GURL& url,
    scoped_refptr<net::HttpResponseHeaders> headers,
    bool first,
    bool quiet,
    content::GuestPageHolder* guest,
    content::LoginDelegate::LoginAuthRequiredCallback callback) {
  if (Routes::Get().Owns(challenge)) {
    return first ? std::make_unique<ProxyLogin>(std::move(callback)) : nullptr;
  }
  EngineTab tab = Tab::IdOf(contents);
  if (quiet || !tab ||
      (!is_primary_main_frame &&
       !contents->GetPrimaryMainFrame()
            ->GetLastCommittedOrigin()
            .IsSameOriginWith(url))) {
    return nullptr;
  }
  if (is_primary_main_frame && is_navigation) {
    StopClock(tab, url.host());
  }
  return std::make_unique<SignIn>(
      tab, challenge, std::move(callback),
      base::BindOnce(&Addons::Answer, base::Unretained(context), challenge,
                     headers, request, is_navigation));
}

std::unique_ptr<content::AuthenticatorRequestClientDelegate>
Client::GetWebAuthenticationRequestDelegate(content::RenderFrameHost* frame) {
  return Passkey::For(frame);
}

content::WebAuthenticationDelegate* Client::GetWebAuthenticationDelegate() {
  static base::NoDestructor<Passkeys> passkeys;
  return passkeys.get();
}

void Client::IsClipboardCopyAllowedByPolicy(
    const content::ClipboardEndpoint& source,
    const ui::ClipboardMetadata& metadata,
    const content::ClipboardPasteData& data,
    IsClipboardCopyAllowedCallback callback) {
  LookAtCopy(source, data);
  std::move(callback).Run(metadata.format_type, data, std::nullopt);
}

void Client::OverrideWebPreferences(content::WebContents* contents,
                                    content::SiteInstance& site,
                                    blink::web_pref::WebPreferences* prefs) {
  prefs->preferred_color_scheme =
      ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme() ==
              ui::NativeTheme::PreferredColorScheme::kDark
          ? blink::mojom::PreferredColorScheme::kDark
          : blink::mojom::PreferredColorScheme::kLight;
  const Tools* tools = Tools::Around(contents);
  if (tools) {
    prefs->preferred_color_scheme =
        tools->dark() ? blink::mojom::PreferredColorScheme::kDark
                      : blink::mojom::PreferredColorScheme::kLight;
  }
  prefs->force_dark_mode_enabled =
      !tools && dark_pages_ && prefs->preferred_color_scheme ==
                         blink::mojom::PreferredColorScheme::kDark;
  if (no_autoplay_) {
    prefs->autoplay_policy =
        blink::mojom::AutoplayPolicy::kUserGestureRequired;
  }
  prefs->prefers_reduced_motion |= still_;
  if (Addons::Serves(contents->GetBrowserContext())) {
    prefs->hyperlink_auditing_enabled = AddonsAllow(kTellsClicks);
  }
  SetFonts(prefs);
}

void Client::WillCreateURLLoaderFactory(
    content::BrowserContext* context,
    content::RenderFrameHost* frame,
    int process,
    URLLoaderFactoryType type,
    const url::Origin& initiator,
    const net::IsolationInfo& isolation,
    std::optional<int64_t> navigation,
    ukm::SourceIdObj source,
    network::URLLoaderFactoryBuilder& builder,
    mojo::PendingRemote<network::mojom::TrustedURLLoaderHeaderClient>* headers,
    bool* bypass_redirect_checks,
    bool* disable_secure_dns,
    network::mojom::URLLoaderFactoryOverridePtr* factory_override,
    scoped_refptr<base::SequencedTaskRunner> runner,
    bool for_network_service) {
  if (frame &&
      Tools::Around(content::WebContents::FromRenderFrameHost(frame))) {
    ServeTools(builder);
    return;
  }
  if (initiator.scheme() == extensions::kExtensionScheme &&
      type != URLLoaderFactoryType::kNavigation) {
    FenceIn(initiator, builder);
  }
  PassOn(context, frame, process, type, initiator, navigation, source, builder,
         headers, bypass_redirect_checks, runner);
  if (context->IsOffTheRecord() ||
      (type != URLLoaderFactoryType::kDocumentSubResource &&
       type != URLLoaderFactoryType::kWorkerSubResource &&
       type != URLLoaderFactoryType::kServiceWorkerSubResource)) {
    return;
  }
  Intercept(frame ? Tab::IdOf(content::WebContents::FromRenderFrameHost(frame))
                  : 0,
            initiator, builder);
}

std::unique_ptr<ui::SelectFilePolicy> Client::CreateSelectFilePolicy(
    content::WebContents* contents) {
  return PickerFor(contents);
}

void Client::BindAIManager(
    content::BrowserContext* context,
    base::SupportsUserData* whose,
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::AIManager> receiver) {
  LackModels(std::move(receiver));
}

void Client::BindTranslationManager(
    content::RenderProcessHost* process,
    content::BrowserContext* context,
    base::SupportsUserData* whose,
    const url::Origin& origin,
    mojo::PendingReceiver<blink::mojom::TranslationManager> receiver) {
  LackTranslator(std::move(receiver));
}

void Client::BindLanguageDetectionDriver(
    content::BrowserContext* context,
    base::SupportsUserData* whose,
    mojo::PendingReceiver<
        language_detection::mojom::ContentLanguageDetectionDriver> receiver) {
  LackLanguages(std::move(receiver));
}

device::GeolocationSystemPermissionManager*
Client::GetGeolocationSystemPermissionManager() {
  return location_.get();
}

content::BluetoothDelegate* Client::GetBluetoothDelegate() {
  return Bluetooth();
}

content::HidDelegate* Client::GetHidDelegate() {
  return Hid();
}

content::SerialDelegate* Client::GetSerialDelegate() {
  return Serial();
}

content::UsbDelegate* Client::GetUsbDelegate() {
  return Usb();
}

std::unique_ptr<content::IdentityRequestDialogController>
Client::CreateIdentityRequestDialogController(content::WebContents* contents) {
  return MakeAccounts(contents);
}

std::unique_ptr<content::VideoOverlayWindow>
Client::CreateWindowForVideoPictureInPicture(
    content::VideoPictureInPictureWindowController* controller) {
  return MakeFloating(controller);
}

std::unique_ptr<content::WebContentsViewDelegate>
Client::GetWebContentsViewDelegate(content::WebContents* contents) {
  return MakeViewDelegate(contents);
}

std::unique_ptr<content::AnchorElementPreconnectDelegate>
Client::CreateAnchorElementPreconnectDelegate(
    content::RenderFrameHost& frame) {
  return MakeAhead(frame);
}

std::unique_ptr<content::PrefetchServiceDelegate>
Client::CreatePrefetchServiceDelegate(content::BrowserContext* context) {
  return MakePrefetches(
      net::HttpUtil::GenerateAcceptLanguageHeader(GetAcceptLangs(context)));
}

std::vector<std::unique_ptr<content::CommitDeferringCondition>>
Client::CreateCommitDeferringConditionsForNavigation(
    content::NavigationHandle* handle,
    content::CommitDeferringCondition::NavigationType type) {
  std::vector<std::unique_ptr<content::CommitDeferringCondition>> list;
  if (keep_shot_) {
    list.push_back(MakeShooter(*handle));
  }
  return list;
}

bool KeepsShots() {
  return Client::Get()->keep_shot();
}

bool Client::ShouldUseSpareRenderProcessHost(
    content::BrowserContext* context,
    const GURL& site,
    std::optional<SpareProcessRefusedByEmbedderReason>& refused) {
  if (IsOwn(site) || Fresh::Get().StaleSpare() || ChoosesRest()) {
    refused = SpareProcessRefusedByEmbedderReason::DefaultDisabled;
    return false;
  }
  return AddonClient::ShouldUseSpareRenderProcessHost(context, site, refused);
}

void Client::SiteInstanceGotProcessAndSite(content::SiteInstance* site) {
  AddonClient::SiteInstanceGotProcessAndSite(site);
  content::RenderProcessHost* host = site->GetProcess();
  if (IsOwn(site->GetSecurityPrincipal().GetDeprecatedSiteURL()) &&
      !host->IsInitializedAndNotDead()) {
    own_.insert(host->GetDeprecatedID());
  }
}

bool Client::IsSuitableHost(content::RenderProcessHost* host,
                            const content::SecurityPrincipal& site) {
  if (host->IsInitializedAndNotDead() &&
      own_.contains(host->GetDeprecatedID()) !=
          IsOwn(site.GetDeprecatedSiteURL())) {
    return false;
  }
  return AddonClient::IsSuitableHost(host, site);
}

bool Client::MayReuseHost(content::RenderProcessHost* host) {
  return !ChoosesRest() && !IsTaken(host) && !Fresh::Get().Stale(host) &&
         AddonClient::MayReuseHost(host);
}

bool Client::ShouldSwapBrowsingInstancesForNavigation(
    content::SiteInstance* site,
    const GURL& from,
    const GURL& to) {
  return (site->HasProcess() && Fresh::Get().Stale(site->GetProcess()) &&
          site->GetRelatedActiveContentsCount() < 2) ||
         (site->HasProcess() && (WantsOther(site->GetProcess()) ||
                                 (from != to && IsParting(site->GetProcess())))) ||
         AddonClient::ShouldSwapBrowsingInstancesForNavigation(site, from, to);
}

base::FilePath Client::GetChildProcessPath(int flags,
                                           content::ChildProcessId process) {
  return Fresh::Get().Program(flags, process);
}

bool Client::MayCutRoads() {
  if (!normal_ || private_ || !ended_.empty() || !keep_session_ ||
      normal_->GetDownloadManager()->InProgressCount()) {
    return false;
  }
  bool kept = true;
  normal_->ForEachLoadedStoragePartition(
      [&](content::StoragePartition* partition) {
        kept &= !partition->GetConfig().in_memory();
      });
  return kept;
}

void Client::AppendExtraCommandLineSwitches(base::CommandLine* line,
                                            int process) {
  if (line->GetSwitchValueASCII(switches::kProcessType) !=
      switches::kRendererProcess) {
    return;
  }
  content::RenderProcessHost* host =
      content::RenderProcessHost::FromID(process);
  Mark(host, line);
  MarkRests(host, line);
  if (!ChipPlaysAv1()) {
    line->AppendSwitch("light-video");
  }
  if (HidesFonts()) {
    line->AppendSwitch("plain-fonts");
  }
  if (plain_lines_) {
    line->AppendSwitch("plain-lines");
  }
  if (ways_) {
    line->AppendSwitch("ways");
  }
  if (picks_) {
    line->AppendSwitch("picks");
  }
  if (tips_) {
    line->AppendSwitch("tips");
  }
  if (rounds_) {
    line->AppendSwitch("rounds");
  }
  const bool secret = host && host->GetBrowserContext()->IsOffTheRecord();
  if (disguise_ || secret) {
    static base::NoDestructor<std::map<std::string, std::string>> seeds;
    std::string& seed = (*seeds)[
        host ? base::StrCat(
                   {host->GetBrowserContext()->UniqueId(), " ",
                    host->GetStoragePartition()->GetConfig().partition_name()})
             : std::string()];
    if (seed.empty()) {
      seed = base::NumberToString(base::RandUint64());
    }
    line->AppendSwitchASCII("noise", seed);
  }
  std::vector<std::string> features;
  const bool own = own_.contains(process);
  if (own) {
    features.push_back(kNext);
  }
  if (own || newest_) {
    features.push_back(kNewest);
  } else {
    line->AppendSwitchASCII(switches::kDisableBlinkFeatures, kNotYet);
  }
  if (do_not_sell_ || secret) {
    features.push_back("GlobalPrivacyControl");
  }
  if (!features.empty()) {
    if (std::string before =
            line->GetSwitchValueASCII(switches::kEnableBlinkFeatures);
        !before.empty()) {
      features.push_back(std::move(before));
    }
    line->AppendSwitchASCII(switches::kEnableBlinkFeatures,
                            base::JoinString(features, ","));
  }
}

void Client::RenderProcessWillLaunch(content::RenderProcessHost* process) {
  SaveEnergyIn(process);
  LendRest(process);
}

content::ControllerPresentationServiceDelegate*
Client::GetControllerPresentationServiceDelegate(
    content::WebContents* contents) {
  if (!Tab::Find(Tab::IdOf(contents))) {
    return nullptr;
  }
  Screens::CreateForWebContents(contents);
  return Screens::FromWebContents(contents);
}

content::FeatureObserverClient* Client::GetFeatureObserverClient() {
  return Holders();
}

bool Client::ShouldSandboxNetworkService() {
  return true;
}

std::unique_ptr<content::DevToolsManagerDelegate>
Client::CreateDevToolsManagerDelegate() {
  return std::make_unique<content::DevToolsManagerDelegate>();
}

void Client::OnNetworkServiceCreated(
    network::mojom::NetworkService* service) {
  SetUpNetwork(service);
}

void Client::Ready() {
  content::SpareRenderProcessHostManager::Get().WarmupSpare(profile(false));
}

void Client::WatchLine() {
  line_ = std::make_unique<network::NetworkQualityTracker>(
      base::BindRepeating(&content::GetNetworkService));
  line_teller_ = content::CreateNetworkQualityObserver(line_.get());
  for (Profile* profile : {normal_.get(), private_.get()}) {
    if (profile) {
      profile->Listen();
    }
  }
}

void Client::Renew() {
  auto& spares = content::SpareRenderProcessHostManager::Get();
  if (!spares.GetSpares().empty()) {
    spares.CleanupSparesForTesting();
    Ready();
  }
}

void Client::KeepSession(bool on) {
  if (keep_session_ == on) {
    return;
  }
  keep_session_ = on;
  const base::FilePath file = Folder().Append(kForgets);
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock()},
      on ? base::BindOnce([](const base::FilePath& file) {
             base::DeleteFile(file);
           }, file)
         : base::BindOnce([](const base::FilePath& file) {
             base::WriteFile(file, std::string_view());
           }, file));
  if (on || !normal_ || Tab::Used()) {
    return;
  }
  ForEachCookies(normal_.get(), [](network::mojom::CookieManager* cookies) {
    auto which = network::mojom::CookieDeletionFilter::New();
    which->session_control =
        network::mojom::CookieDeletionSessionControl::SESSION_COOKIES;
    cookies->DeleteCookies(std::move(which), base::DoNothing());
  });
}

void Client::Settle(int times, base::OnceClosure done) {
  std::vector<content::StoragePartition*> all;
  if (normal_ && times) {
    normal_->ForEachLoadedStoragePartition(
        [&](content::StoragePartition* partition) { all.push_back(partition); });
  }
  if (all.empty()) {
    std::move(done).Run();
    return;
  }
  auto [kept, late] = base::SplitOnceCallback(std::move(done));
  auto next = base::BarrierClosure(
      all.size(), base::BindOnce(&Client::Settle, base::Unretained(this),
                                 times - 1, std::move(kept)));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, std::move(late), base::Seconds(2));
  for (content::StoragePartition* partition : all) {
    content::WhenKept(partition, next);
  }
}

void Client::Turn(bool& which, bool on) {
  if (which != on) {
    which = on;
    Renew();
  }
}

void Client::Set(EngineSetting setting, bool on) {
  switch (setting) {
    case EngineDoNotSell:
      if (do_not_sell_ != on) {
        do_not_sell_ = on;
        Renew();
      }
      break;
    case EngineDarkPages:
      dark_pages_ = on;
      break;
    case EngineBlockCookies:
      block_cookies_ = on;
      if (normal_) {
        ForEachCookies(normal_.get(),
                       [&](network::mojom::CookieManager* cookies) {
                         cookies->BlockThirdPartyCookies(
                             on || !AddonsAllow(kOthersCookies));
                       });
      }
      return;
    case EngineSpelling:
      SetSpelling(on);
      return;
    case EngineAhead:
      AllowAhead(on);
      return;
    case EngineRests:
      if (AllowRests(on)) {
        Renew();
      }
      return;
    case EngineTidyLinks:
      tidy_links_ = on;
      return;
    case EngineSaver:
      SaveEnergy(on);
      return;
    case EngineNoAutoplay:
      no_autoplay_ = on;
      break;
    case EngineKeepShot:
      keep_shot_ = on;
      return;
    case EngineDisguise:
      if (disguise_ != on) {
        disguise_ = on;
        Renew();
      }
      return;
    case EngineHideFonts:
      if (HidesFonts() != on) {
        HideFonts(on);
        Renew();
      }
      return;
    case EnginePlainLines:
      if (plain_lines_ != on) {
        plain_lines_ = on;
        Renew();
      }
      return;
    case EngineWays:
      Turn(ways_, on);
      return;
    case EnginePicks:
      Turn(picks_, on);
      return;
    case EngineTips:
      Turn(tips_, on);
      return;
    case EngineRounds:
      Turn(rounds_, on);
      return;
    case EngineAddonsKnown:
      SureOfAddons(on);
      return;
    case EngineStill:
      still_ = on;
      break;
    case EngineKeepSession:
      KeepSession(on);
      return;
    case EngineLocalPasskeys:
      Chip::Get().Allow(on);
      return;
    case EngineCareful:
      careful_ = on;
      return;
    case EngineNewest:
      if (std::exchange(newest_, on) != on) {
        Renew();
      }
      return;
    case EngineStrangers:
      strangers_ = on;
      return;
    case EngineSecureFirst:
      secure_first_ = on;
      return;
  }
  Tab::ForEach(base::BindRepeating(&Client::Apply, base::Unretained(this)));
}

void Client::AllowCookies(const GURL& site, bool allow) {
  if (allow) {
    cookie_sites_.insert(site);
  } else {
    cookie_sites_.erase(site);
  }
  for (Profile* profile : {normal_.get(), private_.get()}) {
    if (profile) {
      ForEachCookies(profile, [&](network::mojom::CookieManager* cookies) {
        cookies->SetContentSettings(ContentSettingsType::COOKIES,
                                    Allowed(cookie_sites_),
                                    base::DoNothing());
      });
    }
  }
}

void Client::AllowStorage(content::RenderFrameHost* frame,
                          const url::Origin& site,
                          const url::Origin& page,
                          base::OnceClosure done) {
  content::StoragePartition* partition = frame->GetStoragePartition();
  storage_[NameOf(frame->GetBrowserContext(), partition)].emplace(site, page);
  SendStorage(frame->GetBrowserContext(), partition, std::move(done));
}

bool Client::LendsCookies(const url::Origin& site,
                          const url::Origin& page,
                          bool secret) const {
  if (net::SchemefulSite(site) == net::SchemefulSite(page) ||
      (!secret && !block_cookies_ && AddonsAllow(kOthersCookies))) {
    return true;
  }
  return std::ranges::any_of(cookie_sites_, [&](const GURL& one) {
    return ContentSettingsPattern::FromURL(one).Matches(page.GetURL());
  });
}

void Client::DropStorage(Permissions* whose, std::string_view host) {
  for (Profile* profile : {normal_.get(), private_.get()}) {
    if (!profile || profile->GetPermissionControllerDelegate() != whose) {
      continue;
    }
    profile->ForEachLoadedStoragePartition(
        [&](content::StoragePartition* partition) {
          auto mine = storage_.find(NameOf(profile, partition));
          if (mine != storage_.end() &&
              std::erase_if(mine->second, [&](const auto& one) {
                return one.first.host() == host;
              })) {
            SendStorage(profile, partition, base::DoNothing());
          }
        });
  }
}

void Client::SendStorage(content::BrowserContext* context,
                         content::StoragePartition* partition,
                         base::OnceClosure done) {
  const auto& mine = storage_[NameOf(context, partition)];
  ContentSettingsForOneType list;
  for (const auto& [one, top] : mine) {
    list.emplace_back(
        ContentSettingsPattern::FromURLNoWildcard(one.GetURL()),
        ContentSettingsPattern::FromURLToSchemefulSitePattern(top.GetURL()),
        content_settings::ContentSettingToValue(CONTENT_SETTING_ALLOW),
        content_settings::ProviderType::kNone, false);
  }
  partition->GetCookieManagerForBrowserProcess()->SetContentSettings(
      ContentSettingsType::STORAGE_ACCESS, list, std::move(done));
}

void Client::AllowPopups(const std::string& host, bool allow) {
  if (allow) {
    popup_sites_.insert(host);
  } else {
    popup_sites_.erase(host);
  }
}

bool Client::SecureFirst(content::BrowserContext* context) const {
  return secure_first_ || context->IsOffTheRecord();
}

void Client::Know(std::set<std::string> sites) {
  known_ = std::move(sites);
}

void Client::CarefulWith(const GURL& site, bool on) {
  if (on) {
    careful_sites_[site.GetHost()] = DomainOf(site);
  } else {
    careful_sites_.erase(site.GetHost());
  }
}

void Client::RegisterBrowserInterfaceBindersForFrame(
    content::RenderFrameHost* frame,
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {
  Bind(frame, map);
  map->Add<blink::mojom::BadgeService>(base::BindRepeating(&BindBadge));
  map->Add<blink::mojom::ShareService>(base::BindRepeating(&BindShare));
  map->Add<blink::mojom::CredentialManager>(
      base::BindRepeating(&BindPasswords));
  map->Add<blink::mojom::PersistentRendererPrefsService>(
      base::BindRepeating(&BindWrapping));
  map->Add<media::mojom::SpeechRecognizer>(base::BindRepeating(&BindListen));
  map->Add<media::mojom::OnDeviceSpeechRecognition>(
      base::BindRepeating(&BindListenHere));
  map->Add<mojom::Fields>(base::BindRepeating(&BindFields));
  map->Add<mojom::Picks>(base::BindRepeating(&BindPicks));
  map->Add<mojom::Ways>(base::BindRepeating(&BindWays));
  map->Add<mojom::Refusals>(base::BindRepeating(&BindRefusals));
  map->Add<network_hints::mojom::NetworkHintsHandler>(
      base::BindRepeating(&BindHints));
  map->Add<spellcheck::mojom::SpellCheckHost>(base::BindRepeating(
      [](content::RenderFrameHost* frame,
         mojo::PendingReceiver<spellcheck::mojom::SpellCheckHost> receiver) {
        BindSpeller(std::move(receiver));
      }));
}

void Client::RegisterBrowserInterfaceBindersForServiceWorker(
    content::BrowserContext* context,
    const content::ServiceWorkerVersionBaseInfo& worker,
    mojo::BinderMapWithContext<const content::ServiceWorkerVersionBaseInfo&>*
        map) {
  map->Add<blink::mojom::BadgeService>(base::BindRepeating(
      [](const content::ServiceWorkerVersionBaseInfo& worker,
         mojo::PendingReceiver<blink::mojom::BadgeService> receiver) {
        IgnoreBadge(std::move(receiver));
      }));
}

void Client::RegisterAssociatedInterfaceBindersForRenderFrameHost(
    content::RenderFrameHost& frame,
    blink::AssociatedInterfaceRegistry& registry) {
  Bind(frame, registry);
  registry.AddInterface<mojom::Arrivals>(base::BindRepeating(
      &Tab::Listen, frame.GetGlobalId()));
  registry.AddInterface<printing::mojom::PrintManagerHost>(
      base::BindRepeating(&Printer::Bind, &frame));
}

void Client::BindMediaServiceReceiver(content::RenderFrameHost* frame,
                                      mojo::GenericPendingReceiver receiver) {
  if (auto keys = receiver.As<mojom::Keys>()) {
    GiveKeys(frame, std::move(keys));
  }
}

bool Client::Chosen(std::string_view name) const {
  return name == kOthersCookies ? !block_cookies_ : AheadAllowed();
}

void Client::Rein() {
  if (normal_) {
    ForEachCookies(normal_.get(), [&](network::mojom::CookieManager* cookies) {
      cookies->BlockThirdPartyCookies(block_cookies_ ||
                                      !AddonsAllow(kOthersCookies));
    });
  }
  Tab::ForEach(base::BindRepeating(&Client::Apply, base::Unretained(this)));
}

void Client::Apply(content::WebContents* contents) {
  Dress(contents->GetBrowserContext(), contents->GetMutableRendererPrefs());
  contents->SyncRendererPrefs();
  contents->OnWebPreferencesChanged();
  if (Tab* tab = Tab::Find(Tab::IdOf(contents))) {
    tab->Guard(contents->GetVisibleURL());
  }
}

void Client::GetEncryptor(GetEncryptorCallback callback) {
  Unlock(base::BindOnce(
      [](GetEncryptorCallback callback,
         scoped_refptr<os_crypt_async::Encryptor> encryptor) {
        std::move(callback).Run(std::move(encryptor));
      },
      std::move(callback)));
}

void QuitLoop() {
  if (Quit()) {
    Tab::LeaveAll(base::BindOnce(&Client::Settle,
                                 base::Unretained(Client::Get()), 2,
                                 std::move(Quit())));
  }
}

}

void EngineQuit() {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::EndPulse();
  engine::QuitLoop();
}

void EngineSet(EngineSetting setting, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Client::Get()->Set(setting, on);
}

void EngineSweep(EngineText kept) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Client::Get()->Sweep(engine::View(kept));
}

void EngineAllowCookies(EngineText site, bool allow) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url(engine::View(site));
  if (url.SchemeIsHTTPOrHTTPS()) {
    engine::Client::Get()->AllowCookies(url.GetWithEmptyPath(), allow);
  }
}

size_t EngineSite(EngineText address, char* out, size_t room) {
  const GURL url(engine::View(address));
  const std::string site =
      url.SchemeIsHTTPOrHTTPS()
          ? std::string(net::SchemefulSite(url).GetURL().GetHost())
          : std::string();
  if (out) {
    site.copy(out, std::min(room, site.size()));
  }
  return site.size();
}

bool EngineIsSite(EngineText host) {
  const GURL url("https://" + std::string(engine::View(host)) + "/");
  return url.is_valid() && url.has_host() && !url.GetHost().contains('%') &&
         net::registry_controlled_domains::HostHasRegistryControlledDomain(
             url.GetHost(),
             net::registry_controlled_domains::EXCLUDE_UNKNOWN_REGISTRIES,
             net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES);
}

void EngineKnown(EngineText sites) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::set<std::string> next;
  std::vector<std::string> hosts;
  for (std::string_view one : base::SplitStringPiece(
           engine::View(sites), " \n", base::TRIM_WHITESPACE,
           base::SPLIT_WANT_NONEMPTY)) {
    hosts.emplace_back(one);
    const GURL url("https://" + std::string(one) + "/");
    if (!one.starts_with("*.") && url.is_valid() && url.has_host()) {
      next.insert(engine::DomainOf(url));
    }
  }
  engine::Acquaint(hosts);
  engine::Client::Get()->Know(std::move(next));
}

void EngineCarefulWith(EngineText site, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url(engine::View(site));
  if (url.SchemeIsHTTPOrHTTPS()) {
    engine::Client::Get()->CarefulWith(url, on);
  }
}

void EngineAllowPopups(EngineText site, bool allow) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url(engine::View(site));
  if (url.SchemeIsHTTPOrHTTPS()) {
    engine::Client::Get()->AllowPopups(url.GetHost(), allow);
  }
}
