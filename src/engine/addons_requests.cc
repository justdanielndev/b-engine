#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/fence.h"
#include "extensions/browser/api/web_request/web_request_api.h"
#include "extensions/browser/network_permissions_updater.h"
#include "extensions/common/constants.h"
#include "net/base/net_errors.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/cors_origin_pattern.mojom.h"
#include "services/network/public/mojom/web_transport.mojom.h"
#include "url/url_constants.h"

namespace engine {
namespace {

using content::BrowserContext;

constexpr char kSites[] = "engine.covered";
constexpr size_t kMostSites = 1000;

std::set<std::string>& Sites() {
  static base::NoDestructor<std::set<std::string>> sites;
  return *sites;
}

std::map<content::GlobalRenderFrameHostId, bool>& Coming() {
  static base::NoDestructor<std::map<content::GlobalRenderFrameHostId, bool>>
      coming;
  return *coming;
}

std::string SiteOf(const GURL& url) {
  const std::string site =
      net::registry_controlled_domains::GetDomainAndRegistry(
          url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return site.empty() ? std::string(url.host()) : site;
}

extensions::WebRequestAPI* Requests(BrowserContext* context) {
  return Addons::Serves(context)
             ? extensions::WebRequestAPI::GetFactoryInstance()->Get(context)
             : nullptr;
}

}

bool IsAddonPage(content::RenderFrameHost* frame) {
  for (; frame; frame = frame->GetParent()) {
    if (frame->GetLastCommittedOrigin().scheme() == kAddonScheme) {
      return true;
    }
  }
  return false;
}

bool MayBlock(content::RenderFrameHost* frame) {
  extensions::WebRequestAPI* requests = Requests(frame->GetBrowserContext());
  return IsAddonPage(frame) ||
         (requests && requests->MayHaveProxiesForFrame(frame));
}

void KeepSites(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterListPref(kSites);
}

void ReadSites(PrefService* prefs) {
  for (const base::Value& site : prefs->GetList(kSites)) {
    if (site.is_string()) {
      Sites().insert(site.GetString());
    }
  }
}

void AddSite(BrowserContext* context, const GURL& url, bool keep) {
  const std::string site = SiteOf(url);
  if (site.empty()) {
    return;
  }
  if (Sites().insert(site).second) {
    extensions::NetworkPermissionsUpdater::UpdateAllExtensions(
        *context, base::DoNothing());
  }
  PrefService* prefs = user_prefs::UserPrefs::Get(context);
  if (keep && prefs && !prefs->GetList(kSites).contains(site)) {
    ScopedListPrefUpdate update(prefs, kSites);
    update->Append(site);
    if (update->size() > kMostSites) {
      update->erase(update->begin());
    }
  }
}

bool IsShielded(const GURL& url, const net::HttpResponseHeaders* headers) {
  if (!headers || !url.SchemeIs(url::kHttpsScheme)) {
    return false;
  }
  const std::string wanted =
      headers->GetNormalizedHeader("Page-Shield").value_or(std::string());
  return std::ranges::contains(
      base::SplitStringPiece(wanted, ",", base::TRIM_WHITESPACE,
                             base::SPLIT_WANT_NONEMPTY),
      "addons");
}

void AddClosed(std::vector<network::mojom::CorsOriginPatternPtr>* list) {
  for (const std::string& site : Sites()) {
    for (const char* scheme : {url::kHttpScheme, url::kHttpsScheme}) {
      list->push_back(network::mojom::CorsOriginPattern::New(
          scheme, site, 0, network::mojom::CorsDomainMatchMode::kAllowSubdomains,
          network::mojom::CorsPortMatchMode::kAllowAnyPort,
          network::mojom::CorsOriginAccessMatchPriority::kHighPriority));
    }
  }
}

bool IsCoveredSite(const GURL& url) {
  return Sites().contains(SiteOf(url));
}

void Expecting(content::RenderFrameHost* frame, bool covered) {
  Coming().insert_or_assign(frame->GetGlobalId(), covered);
}

void NotExpecting(content::RenderFrameHost* frame) {
  Coming().erase(frame->GetGlobalId());
}

bool IsCovering(content::RenderFrameHost* frame) {
  auto found = Coming().find(frame->GetGlobalId());
  if (found != Coming().end()) {
    return found->second;
  }
  content::RenderFrameHost* parent = frame->GetParentOrOuterDocument();
  return parent ? IsCovering(parent) : IsCovered(frame);
}

bool Addons::Answer(BrowserContext* context,
                    const net::AuthChallengeInfo& challenge,
                    scoped_refptr<net::HttpResponseHeaders> headers,
                    const content::GlobalRequestID& request,
                    bool is_navigation,
                    Offer offer) {
  extensions::WebRequestAPI* requests = Requests(context);
  return requests && requests->MayHaveProxies() &&
         requests->MaybeProxyAuthRequest(context, challenge, std::move(headers),
                                         request, is_navigation,
                                         std::move(offer), nullptr);
}

void AddonClient::PassOn(
    BrowserContext* context,
    content::RenderFrameHost* frame,
    int process,
    URLLoaderFactoryType type,
    const url::Origin& initiator,
    std::optional<int64_t> navigation,
    ukm::SourceIdObj source,
    network::URLLoaderFactoryBuilder& builder,
    mojo::PendingRemote<network::mojom::TrustedURLLoaderHeaderClient>* headers,
    bool* bypass_redirect_checks,
    scoped_refptr<base::SequencedTaskRunner> runner) {
  extensions::WebRequestAPI* requests = Requests(context);
  if (!requests) {
    return;
  }
  if (type == URLLoaderFactoryType::kNavigation && frame) {
    content::RenderFrameHost* parent = frame->GetParentOrOuterDocument();
    if (parent && IsCovering(parent)) {
      return;
    }
  } else if (frame ? IsCovering(frame) : IsCoveredSite(initiator.GetURL())) {
    return;
  }
  const bool proxied = requests->MaybeProxyURLLoaderFactory(
      context, frame, process, type, navigation, source, builder, headers,
      std::move(runner), initiator);
  if (bypass_redirect_checks) {
    *bypass_redirect_checks = proxied;
  }
}

bool AddonClient::HasWebRequestAPIProxy(BrowserContext* context) {
  extensions::WebRequestAPI* requests = Requests(context);
  return requests && requests->HasWebRequestExtension();
}

bool AddonClient::WillInterceptWebSocket(content::RenderFrameHost* frame,
                                         BrowserContext* context) {
  extensions::WebRequestAPI* requests =
      frame ? Requests(frame->GetBrowserContext()) : nullptr;
  return (frame && frame->GetLastCommittedOrigin().scheme() ==
                       extensions::kExtensionScheme) ||
         (requests && !IsCovering(frame) &&
          requests->MayHaveProxiesForFrame(frame));
}

void AddonClient::CreateWebSocket(
    content::RenderFrameHost* frame,
    WebSocketFactory factory,
    const GURL& url,
    const net::SiteForCookies& site,
    const std::optional<std::string>& user_agent,
    mojo::PendingRemote<network::mojom::WebSocketHandshakeClient> client,
    WebSocketOptions options) {
  if (!MayReach(frame->GetLastCommittedOrigin(), url)) {
    return;
  }
  extensions::WebRequestAPI* requests = Requests(frame->GetBrowserContext());
  if (!requests || !requests->MayHaveProxiesForFrame(frame)) {
    std::move(factory).Run(url, {}, std::move(client), mojo::NullRemote(),
                           std::move(options.header_client));
    return;
  }
  requests->ProxyWebSocket(frame, std::move(factory), url, site, user_agent,
                       std::move(client), std::move(options.header_client));
}

void AddonClient::WillCreateWebTransport(
    int process,
    int routing,
    const GURL& url,
    const url::Origin& initiator,
    mojo::PendingRemote<network::mojom::WebTransportHandshakeClient> client,
    WillCreateWebTransportCallback callback) {
  if (!MayReach(initiator, url)) {
    std::move(callback).Run(
        std::move(client),
        network::mojom::WebTransportError::New(
            net::ERR_BLOCKED_BY_CLIENT, quic::QUIC_INTERNAL_ERROR,
            "blocked", false));
    return;
  }
  content::RenderProcessHost* host =
      content::RenderProcessHost::FromID(process);
  content::RenderFrameHost* frame =
      content::RenderFrameHost::FromID(process, routing);
  extensions::WebRequestAPI* requests =
      host ? Requests(host->GetBrowserContext()) : nullptr;
  if (!requests ||
      (frame ? IsCovering(frame) : IsCoveredSite(initiator.GetURL()))) {
    std::move(callback).Run(std::move(client), std::nullopt);
    return;
  }
  requests->ProxyWebTransport(*host, routing, url, initiator, std::move(client),
                              std::move(callback));
}

}
