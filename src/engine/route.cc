#include "engine/route.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/barrier_callback.h"
#include "base/barrier_closure.h"
#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/back_forward_cache.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/address_list.h"
#include "net/base/host_port_pair.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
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
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resolve_host_client_base.h"
#include "services/network/public/mojom/clear_data_filter.mojom.h"
#include "services/network/public/mojom/host_resolver.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/tcp_socket.mojom.h"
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
constexpr size_t kMostKin = 3;
constexpr int kMostAgain = 3;
constexpr size_t kMostWorked = 24;
constexpr size_t kMostRanges = 1000;
constexpr size_t kMostNames = 3;
constexpr base::TimeDelta kSlow = base::Seconds(4);
constexpr base::TimeDelta kLongestProbe = base::Seconds(3);
constexpr uint16_t kNowhere = 9;
constexpr base::TimeDelta kLift = base::Milliseconds(100);

std::string& Others() {
  static base::NoDestructor<std::string> others;
  return *others;
}

base::FilePath Marker() {
  return Folder().Append("Routed");
}

void Mark(bool on) {
  static base::NoDestructor<scoped_refptr<base::SequencedTaskRunner>> disk(
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN}));
  (*disk)->PostTask(FROM_HERE, base::BindOnce(
                                   [](const base::FilePath& file, bool on) {
                                     if (on) {
                                       base::WriteFile(file, "");
                                     } else {
                                       base::DeleteFile(file);
                                     }
                                   },
                                   Marker(), on));
}

GURL Undotted(const GURL& url) {
  const std::string host(url.GetHost());
  if (host.size() < 2 || !host.ends_with('.')) {
    return url;
  }
  const std::string bare = host.substr(0, host.size() - 1);
  GURL::Replacements change;
  change.SetHostStr(bare);
  return url.ReplaceComponents(change);
}

std::string SiteOf(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS()
             ? std::string(base::TrimString(
                   net::SchemefulSite(Undotted(url)).GetURL().GetHost(), ".",
                   base::TRIM_TRAILING))
             : std::string();
}

template <typename Sites>
auto Marked(Sites& sites, std::string_view name) {
  for (;;) {
    const auto found = sites.find(std::string(name));
    const size_t dot = name.find('.');
    if (found != sites.end() || dot == std::string_view::npos) {
      return found;
    }
    name.remove_prefix(dot + 1);
  }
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
         error == net::ERR_SSL_PROTOCOL_ERROR || net::IsCertificateError(error);
}

bool IsMissing(int error) {
  return error == net::ERR_NAME_NOT_RESOLVED ||
         error == net::ERR_NAME_RESOLUTION_FAILED ||
         error == net::ERR_DNS_TIMED_OUT ||
         error == net::ERR_DNS_SERVER_FAILURE;
}

class Lookup : public network::ResolveHostClientBase {
 public:
  Lookup(network::mojom::NetworkContext* network,
         const std::string& name,
         base::OnceCallback<void(std::vector<net::IPAddress>)> done)
      : done_(std::move(done)) {
    network->CreateHostResolver(std::nullopt,
                                resolver_.BindNewPipeAndPassReceiver());
    resolver_->ResolveHost(
        network::mojom::HostResolverHost::NewHostPortPair(
            net::HostPortPair(name, 443)),
        net::NetworkAnonymizationKey::CreateSameSite(
            net::SchemefulSite(GURL("https://" + name))),
        network::mojom::ResolveHostParameters::New(),
        client_.BindNewPipeAndPassRemote());
    late_.Start(FROM_HERE, kLongestAnswer,
                base::BindOnce(&Lookup::Finish, base::Unretained(this),
                               std::vector<net::IPAddress>()));
  }

 private:
  void OnComplete(int result,
                  const net::ResolveErrorInfo& info,
                  const net::AddressList& addresses,
                  const net::HostResolverEndpointResults& more) override {
    std::vector<net::IPAddress> found;
    if (result == net::OK) {
      for (const net::IPEndPoint& one : addresses) {
        found.push_back(one.address());
      }
    }
    Finish(std::move(found));
  }

