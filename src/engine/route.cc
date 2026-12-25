#include "engine/route.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/barrier_closure.h"
#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/back_forward_cache.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/host_port_pair.h"
#include "net/base/net_errors.h"
#include "net/base/network_anonymization_key.h"
#include "net/base/proxy_string_util.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/schemeful_site.h"
#include "net/base/url_util.h"
#include "net/dns/public/dns_config_overrides.h"
#include "net/dns/public/dns_over_https_config.h"
#include "net/dns/public/host_resolver_results.h"
#include "net/dns/public/resolve_error_info.h"
#include "services/network/public/cpp/resolve_host_client_base.h"
#include "services/network/public/mojom/host_resolver.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr base::TimeDelta kLook = base::Seconds(15);
constexpr base::TimeDelta kLongestAnswer = base::Seconds(3);
constexpr base::TimeDelta kKept = base::Minutes(10);
constexpr base::TimeDelta kFade = base::Minutes(1);
constexpr size_t kMostAnswers = 200;
constexpr size_t kMostAddresses = 8;
constexpr uint16_t kNowhere = 9;

std::string& Others() {
  static base::NoDestructor<std::string> others;
  return *others;
}

std::string SiteOf(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS()
             ? std::string(net::SchemefulSite(url).GetURL().GetHost())
             : std::string();
}

GURL SourceOf(content::WebContents* contents) {
  return contents->GetPrimaryMainFrame()
      ->GetLastCommittedOrigin()
      .GetTupleOrPrecursorTupleIfOpaque()
      .GetURL();
}

bool IsHome(const GURL& url) {
  std::string host(base::TrimString(url.GetHost(), ".", base::TRIM_TRAILING));
  return url.HostIsIPAddress() || net::IsLocalhost(url) ||
         !net::registry_controlled_domains::HostHasRegistryControlledDomain(
             host,
             net::registry_controlled_domains::EXCLUDE_UNKNOWN_REGISTRIES,
             net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES) ||
         host == "fritz.box" || host.ends_with(".fritz.box") ||
         host.ends_with(".home.arpa") || host.ends_with(".ts.net");
}

bool IsCut(int error) {
  return error == net::ERR_CONNECTION_RESET ||
         error == net::ERR_CONNECTION_CLOSED ||
         error == net::ERR_CONNECTION_TIMED_OUT ||
         error == net::ERR_TIMED_OUT || error == net::ERR_EMPTY_RESPONSE ||
         error == net::ERR_SSL_PROTOCOL_ERROR;
}

bool IsMissing(int error) {
  return error == net::ERR_NAME_NOT_RESOLVED ||
         error == net::ERR_NAME_RESOLUTION_FAILED ||
         error == net::ERR_DNS_TIMED_OUT ||
         error == net::ERR_DNS_SERVER_FAILURE;
}

