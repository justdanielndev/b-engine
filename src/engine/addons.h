#ifndef ENGINE_ADDONS_H_
#define ENGINE_ADDONS_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "content/public/browser/allow_service_worker_result.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/global_request_id.h"
#include "content/public/common/content_client.h"
#include "engine/engine.h"
#include "net/base/auth.h"

class PrefService;

namespace content {
struct ContextMenuParams;
}

namespace engine {

inline constexpr char kAddonScheme[] = "chrome-extension";

inline constexpr char kSavesPasswords[] = "passwordSavingEnabled";
inline constexpr char kLooksAhead[] = "networkPredictionEnabled";
inline constexpr char kOthersCookies[] = "thirdPartyCookiesAllowed";
inline constexpr char kTellsClicks[] = "hyperlinkAuditingEnabled";
inline constexpr char kCallPaths[] = "webRTCIPHandlingPolicy";

bool AddonsAllow(std::string_view name);
bool MayPaste(content::RenderFrameHost* frame);
bool MayBlock(content::RenderFrameHost* frame);
bool IsAddonPage(content::RenderFrameHost* frame);
std::string CallPaths();
std::string MenuFor(content::RenderFrameHost* frame,
                    const content::ContextMenuParams& params);

class Addons {
 public:
  using Done = base::OnceCallback<void(const std::string& id,
                                       const std::string& error)>;

  static void SetUp();
  static void TearDown();
  static bool Serves(content::BrowserContext* context);
  static std::unique_ptr<PrefService> Prepare(content::BrowserContext* context);
  static void Start(content::BrowserContext* context);
  static void Leave(content::BrowserContext* context);
  static void Stop(content::BrowserContext* context);
  static void Attach(content::WebContents* contents);
  static void Hide(content::WebContents* contents);
  static bool Relocks(content::NavigationHandle* handle);
  static bool MaySign(content::BrowserContext* context,
                      const std::string& id,
                      const std::string& site);
  static bool Rest(content::BrowserContext* context, const std::string& id);
  static bool Waits(content::BrowserContext* context,
                    const std::string& id,
                    bool on);
  static void Wake(content::RenderFrameHost* frame);
  static bool Needs(const std::string& id, std::string_view words);
  static bool KeepOff(content::BrowserContext* context,
                      const std::string& id,
                      std::string_view sites);
  static bool MayLeave(content::WebContents* contents);
  using Offer = base::OnceCallback<void(
      const std::optional<net::AuthCredentials>& credentials,
      bool cancel)>;
  static bool Answer(content::BrowserContext* context,
                     const net::AuthChallengeInfo& challenge,
                     scoped_refptr<net::HttpResponseHeaders> headers,
                     const content::GlobalRequestID& request,
                     bool is_navigation,
                     Offer offer);
  static void Closed(content::WebContents* contents, EngineTab tab);
  static void Add(content::BrowserContext* context,
                  const base::FilePath& folder,
                  Done done);
  static bool Drop(content::BrowserContext* context, const std::string& id);
};

class AddonClient : public content::ContentBrowserClient {
 public:
  content::StoragePartitionConfig GetStoragePartitionConfigForSite(
      content::BrowserContext* context,
      const GURL& site) override;
  bool ShouldUseProcessPerSite(
      content::BrowserContext* context,
      const content::SecurityPrincipal& principal) override;
  bool ShouldUseSpareRenderProcessHost(
      content::BrowserContext* context,
      const GURL& site,
      std::optional<SpareProcessRefusedByEmbedderReason>& reason) override;
  bool DoesSiteRequireDedicatedProcess(content::BrowserContext* context,
                                       const GURL& site) override;
  bool ShouldAllowCrossProcessSandboxedFrameForPrecursor(
      content::BrowserContext* context,
      const GURL& precursor,
      const GURL& url) override;
  bool ShouldTreatAsFirstPartyWhenTopLevel(const url::Origin& top,
                                           bool secure) override;
  void OverrideURLLoaderFactoryParams(
      content::BrowserContext* context,
      const url::Origin& origin,
      bool is_for_isolated_world,
      bool is_for_service_worker,
      network::mojom::URLLoaderFactoryParams* params) override;
  LocalNetworkAccessRequestPolicyOverride
  ShouldOverrideLocalNetworkAccessRequestPolicy(
      content::BrowserContext* context,
      const url::Origin& origin) override;
  network::mojom::IPAddressSpace DetermineAddressSpaceFromURL(
      const GURL& url) override;
  bool CanCommitURL(content::RenderProcessHost* process,
                    const GURL& url) override;
  bool IsSuitableHost(content::RenderProcessHost* process,
                      const content::SecurityPrincipal& principal) override;
  bool ShouldEmbeddedFramesTryToReuseExistingProcess(
      content::RenderFrameHost* frame) override;
  void SiteInstanceGotProcessAndSite(content::SiteInstance* site) override;
  content::AllowServiceWorkerResult AllowServiceWorker(
      const GURL& scope,
      const net::SiteForCookies& site_for_cookies,
      const std::optional<url::Origin>& top,
      const blink::StorageKey& key,
      const GURL& script,
      content::BrowserContext* context) override;
  bool MayDeleteServiceWorkerRegistration(
      const GURL& scope,
      content::BrowserContext* context) override;
  bool ShouldTryToUpdateServiceWorkerRegistration(
      const GURL& scope,
      content::BrowserContext* context) override;
  void GetAdditionalAllowedSchemesForFileSystem(
      std::vector<std::string>* schemes) override;
  void ExposeInterfacesToRenderer(
      service_manager::BinderRegistry* registry,
      blink::AssociatedInterfaceRegistry* associated,
      content::RenderProcessHost* process) override;
  void RegisterAssociatedInterfaceBindersForServiceWorker(
      const content::ServiceWorkerVersionBaseInfo& worker,
      blink::AssociatedInterfaceRegistry& registry) override;
  mojo::PendingRemote<network::mojom::URLLoaderFactory>
  CreateNonNetworkNavigationURLLoaderFactory(
      const std::string& scheme,
      content::FrameTreeNodeId frame) override;
  void RegisterNonNetworkWorkerMainResourceURLLoaderFactories(
      content::BrowserContext* context,
      const std::optional<url::Origin>& initiator,
      network::mojom::RequestDestination destination,
      NonNetworkURLLoaderFactoryMap* factories) override;
  void RegisterNonNetworkServiceWorkerUpdateURLLoaderFactories(
      content::BrowserContext* context,
      NonNetworkURLLoaderFactoryMap* factories) override;
  void RegisterNonNetworkSubresourceURLLoaderFactories(
      int process,
      int frame,
      const std::optional<url::Origin>& initiator,
      NonNetworkURLLoaderFactoryMap* factories) override;