  void Finish(std::vector<net::IPAddress> found) {
    late_.Stop();
    client_.reset();
    if (done_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(done_), std::move(found)));
    }
  }

  base::OnceCallback<void(std::vector<net::IPAddress>)> done_;
  base::OneShotTimer late_;
  mojo::Remote<network::mojom::HostResolver> resolver_;
  mojo::Receiver<network::mojom::ResolveHostClient> client_{this};
};

class Names : public content::NavigationThrottle,
              public network::ResolveHostClientBase {
 public:
  explicit Names(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override {
    Watch();
    return PROCEED;
  }

  ThrottleCheckResult WillRedirectRequest() override {
    Watch();
    return PROCEED;
  }

  ThrottleCheckResult WillProcessResponse() override {
    content::NavigationHandle* handle = navigation_handle();
    Reset();
    const net::HttpResponseHeaders* headers = handle->GetResponseHeaders();
    const net::IPAddress address = handle->GetSocketAddress().address();
    const std::string host = handle->GetURL().GetHost();
    if (!headers || !May()) {
      return PROCEED;
    }
    if (Routes::Get().Lent(host)) {
      if (headers->response_code() != net::HTTP_FORBIDDEN) {
        return PROCEED;
      }
      std::vector<net::IPAddress> left = Routes::Get().Left(host, address);
      if (left.empty()) {
        Routes::Get().Forget(host);
        return PROCEED;
      }
      Routes::Get().Learn(host, std::move(left), true,
                          base::BindOnce(&Names::Leave, weak_.GetWeakPtr()));
      return DEFER;
    }
    if (headers->response_code() < 400 &&
        !handle->GetWebContents()->GetBrowserContext()->IsOffTheRecord()) {
      Routes::Get().Worked(address);
    }
    return PROCEED;
  }

  ThrottleCheckResult WillFailRequest() override {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    const int error = handle->GetNetErrorCode();
    Reset();
    faked_ = net::IsCertificateError(error);
    if (faked_ && Routes::Get().IsHonest(url.GetHost())) {
      return PROCEED;
    }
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
    Resolve();
    return DEFER;
  }

  const char* GetNameForLogging() override { return "Names"; }

 private:
  class Probes {
   public:
    Probes(network::mojom::NetworkContext* network,
           const std::vector<net::IPAddress>& addresses,
           uint16_t port,
           base::OnceCallback<void(std::set<net::IPAddress>)> done)
        : left_(addresses.size()), done_(std::move(done)) {
      late_.Start(FROM_HERE, kLongestProbe,
                  base::BindOnce(&Probes::Finish, base::Unretained(this)));
      for (const net::IPAddress& one : addresses) {
        network->CreateTCPConnectedSocket(
            std::nullopt, net::AddressList(net::IPEndPoint(one, port)),
            nullptr, net::MutableNetworkTrafficAnnotationTag(),
            sockets_.emplace_back().BindNewPipeAndPassReceiver(),
            mojo::NullRemote(),
            base::BindOnce(
                [](base::WeakPtr<Probes> probes, net::IPAddress address,
                   int result, const std::optional<net::IPEndPoint>& here,
                   const std::optional<net::IPEndPoint>& there,
                   mojo::ScopedDataPipeConsumerHandle in,
                   mojo::ScopedDataPipeProducerHandle out) {
                  if (probes) {
                    probes->Heard(address, result == net::OK);
                  }
                },
                weak_.GetWeakPtr(), one));
      }
    }

   private:
    void Heard(const net::IPAddress& address, bool good) {
      if (good) {
        good_.insert(address);
      }
      if (!--left_) {
        Finish();
      }
    }

    void Finish() {
      late_.Stop();
      weak_.InvalidateWeakPtrs();
      if (done_) {
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(std::move(done_), std::move(good_)));
      }
    }

    size_t left_;
    base::OnceCallback<void(std::set<net::IPAddress>)> done_;
    std::set<net::IPAddress> good_;
    std::vector<mojo::Remote<network::mojom::TCPConnectedSocket>> sockets_;
    base::OneShotTimer late_;
    base::WeakPtrFactory<Probes> weak_{this};
  };

  void Leave() {
    Network()->CloseIdleConnections(
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(
            base::BindOnce(&Names::Again, weak_.GetWeakPtr())));
  }

  bool Secret() {
    return navigation_handle()
        ->GetWebContents()
        ->GetBrowserContext()
        ->IsOffTheRecord();
  }

  using Found = base::OnceCallback<void(std::vector<net::IPAddress>)>;

  void Borrow(const std::vector<net::IPAddress>& bad, Found done) {
    std::vector<net::IPAddress> found = Routes::Get().KinOf(bad);
    const std::vector<std::string> names =
        found.empty() ? Routes::Get().LendersOf(bad, Secret())
                      : std::vector<std::string>();
    if (names.empty()) {
      std::move(done).Run(std::move(found));
      return;
    }
    const auto each =
        base::BarrierCallback<std::vector<net::IPAddress>>(
            names.size(),
            base::BindOnce(&Names::Borrowed, weak_.GetWeakPtr(), bad,
                           std::move(done)));
    for (const std::string& name : names) {
      lookups_.push_back(std::make_unique<Lookup>(Network(), name, each));
    }
  }

  void Borrowed(const std::vector<net::IPAddress>& bad,
                Found done,
                std::vector<std::vector<net::IPAddress>> all) {
    lookups_.clear();
    std::vector<net::IPAddress> found;
    if (May()) {
      for (const std::vector<net::IPAddress>& one : all) {
        const std::vector<net::IPAddress> good = Routes::Get().Within(bad, one);
        if (!good.empty() && !std::ranges::contains(found, good.front())) {
          found.push_back(good.front());
        }
      }
      if (!Secret()) {
        Routes::Get().Lend(bad, found);
      }
    }
    std::move(done).Run(std::move(found));
  }

  bool May() {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    return handle->IsInPrimaryMainFrame() && !handle->IsPost() &&
           url.SchemeIsHTTPOrHTTPS() && !IsHome(url) &&
           !Routes::Get().Has(
               url,
               handle->GetWebContents()->GetBrowserContext()->IsOffTheRecord());
  }

  void Reset() {
    slow_.Stop();
    late_.Stop();
    probes_.reset();
    lookups_.clear();
    client_.reset();
    resolver_.reset();
    weak_.InvalidateWeakPtrs();
    silent_ = false;
  }

  void Watch() {
    Reset();
    if (May() &&
        !Routes::Get().Knows(navigation_handle()->GetURL().GetHost())) {
      slow_.Start(FROM_HERE, kSlow,
                  base::BindOnce(&Names::Slow, base::Unretained(this)));
    }
  }

  void Slow() {
    cut_ = true;
    silent_ = true;
    Resolve();
  }

  network::mojom::NetworkContext* Network() {
    return navigation_handle()
        ->GetWebContents()
        ->GetPrimaryMainFrame()
        ->GetStoragePartition()
        ->GetNetworkContext();
  }

  void Resolve() {
    const GURL& url = navigation_handle()->GetURL();
    client_.reset();
    resolver_.reset();
    std::optional<net::DnsConfigOverrides> overrides;
    if (!cut_) {
      overrides.emplace();
      overrides->dns_over_https_config =
          net::DnsOverHttpsConfig::FromString(Others());
      overrides->secure_dns_mode = net::SecureDnsMode::kSecure;
    }
    Network()->CreateHostResolver(overrides,
                                  resolver_.BindNewPipeAndPassReceiver());
    resolver_->ResolveHost(
        network::mojom::HostResolverHost::NewHostPortPair(
            net::HostPortPair::FromURL(url)),
        net::NetworkAnonymizationKey::CreateSameSite(net::SchemefulSite(url)),
        network::mojom::ResolveHostParameters::New(),
        client_.BindNewPipeAndPassRemote());
    late_.Start(FROM_HERE, kLongestAnswer,
                base::BindOnce(&Names::GiveUp, base::Unretained(this)));
  }

  void OnComplete(int result,
                  const net::ResolveErrorInfo& info,
                  const net::AddressList& addresses,
                  const net::HostResolverEndpointResults& more) override {
    std::vector<net::IPAddress> found;
    std::vector<net::IPAddress> known;
    if (result == net::OK) {
      for (const net::IPEndPoint& one : addresses) {
        if (found.size() < kMostAddresses &&
            one.address().IsPubliclyRoutable() &&
            std::ranges::find(found, one.address()) == found.end()) {
          found.push_back(one.address());
        }
      }
      if (silent_) {
        late_.Stop();
        client_.reset();
        const std::vector<net::IPAddress> kin = Routes::Get().KinOf(found);
        Probe(std::move(found), kin, kin.empty());
        return;
      }
      if (cut_ && !found.empty()) {
        known = found;
        const net::IPAddress bad =
            navigation_handle()->GetSocketAddress().address();
        const auto at = std::ranges::find(found, bad);
        found.erase(at == found.end() ? found.begin() : at);
      }
    }
    const bool lent =
        Routes::Get().Lent(navigation_handle()->GetURL().GetHost());
    if (cut_ && found.empty() && !lent) {
      late_.Stop();
      client_.reset();
      Borrow(known,
             base::BindOnce(&Names::Use, weak_.GetWeakPtr(), true));
      return;
    }
    Use(lent, std::move(found));
  }

  void Use(bool lent, std::vector<net::IPAddress> found) {
    const std::string host = navigation_handle()->GetURL().GetHost();
    if (found.empty()) {
      Routes::Get().Forget(host);
      GiveUp();
      return;
    }
    late_.Stop();
    client_.reset();
    Routes::Get().Learn(host, std::move(found), lent,
                        base::BindOnce(&Names::Again, weak_.GetWeakPtr()));
  }

  void Probe(std::vector<net::IPAddress> own,
             std::vector<net::IPAddress> kin,
             bool may_borrow) {
    if (own.empty()) {
      return;
    }
    std::vector<net::IPAddress> all = own;
    all.insert(all.end(), kin.begin(), kin.end());
    probes_ = std::make_unique<Probes>(
        Network(), all, navigation_handle()->GetURL().EffectiveIntPort(),
        base::BindOnce(&Names::Probed, weak_.GetWeakPtr(), all, own.size(),
                       may_borrow));
  }

  void Probed(std::vector<net::IPAddress> all,
              size_t own,
              bool may_borrow,
              std::set<net::IPAddress> good) {
    if (!probes_) {
      return;
    }
    probes_.reset();
    const auto first = [&](bool six) {
      const auto end = all.begin() + own;
      const auto at = std::ranges::find_if(
          all.begin(), end,
          [&](const net::IPAddress& one) { return one.IsIPv6() == six; });
      return at != end && good.contains(*at);
    };
    if (first(true) || first(false)) {
      return;
    }
    std::vector<net::IPAddress> found;
    bool lent = false;
    for (size_t at = 0; at < all.size(); ++at) {
      if (at == own && found.empty()) {
        lent = true;
      }
      if (good.contains(all[at]) && (at < own || lent)) {
        found.push_back(all[at]);
      }
    }
    if (found.empty() && may_borrow) {
      all.resize(own);
      Borrow(all, base::BindOnce(&Names::ProbeKin, weak_.GetWeakPtr(), all));
      return;
    }
    if (!found.empty()) {
      Routes::Get().Learn(navigation_handle()->GetURL().GetHost(),
                          std::move(found), lent,
                          base::BindOnce(&Names::Again, weak_.GetWeakPtr()));
    }
  }

  void ProbeKin(std::vector<net::IPAddress> own,
                std::vector<net::IPAddress> kin) {
    if (!kin.empty()) {
      Probe(std::move(own), std::move(kin), false);
    }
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
    if (!silent_) {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
    }
  }

  void GiveUp() {
    late_.Stop();
    client_.reset();
    resolver_.reset();
    if (silent_) {
      return;
    }
    if (faked_) {
      Routes::Get().Honest(navigation_handle()->GetURL().GetHost());
      Again();
      return;
    }
    Resume();
  }

  bool asked_ = false;
  bool cut_ = false;
  bool faked_ = false;
  bool silent_ = false;
  base::OneShotTimer slow_;
  std::unique_ptr<Probes> probes_;
  std::vector<std::unique_ptr<Lookup>> lookups_;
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
  if (!secret && !heard_) {
    held_ = base::PathExists(Marker());
    heard_ = !held_;
  }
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
    if (!next.is_valid() || next.is_quic() ||
        next.scheme() == net::ProxyServer::SCHEME_SOCKS4 || user.size() > 255 ||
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
    if (!sites_.empty() || held_) {
      Mark(false);
    }
    Hear();
    sites_.clear();
    timer_.Stop();
    Close();
    return true;
  }
  Send(base::BindOnce(&Routes::Retry, base::Unretained(this)));
  return true;
}