class Names : public content::NavigationThrottle,
              public network::ResolveHostClientBase {
 public:
  explicit Names(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillFailRequest() override {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    const int error = handle->GetNetErrorCode();
    cut_ = IsCut(error);
    if (!cut_ && !IsMissing(error)) {
      Routes::Get().Forget(url.GetHost());
    }
    if (asked_ || !handle->IsInPrimaryMainFrame() || handle->IsPost() ||
        IsHome(url) ||
        Routes::Get().Has(
            url,
            handle->GetWebContents()->GetBrowserContext()->IsOffTheRecord()) ||
        (!cut_ && (!IsMissing(error) || Others().empty() ||
                   Routes::Get().Asks(handle->GetWebContents()
                                          ->GetBrowserContext()
                                          ->IsOffTheRecord()) ||
                   Routes::Get().Knows(url.GetHost())))) {
      return PROCEED;
    }
    asked_ = true;
    std::optional<net::DnsConfigOverrides> overrides;
    if (!cut_) {
      overrides.emplace();
      overrides->dns_over_https_config =
          net::DnsOverHttpsConfig::FromString(Others());
      overrides->secure_dns_mode = net::SecureDnsMode::kSecure;
    }
    handle->GetWebContents()
        ->GetPrimaryMainFrame()
        ->GetStoragePartition()
        ->GetNetworkContext()
        ->CreateHostResolver(overrides, resolver_.BindNewPipeAndPassReceiver());
    resolver_->ResolveHost(
        network::mojom::HostResolverHost::NewHostPortPair(
            net::HostPortPair::FromURL(url)),
        net::NetworkAnonymizationKey::CreateSameSite(net::SchemefulSite(url)),
        network::mojom::ResolveHostParameters::New(),
        client_.BindNewPipeAndPassRemote());
    late_.Start(FROM_HERE, kLongestAnswer,
                base::BindOnce(&Names::GiveUp, base::Unretained(this)));
    return DEFER;
  }

  const char* GetNameForLogging() override { return "Names"; }

 private:
  void OnComplete(int result,
                  const net::ResolveErrorInfo& info,
                  const net::AddressList& addresses,
                  const net::HostResolverEndpointResults& more) override {
    std::vector<net::IPAddress> found;
    if (result == net::OK) {
      for (const net::IPEndPoint& one : addresses) {
        if (found.size() < kMostAddresses &&
            one.address().IsPubliclyRoutable() &&
            std::ranges::find(found, one.address()) == found.end()) {
          found.push_back(one.address());
        }
      }
      if (cut_ && !found.empty()) {
        const net::IPAddress bad =
            navigation_handle()->GetSocketAddress().address();
        const auto at = std::ranges::find(found, bad);
        found.erase(at == found.end() ? found.begin() : at);
      }
    }
    if (found.empty()) {
      Routes::Get().Forget(navigation_handle()->GetURL().GetHost());
      GiveUp();
      return;
    }
    late_.Stop();
    client_.reset();
    Routes::Get().Learn(
        std::string(navigation_handle()->GetURL().GetHost()), std::move(found),
        base::BindOnce(&Names::Again, weak_.GetWeakPtr()));
  }

  void Again() {
    content::NavigationHandle* handle = navigation_handle();
    content::OpenURLParams params =
        content::OpenURLParams::FromNavigationHandle(handle);
    params.redirect_chain.clear();
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<content::WebContents> contents,
               const content::OpenURLParams& params) {
              if (contents) {
                contents->OpenURL(params, {});
              }
            },
            handle->GetWebContents()->GetWeakPtr(), std::move(params)));
    CancelDeferredNavigation(CANCEL_AND_IGNORE);
  }

  void GiveUp() {
    late_.Stop();
    client_.reset();
    resolver_.reset();
    Resume();
  }

  bool asked_ = false;
  bool cut_ = false;
  base::OneShotTimer late_;
  mojo::Remote<network::mojom::HostResolver> resolver_;
  mojo::Receiver<network::mojom::ResolveHostClient> client_{this};
  base::WeakPtrFactory<Names> weak_{this};
};

}

Routes& Routes::Get() {
  static base::NoDestructor<Routes> routes;
  return *routes;
}

void Routes::Add(network::mojom::NetworkContextParams* params, bool secret) {
  mojo::PendingRemote<network::mojom::CustomProxyConfigClient> client;
  params->custom_proxy_config_client_receiver =
      client.InitWithNewPipeAndPassReceiver();
  params->initial_custom_proxy_config = Config(secret);
  if (secret && !resolver_.empty()) {
    params->initial_custom_proxy_config->connect_tunnel_headers.SetHeader(
        "Kept-Resolver", resolver_);
  }
  (secret ? private_ : clients_).Add(std::move(client));
}

bool Routes::Server(std::string_view server,
                    std::string_view user,
                    std::string_view password) {
  net::ProxyServer next;
  if (!server.empty()) {
    next = net::ProxyUriToProxyServer(server, net::ProxyServer::SCHEME_INVALID);
    if (!next.is_valid() || next.is_quic() || user.size() > 255 ||
        password.size() > 255 || user.empty() != password.empty()) {
      return false;
    }
  }
  Renew();
  server_ = next;
  login_.clear();
  token_.clear();
  known_.reset();
  if (!user.empty() && server_.is_valid()) {
    if (server_.is_socks()) {
      const std::string message = base::StrCat(
          {std::string(1, '\x01'), std::string(1, static_cast<char>(user.size())),
           user, std::string(1, static_cast<char>(password.size())), password});
      login_ = base::StrCat({base::Base64Encode(message), ":",
                             server_.host_port_pair().ToString()});
    } else {
      token_ = base::StrCat(
          {"Basic ", base::Base64Encode(base::StrCat({user, ":", password}))});
      known_.emplace(base::UTF8ToUTF16(user), base::UTF8ToUTF16(password));
    }
  }
  if (!server_.is_valid()) {
    sites_.clear();
    timer_.Stop();
  }
  Send(base::DoNothing());
  return true;
}