  bool HasWebRequestAPIProxy(content::BrowserContext* context) override;
  bool WillInterceptWebSocket(content::RenderFrameHost* frame,
                              content::BrowserContext* context) override;
  void CreateWebSocket(
      content::RenderFrameHost* frame,
      WebSocketFactory factory,
      const GURL& url,
      const net::SiteForCookies& site,
      const std::optional<std::string>& user_agent,
      mojo::PendingRemote<network::mojom::WebSocketHandshakeClient> client,
      WebSocketOptions options) override;
  void WillCreateWebTransport(
      int process,
      int routing,
      const GURL& url,
      const url::Origin& initiator,
      mojo::PendingRemote<network::mojom::WebTransportHandshakeClient> client,
      WillCreateWebTransportCallback callback) override;

 protected:
  static void PassOn(
      content::BrowserContext* context,
      content::RenderFrameHost* frame,
      int process,
      URLLoaderFactoryType type,
      const url::Origin& initiator,
      std::optional<int64_t> navigation,
      ukm::SourceIdObj source,
      network::URLLoaderFactoryBuilder& builder,
      mojo::PendingRemote<network::mojom::TrustedURLLoaderHeaderClient>*
          headers,
      bool* bypass_redirect_checks,
      scoped_refptr<base::SequencedTaskRunner> runner);
  static void Guard(content::NavigationThrottleRegistry& registry);
  static void Bind(content::RenderFrameHost* frame,
                   mojo::BinderMapWithContext<content::RenderFrameHost*>* map);
  static void Bind(content::RenderFrameHost& frame,
                   blink::AssociatedInterfaceRegistry& registry);
  static void Mark(content::RenderProcessHost* process,
                   base::CommandLine* line);
};

void AddSchemes(content::ContentClient::Schemes* schemes);

}

#endif