bool Routes::Site(const GURL& site, int seconds) {
  const std::string name = SiteOf(site);
  if (name.empty() || (seconds > 0 && !server_.is_valid())) {
    return false;
  }
  const bool fresh = seconds > 0 && !sites_.contains(name);
  if (fresh || (seconds <= 0 && sites_.contains(name))) {
    Renew();
  }
  if (seconds > 0) {
    if (sites_.empty()) {
      Mark(true);
    }
    if (held_) {
      lifts_.Start(FROM_HERE, kLift, this, &Routes::Lift);
    }
    std::set<EngineTab> before = fresh ? Covered() : std::set<EngineTab>();
    sites_[name] = {base::Seconds(seconds), base::TimeTicks::Now()};
    base::TimeDelta often = kLook;
    for (const auto& [other, stay] : sites_) {
      often = std::min(often, stay.after / 4);
    }
    timer_.Start(FROM_HERE, std::max(often, base::Seconds(1)), this,
                 &Routes::Look);
    Send(fresh ? base::BindOnce(&Routes::Turn, base::Unretained(this),
                                std::move(before))
               : base::DoNothing());
    return true;
  }
  if (sites_.erase(name) && sites_.empty()) {
    Mark(false);
  }
  Close();
  return true;
}

void Routes::Hear() {
  heard_ = true;
  held_ = false;
  lifts_.Stop();
}

