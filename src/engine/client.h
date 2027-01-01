#ifndef ENGINE_CLIENT_H_
#define ENGINE_CLIENT_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/timer/timer.h"
#include "build/build_config.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "content/public/browser/authenticator_request_client_delegate.h"
#include "content/public/browser/commit_deferring_condition.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/login_delegate.h"
#include "engine/addons.h"
#include "engine/engine.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "services/network/public/cpp/network_quality_tracker.h"
#include "services/network/public/mojom/cookie_encryption_provider.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {

class Permissions;
class Profile;
class Proxy;

std::unique_ptr<device::GeolocationSystemPermissionManager> MakeLocation();

class Client : public AddonClient,
               public network::mojom::CookieEncryptionProvider {
 public:
  static Client* Get();
  bool keeps_session() const { return keep_session_; }
  bool keep_shot() const { return keep_shot_; }

  Client();
  ~Client() override;

  content::FeatureObserverClient* GetFeatureObserverClient() override;
  content::ControllerPresentationServiceDelegate*
  GetControllerPresentationServiceDelegate(
      content::WebContents* contents) override;
  void Start();
  void Sweep(std::string_view kept);
  void Stop();
  content::BrowserContext* profile(bool secret);
  void EndPrivate();
  void Unlock(base::OnceCallback<
              void(scoped_refptr<os_crypt_async::Encryptor>)> callback);
  void Set(EngineSetting setting, bool on);
  bool ways() const { return ways_; }
  void Ready();
  void WatchLine();
  void Renew();
  void Turn(bool& which, bool on);
  void Settle(int times, base::OnceClosure done);
  bool MayCutRoads();
  network::NetworkQualityTracker* line() { return line_.get(); }
  void Apply(content::WebContents* contents);
  void Dress(content::BrowserContext* context,
             blink::RendererPreferences* preferences);
  void Rein();
  bool Chosen(std::string_view name) const;
  void AllowCookies(const GURL& site, bool allow);
  bool MayOpen(const url::Origin& source) const;
  void AllowPopups(const std::string& host, bool allow);
  void CarefulWith(const GURL& site, bool on);
  void Know(std::set<std::string> sites);
  bool SecureFirst(content::BrowserContext* context) const;
  bool LendsCookies(const url::Origin& site,
                    const url::Origin& page,
                    bool secret) const;
  void DropStorage(Permissions* whose, std::string_view host);
  void AllowStorage(content::RenderFrameHost* frame,
                    const url::Origin& site,
                    const url::Origin& page,
                    base::OnceClosure done);

  std::unique_ptr<content::BrowserMainParts> CreateBrowserMainParts(
      bool is_integration_test) override;
  std::string GetUserAgent() override;
  blink::UserAgentMetadata GetUserAgentMetadata() override;
  std::string GetAcceptLangs(content::BrowserContext* context) override;
  std::string GetDefaultDownloadName() override;
  bool IsHandledURL(const GURL& url) override;
  bool ShouldEnableStrictSiteIsolation() override;
  download::QuarantineConnectionCallback GetQuarantineConnectionCallback()
      override;
  bool IsClipboardPasteAllowed(content::RenderFrameHost* frame) override;
  bool ShouldPreconnectNavigation(content::RenderFrameHost* frame) override;
  void GetMediaDeviceIDSalt(
      content::RenderFrameHost* frame,
      const net::SiteForCookies& site,
      const blink::StorageKey& key,
      base::OnceCallback<void(bool, const std::string&)> done) override;
  void UpdateRendererPreferencesForWorker(
      content::BrowserContext* context,
      blink::RendererPreferences* preferences) override;
  bool AreV8OptimizationsEnabledForSite(
      content::BrowserContext* context,
      const std::optional<base::SafeRef<content::ProcessSelectionUserData>>&
          data,
      const GURL& site) override;
  bool IsJitDisabledForSite(content::BrowserContext* context,
                            const GURL& site) override;
  content::GeneratedCodeCacheSettings GetGeneratedCodeCacheSettings(
      content::BrowserContext* context) override;
  void ConfigureNetworkContextParams(
      content::BrowserContext* context,
      bool in_memory,
      const base::FilePath& relative_partition_path,
      network::mojom::NetworkContextParams* params,
      cert_verifier::mojom::CertVerifierCreationParams* cert_params) override;
  std::vector<base::FilePath> GetNetworkContextsParentDirectory() override;
  base::FilePath GetSandboxedStorageServiceDataDirectory() override;
  base::FilePath GetShaderDiskCacheDirectory() override;
  base::FilePath GetGrShaderDiskCacheDirectory() override;
  base::FilePath GetGraphiteDawnDiskCacheDirectory() override;
  base::FilePath GetGPUPersistentCacheDirectory() override;
  bool HandleExternalProtocol(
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
      mojo::PendingRemote<network::mojom::URLLoaderFactory>* factory) override;
  bool CanCreateWindow(content::RenderFrameHost* opener,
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
                       bool* no_javascript_access) override;
  void OpenURL(
      content::SiteInstance* site,
      const content::OpenURLParams& params,
      base::OnceCallback<void(content::WebContents*)> callback) override;
  bool HasErrorPage(int status) override;
  bool IsSecurityLevelAcceptableForWebAuthn(
      content::RenderFrameHost* frame,
      const url::Origin& caller) override;
#if BUILDFLAG(IS_MAC)
  void ShowCaptionSettings(content::RenderFrameHost* frame) override;
#endif
  void AllowCertificateError(
      content::WebContents* contents,
      int error,
      const net::SSLInfo& info,
      const GURL& url,
      bool is_primary_main_frame,
      bool strict,
      base::OnceCallback<void(content::CertificateRequestResultType)> callback)
      override;
  base::OnceClosure SelectClientCertificate(
      content::BrowserContext* context,
      content::ChildProcessId process,
      content::WebContents* contents,
      net::SSLCertRequestInfo* wanted,
      net::ClientCertIdentityList found,
      std::unique_ptr<content::ClientCertificateDelegate> delegate) override;
  std::unique_ptr<net::ClientCertStore> CreateClientCertStore(
      content::BrowserContext* context) override;
  void CreateThrottlesForNavigation(
      content::NavigationThrottleRegistry& registry) override;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>>
  CreateURLLoaderThrottles(
      const network::ResourceRequest& request,
      content::BrowserContext* context,
      const base::RepeatingCallback<content::WebContents*()>& contents,
      content::NavigationUIData* data,
      content::FrameTreeNodeId frame,
      std::optional<int64_t> navigation) override;
  std::vector<std::unique_ptr<content::URLLoaderRequestInterceptor>>
  WillCreateURLLoaderRequestInterceptors(
      content::NavigationUIData* data,
      content::FrameTreeNodeId frame,
      int64_t navigation,
      bool keep_plain,
      scoped_refptr<base::SequencedTaskRunner> runner) override;
  std::unique_ptr<content::LoginDelegate> CreateLoginDelegate(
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
      content::LoginDelegate::LoginAuthRequiredCallback callback) override;
  std::unique_ptr<content::AuthenticatorRequestClientDelegate>
  GetWebAuthenticationRequestDelegate(
      content::RenderFrameHost* frame) override;
  content::WebAuthenticationDelegate* GetWebAuthenticationDelegate() override;
  void IsClipboardCopyAllowedByPolicy(
      const content::ClipboardEndpoint& source,
      const ui::ClipboardMetadata& metadata,
      const content::ClipboardPasteData& data,
      IsClipboardCopyAllowedCallback callback) override;
  void OverrideWebPreferences(content::WebContents* contents,
                              content::SiteInstance& site,
                              blink::web_pref::WebPreferences* prefs) override;
  void WillCreateURLLoaderFactory(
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
      bool for_network_service) override;
  device::GeolocationSystemPermissionManager*
  GetGeolocationSystemPermissionManager() override;
  void BindAIManager(
      content::BrowserContext* context,
      base::SupportsUserData* whose,
      content::RenderFrameHost* frame,
      mojo::PendingReceiver<blink::mojom::AIManager> receiver) override;
  void BindTranslationManager(
      content::RenderProcessHost* process,
      content::BrowserContext* context,
      base::SupportsUserData* whose,
      const url::Origin& origin,
      mojo::PendingReceiver<blink::mojom::TranslationManager> receiver)
      override;
  void BindLanguageDetectionDriver(
      content::BrowserContext* context,
      base::SupportsUserData* whose,
      mojo::PendingReceiver<
          language_detection::mojom::ContentLanguageDetectionDriver> receiver)
      override;
  std::unique_ptr<ui::SelectFilePolicy> CreateSelectFilePolicy(
      content::WebContents* contents) override;
  content::BluetoothDelegate* GetBluetoothDelegate() override;
  content::HidDelegate* GetHidDelegate() override;
  content::SerialDelegate* GetSerialDelegate() override;
  content::UsbDelegate* GetUsbDelegate() override;
  std::unique_ptr<content::IdentityRequestDialogController>
  CreateIdentityRequestDialogController(
      content::WebContents* contents) override;
  std::unique_ptr<content::VideoOverlayWindow>
  CreateWindowForVideoPictureInPicture(
      content::VideoPictureInPictureWindowController* controller) override;
  std::unique_ptr<content::WebContentsViewDelegate> GetWebContentsViewDelegate(
      content::WebContents* contents) override;
  std::unique_ptr<content::PrefetchServiceDelegate>
  CreatePrefetchServiceDelegate(content::BrowserContext* context) override;
  void RenderProcessWillLaunch(content::RenderProcessHost* process) override;
  std::vector<std::unique_ptr<content::CommitDeferringCondition>>
  CreateCommitDeferringConditionsForNavigation(
      content::NavigationHandle* handle,
      content::CommitDeferringCondition::NavigationType type) override;
  bool ShouldUseSpareRenderProcessHost(
      content::BrowserContext* context,
      const GURL& site,
      std::optional<SpareProcessRefusedByEmbedderReason>& refused) override;
  void SiteInstanceGotProcessAndSite(content::SiteInstance* site) override;
  bool IsSuitableHost(content::RenderProcessHost* host,
                      const content::SecurityPrincipal& site) override;
  bool MayReuseHost(content::RenderProcessHost* host) override;
  bool ShouldSwapBrowsingInstancesForNavigation(content::SiteInstance* site,
                                                const GURL& from,
                                                const GURL& to) override;
  base::FilePath GetChildProcessPath(int flags,
                                     content::ChildProcessId process) override;
  void AppendExtraCommandLineSwitches(base::CommandLine* line,
                                      int process) override;
  bool ShouldSandboxNetworkService() override;
  std::unique_ptr<content::AnchorElementPreconnectDelegate>
  CreateAnchorElementPreconnectDelegate(
      content::RenderFrameHost& frame) override;
  std::unique_ptr<content::DevToolsManagerDelegate>
  CreateDevToolsManagerDelegate() override;
  void OnNetworkServiceCreated(
      network::mojom::NetworkService* service) override;
  void RegisterBrowserInterfaceBindersForFrame(
      content::RenderFrameHost* frame,
      mojo::BinderMapWithContext<content::RenderFrameHost*>* map) override;
  void RegisterBrowserInterfaceBindersForServiceWorker(
      content::BrowserContext* context,
      const content::ServiceWorkerVersionBaseInfo& worker,
      mojo::BinderMapWithContext<const content::ServiceWorkerVersionBaseInfo&>*
          map) override;
  void RegisterAssociatedInterfaceBindersForRenderFrameHost(
      content::RenderFrameHost& frame,
      blink::AssociatedInterfaceRegistry& registry) override;

  void BindMediaServiceReceiver(
      content::RenderFrameHost* frame,
      mojo::GenericPendingReceiver receiver) override;

  void GetEncryptor(GetEncryptorCallback callback) override;

 private:
  void SendStorage(content::BrowserContext* context,
                   content::StoragePartition* partition,
                   base::OnceClosure done);
  void KeepSession(bool on);

  std::unique_ptr<device::GeolocationSystemPermissionManager> location_;
  std::unique_ptr<os_crypt_async::OSCryptAsync> crypt_;
  mojo::ReceiverSet<network::mojom::CookieEncryptionProvider> encryptors_;
  std::unique_ptr<network::NetworkQualityTracker> line_;
  std::unique_ptr<
      network::NetworkQualityTracker::RTTAndThroughputEstimatesObserver>
      line_teller_;
  std::unique_ptr<Profile> normal_;
  std::unique_ptr<Profile> private_;
  std::vector<std::unique_ptr<Profile>> ended_;
  base::OneShotTimer ending_;
  bool do_not_sell_ = false;
  bool dark_pages_ = false;
  bool block_cookies_ = false;
  bool keep_session_ = true;
  bool tidy_links_ = false;
  bool no_autoplay_ = false;
  bool still_ = false;
  bool plain_lines_ = false;
  bool picks_ = false;
  bool ways_ = false;
  bool tips_ = false;
  bool rounds_ = false;
  bool disguise_ = false;
  bool keep_shot_ = false;
  std::set<int> own_;
  std::set<GURL> cookie_sites_;
  std::set<std::string, std::less<>> popup_sites_;
  std::map<std::string, std::set<std::pair<url::Origin, url::Origin>>>
      storage_;
  bool careful_ = false;
  bool secure_first_ = false;
  std::map<std::string, std::string> careful_sites_;
  bool strangers_ = false;
  bool newest_ = false;
  std::set<std::string> known_;
  std::unique_ptr<Proxy> proxy_;
};

}

#endif