bool Routes::Site(const GURL& site, int seconds) {
  const std::string name = SiteOf(site);
  if (name.empty() || (seconds > 0 && !server_.is_valid())) {
    return false;
  }
  if (sites_.contains(name) != (seconds > 0)) {
    Renew();
  }
  if (seconds > 0) {
    sites_[name] = {base::Seconds(seconds), base::TimeTicks::Now()};
    base::TimeDelta often = kLook;
    for (const auto& [other, stay] : sites_) {
      often = std::min(often, stay.after / 4);
    }
    timer_.Start(FROM_HERE, std::max(often, base::Seconds(1)), this,
                 &Routes::Look);
  } else {
    sites_.erase(name);
  }
  Send(base::DoNothing());
  return true;
}

bool Routes::Privately(std::string_view resolver, bool routed) {
  if ((routed && !server_.is_valid()) ||
      (!resolver.empty() && !net::DnsOverHttpsConfig::FromString(resolver))) {
    return false;
  }
  if (secret_ != routed) {
    Renew();
  }
  resolver_ = std::string(resolver);
  secret_ = routed;
  Send(base::DoNothing());
  return true;
}

bool Routes::Has(const GURL& url, bool secret) const {
  return (secret && secret_) || sites_.contains(SiteOf(url));
}

void Routes::Renew() {
  Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
    contents->GetController().GetBackForwardCache().Flush();
  }));
}

bool Routes::Shows(content::WebContents* contents) const {
  const bool secret = contents->GetBrowserContext()->IsOffTheRecord();
  return Has(contents->GetVisibleURL(), secret) ||
         Has(SourceOf(contents), secret);
}

bool Routes::Asks(bool secret) const {
  return secret && !resolver_.empty();
}

bool Routes::Covers(content::RenderFrameHost* frame) const {
  const std::optional<url::Origin>& top =
      frame->GetPendingIsolationInfoForSubresources().top_frame_origin();
  return Has(top ? top->GetURL() : GURL(),
             frame->GetBrowserContext()->IsOffTheRecord());
}

bool Routes::Knows(const std::string& host) const {
  const auto found = answers_.find(host);
  return found != answers_.end() &&
         found->second.until > base::TimeTicks::Now();
}

void Routes::Learn(const std::string& host,
                   std::vector<net::IPAddress> addresses,
                   base::OnceClosure done) {
  std::erase_if(answers_, [](const auto& one) {
    return one.second.until <= base::TimeTicks::Now();
  });
  if (answers_.size() >= kMostAnswers) {
    answers_.clear();
  }
  answers_[host] = {std::move(addresses), base::TimeTicks::Now() + kKept};
  if (!fading_.IsRunning()) {
    fading_.Start(FROM_HERE, kFade, this, &Routes::Fade);
  }
  Send(std::move(done));
}

void Routes::Forget(std::string_view host) {
  if (answers_.erase(std::string(host))) {
    Send(base::DoNothing());
  }
}

void Routes::Fade() {
  if (std::erase_if(answers_, [](const auto& one) {
        return one.second.until <= base::TimeTicks::Now();
      })) {
    Send(base::DoNothing());
  }
  if (answers_.empty()) {
    fading_.Stop();
  }
}