void Routes::Lift() {
  const bool held = held_;
  Hear();
  if (held) {
    Send(base::DoNothing());
  }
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
  std::set<EngineTab> before = Covered();
  const bool was = std::exchange(secret_, routed);
  if (was && !routed) {
    Close();
    return true;
  }
  Send(was == routed ? base::DoNothing()
                     : base::BindOnce(&Routes::Turn, base::Unretained(this),
                                      std::move(before)));
  return true;
}

bool Routes::Has(const GURL& url, bool secret) const {
  return (secret && secret_) || Marked(sites_, SiteOf(url)) != sites_.end();
}

std::set<EngineTab> Routes::Covered() const {
  std::set<EngineTab> tabs;
  Tab::ForEach(base::BindRepeating(
      [](const Routes* routes, std::set<EngineTab>* tabs,
         content::WebContents* contents) {
        if (routes->Shows(contents)) {
          tabs->insert(Tab::IdOf(contents));
        }
      },
      this, &tabs));
  return tabs;
}

void Routes::Turn(std::set<EngineTab> before) {
  for (const EngineTab id : Covered()) {
    if (Tab* tab = before.contains(id) ? nullptr : Tab::Find(id)) {
      tab->Afresh(false);
    }
  }
}

void Routes::Retry() {
  for (const EngineTab id : Covered()) {
    if (Tab* tab = Tab::Find(id)) {
      tab->Afresh(true);
    }
  }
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
  return Has(top ? top->GetTupleOrPrecursorTupleIfOpaque().GetURL() : GURL(),
             frame->GetBrowserContext()->IsOffTheRecord());
}

bool Routes::Knows(const std::string& host) const {
  const auto found = answers_.find(host);
  return found != answers_.end() &&
         found->second.until > base::TimeTicks::Now();
}

void Routes::Learn(const std::string& host,
                   std::vector<net::IPAddress> addresses,
                   bool lent,
                   base::OnceClosure done) {
  if (host.find_first_of(",;\r\n") != std::string::npos) {
    std::move(done).Run();
    return;
  }
  std::erase_if(answers_, [](const auto& one) {
    return one.second.until <= base::TimeTicks::Now();
  });
  if (answers_.size() >= kMostAnswers) {
    answers_.clear();
  }
  Answer& answer = answers_[host];
  const int again = answer.addresses == addresses ? answer.again : 0;
  answer = {std::move(addresses), base::TimeTicks::Now() + kKept, lent, again};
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

bool Routes::Lent(const std::string& host) const {
  const auto found = answers_.find(host);
  return found != answers_.end() && found->second.lent;
}

std::vector<net::IPAddress> Routes::Left(const std::string& host,
                                         const net::IPAddress& bad) {
  std::vector<net::IPAddress> left;
  if (const auto found = answers_.find(host); found != answers_.end()) {
    left = found->second.addresses;
    const auto at = std::ranges::find(left, bad);
    if (at == left.end() && found->second.again < kMostAgain) {
      ++found->second.again;
      return left;
    }
    left.erase(at == left.end() ? left.begin() : at);
  }
  return left;
}

bool Routes::Kin(std::string_view ranges) {
  std::vector<Family> next;
  size_t count = 0;
  for (std::string_view line :
       base::SplitStringPiece(ranges, "\n", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    Family& group = next.emplace_back();
    for (std::string_view one :
         base::SplitStringPiece(line, " ", base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      net::IPAddress address;
      size_t length = 0;
      if (one.starts_with('=')) {
        const std::string name(one.substr(1));
        const GURL url("https://" + name);
        if (group.names.size() >= kMostNames || !url.is_valid() ||
            url.GetHost() != name || IsHome(url)) {
          return false;
        }
        group.names.push_back(name);
        continue;
      }
      if (++count > kMostRanges ||
          !net::ParseCIDRBlock(one, &address, &length)) {
        return false;
      }
      group.ranges.emplace_back(std::move(address), length);
    }
  }
  kin_ = std::move(next);
  worked_.clear();
  given_.clear();
  return true;
}

bool Routes::In(const Family& family, const net::IPAddress& one) {
  return std::ranges::any_of(family.ranges, [&](const auto& range) {
    return net::IPAddressMatchesPrefix(one, range.first, range.second);
  });
}

bool Routes::Hit(const Family& family,
                 const std::vector<net::IPAddress>& bad) {
  return std::ranges::any_of(
      bad, [&](const net::IPAddress& one) { return In(family, one); });
}

std::vector<net::IPAddress> Routes::Within(
    const std::vector<net::IPAddress>& bad,
    const std::vector<net::IPAddress>& found) const {
  std::vector<net::IPAddress> good;
  for (const net::IPAddress& one : found) {
    if (good.size() < kMostKin && one.IsPubliclyRoutable() &&
        !std::ranges::contains(bad, one) &&
        !std::ranges::contains(good, one) &&
        std::ranges::any_of(kin_, [&](const Family& family) {
          return Hit(family, bad) && In(family, one);
        })) {
      good.push_back(one);
    }
  }
  return good;
}

std::vector<net::IPAddress> Routes::KinOf(
    const std::vector<net::IPAddress>& bad) const {
  std::vector<net::IPAddress> all = worked_;
  all.insert(all.end(), given_.begin(), given_.end());
  return Within(bad, all);
}

std::vector<std::string> Routes::LendersOf(
    const std::vector<net::IPAddress>& bad,
    bool secret) const {
  const base::TimeTicks now = base::TimeTicks::Now();
  for (const Family& family : kin_) {
    if (!family.names.empty() && Hit(family, bad) &&
        (secret || family.failed.is_null() || now - family.failed > kFade)) {
      return family.names;
    }
  }
  return {};
}

void Routes::Lend(const std::vector<net::IPAddress>& bad,
                  const std::vector<net::IPAddress>& addresses) {
  if (addresses.empty()) {
    for (Family& family : kin_) {
      if (Hit(family, bad)) {
        family.failed = base::TimeTicks::Now();
      }
    }
  }
  for (const net::IPAddress& one : addresses) {
    if (!std::ranges::contains(given_, one)) {
      given_.insert(given_.begin(), one);
    }
  }
  given_.resize(std::min(given_.size(), kMostWorked));
}

void Routes::Worked(const net::IPAddress& address) {
  if (kin_.empty() || !address.IsPubliclyRoutable()) {
    return;
  }
  std::erase(worked_, address);
  worked_.insert(worked_.begin(), address);
  if (worked_.size() > kMostWorked) {
    worked_.pop_back();
  }
}

bool Routes::IsHonest(const std::string& host) const {
  const auto found = honest_.find(host);
  return found != honest_.end() && found->second > base::TimeTicks::Now();
}

void Routes::Honest(const std::string& host) {
  std::erase_if(honest_, [](const auto& one) {
    return one.second <= base::TimeTicks::Now();
  });
  honest_[host] = base::TimeTicks::Now() + kKept;
}

bool Routes::Doubts(content::WebContents* contents, const GURL& url) const {
  content::NavigationEntry* entry =
      contents->GetController().GetPendingEntry();
  return !IsHome(url) && !IsHonest(url.GetHost()) &&
         !Has(url, contents->GetBrowserContext()->IsOffTheRecord()) &&
         !(entry && entry->GetHasPostData());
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
  const bool held = !secret && held_;
  const bool all = (secret && secret_) || held;
  if (all || (server_.is_valid() && !sites_.empty())) {
    config->rules.type = net::ProxyConfig::ProxyRules::Type::PROXY_LIST;
    config->rules.single_proxies.SetSingleProxyServer(
        server_.is_valid() && !held
            ? server_
            : net::ProxyServer(net::ProxyServer::SCHEME_SOCKS5,
                               net::HostPortPair("127.0.0.1", kNowhere)));
    config->rules.reverse_bypass = !all;
    if (all) {
      config->rules.bypass_rules.AddRulesToSubtractImplicit();
      for (const char* home :
           {"localhost", "*.localhost", "127.0.0.1/8", "[::1]"}) {
        if (!held) {
          config->rules.bypass_rules.AddRuleFromString(home);
        }
      }
    } else {
      for (const auto& [name, stay] : sites_) {
        config->rules.bypass_rules.AddRuleFromString(name);
        config->rules.bypass_rules.AddRuleFromString("." + name);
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

void Routes::Close() {
  for (const bool secret : {false, true}) {
    if ((secret ? private_ : clients_).empty()) {
      continue;
    }
    if (content::BrowserContext* profile = Client::Get()->profile(secret)) {
      profile->ForEachLoadedStoragePartition(
          [](content::StoragePartition* partition) {
            network::mojom::NetworkContext* web =
                partition->GetNetworkContext();
            web->ClearReportingCacheReports(nullptr, base::DoNothing());
            web->ClearReportingCacheClients(nullptr, base::DoNothing());
            web->ClearNetworkErrorLogging(nullptr, base::DoNothing());
          });
    }
  }
  Send(base::DoNothing());
}

void Routes::Look() {
  const base::TimeTicks now = base::TimeTicks::Now();
  Tab::ForEach(base::BindRepeating(
      [](std::map<std::string, Stay>* sites, base::TimeTicks now,
         content::WebContents* contents) {
        for (const GURL& url :
             {contents->GetLastCommittedURL(), SourceOf(contents)}) {
          const auto found = Marked(*sites, SiteOf(url));
          if (found != sites->end()) {
            found->second.seen = now;
          }
        }
      },
      &sites_, now));
  if (std::erase_if(sites_, [&](const auto& one) {
        return now - one.second.seen >= one.second.after;
      })) {
    Close();
  }
  if (sites_.empty()) {
    Mark(false);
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

bool EngineKin(EngineText ranges) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  return engine::Routes::Get().Kin(engine::View(ranges));
}