network::mojom::CustomProxyConfigPtr Routes::Config(bool secret) {
  auto config = network::mojom::CustomProxyConfig::New();
  const bool all = secret && secret_;
  if (all || (server_.is_valid() && !sites_.empty())) {
    config->rules.type = net::ProxyConfig::ProxyRules::Type::PROXY_LIST;
    config->rules.single_proxies.SetSingleProxyServer(
        server_.is_valid()
            ? server_
            : net::ProxyServer(net::ProxyServer::SCHEME_SOCKS5,
                               net::HostPortPair("127.0.0.1", kNowhere)));
    config->rules.reverse_bypass = !all;
    if (all) {
      config->rules.bypass_rules.AddRulesToSubtractImplicit();
      for (const char* home :
           {"localhost", "*.localhost", "127.0.0.1/8", "[::1]"}) {
        config->rules.bypass_rules.AddRuleFromString(home);
      }
    } else {
      for (const auto& [name, stay] : sites_) {
        config->rules.bypass_rules.AddRuleFromString(name);
      }
    }
    config->should_override_existing_config = true;
    config->allow_non_idempotent_methods = true;
    if (!token_.empty()) {
      config->connect_tunnel_headers.SetHeader("Proxy-Authorization", token_);
    }
  }
  if (!login_.empty()) {
    config->connect_tunnel_headers.SetHeader("Kept-Login", login_);
  }
  std::string names;
  for (const auto& [host, answer] : answers_) {
    if (answer.until > base::TimeTicks::Now()) {
      names += host;
      for (const net::IPAddress& one : answer.addresses) {
        names += "," + one.ToString();
      }
      names += ";";
    }
  }
  if (!names.empty()) {
    config->connect_tunnel_headers.SetHeader("Kept-Names", names);
  }
  return config;
}

bool Routes::Owns(const net::AuthChallengeInfo& challenge) const {
  return challenge.is_proxy && known_ && server_.is_valid() &&
         challenge.challenger.host() == server_.GetHost() &&
         challenge.challenger.port() == server_.GetPort();
}

void Routes::Send(base::OnceClosure done) {
  auto all = base::BarrierClosure(clients_.size() + private_.size(),
                                  std::move(done));
  for (auto& client : clients_) {
    client->OnCustomProxyConfigUpdated(
        Config(false), mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                           base::OnceClosure(all)));
  }
  for (auto& client : private_) {
    client->OnCustomProxyConfigUpdated(
        Config(true), mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                          base::OnceClosure(all)));
  }
  std::vector<EngineTab> tabs;
  Tab::ForEach(base::BindRepeating(
      [](std::vector<EngineTab>* tabs, content::WebContents* contents) {
        tabs->push_back(Tab::IdOf(contents));
      },
      &tabs));
  for (const EngineTab id : tabs) {
    if (Tab* tab = Tab::Find(id)) {
      tab->Guard(tab->web_contents()->GetVisibleURL());
      tab->Changed(EngineAddress);
    }
  }
}

void Routes::Look() {
  const base::TimeTicks now = base::TimeTicks::Now();
  Tab::ForEach(base::BindRepeating(
      [](std::map<std::string, Stay>* sites, base::TimeTicks now,
         content::WebContents* contents) {
        for (const GURL& url :
             {contents->GetLastCommittedURL(), SourceOf(contents)}) {
          const auto found = sites->find(SiteOf(url));
          if (found != sites->end()) {
            found->second.seen = now;
          }
        }
      },
      &sites_, now));
  if (std::erase_if(sites_, [&](const auto& one) {
        return now - one.second.seen >= one.second.after;
      })) {
    Send(base::DoNothing());
  }
  if (sites_.empty()) {
    timer_.Stop();
  }
}

void WatchNames(content::NavigationThrottleRegistry& registry) {
  registry.AddThrottle(std::make_unique<Names>(registry));
}

}

bool EngineRoute(EngineText server, EngineText user, EngineText password) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Routes::Get().Server(
      engine::View(server), engine::View(user), engine::View(password));
}

bool EnginePrivately(EngineText resolver, bool routed) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Routes::Get().Privately(engine::View(resolver), routed);
}

bool EngineRouteSite(EngineText site, int32_t seconds) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Routes::Get().Site(GURL(engine::View(site)), seconds);
}

bool EngineAskOthers(EngineText servers) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string text(engine::View(servers));
  if (!text.empty() && !net::DnsOverHttpsConfig::FromString(text)) {
    return false;
  }
  engine::Others() = text;
  return true;
}
