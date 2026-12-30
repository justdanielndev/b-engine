#include "engine/secure.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/web_contents.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/profile.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "net/base/url_util.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/is_potentially_trustworthy.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace engine {
namespace {

constexpr base::TimeDelta kPatience = base::Seconds(5);
constexpr base::TimeDelta kQuietPatience = base::Seconds(3);

struct State {
  EngineTab tab = 0;
  raw_ptr<content::NavigationHandle> handle = nullptr;
  std::set<std::string> tried;
  GURL plain;
  bool active = false;
  int error = net::OK;
};

std::map<int64_t, State>& States() {
  static base::NoDestructor<std::map<int64_t, State>> states;
  return *states;
}

std::set<std::string>& PlainOnly() {
  static base::NoDestructor<std::set<std::string>> hosts;
  return *hosts;
}

std::map<EngineTab, std::string>& Typed() {
  static base::NoDestructor<std::map<EngineTab, std::string>> hosts;
  return *hosts;
}

bool Asks(content::BrowserContext* context) {
  return Client::Get()->SecureFirst(context);
}

Trust& TrustOf(content::BrowserContext* context) {
  return static_cast<Profile*>(context)->trust();
}

bool IsPlain(const GURL& url, content::BrowserContext* context) {
  return url.SchemeIs(url::kHttpScheme) && !url.has_port() &&
         !url.HostIsIPAddress() && !net::IsLocalhost(url) &&
         !net::IsHostnameNonUnique(url.GetHost()) &&
         !TrustOf(context).IsHttpAllowedForHost(url.GetHost(), nullptr);
}

bool Upgradable(const GURL& url, content::BrowserContext* context) {
  return IsPlain(url, context) &&
         (Asks(context) || !PlainOnly().contains(url.GetHost()));
}

bool WorthPlain(int error) {
  switch (error) {
    case net::OK:
    case net::ERR_ABORTED:
    case net::ERR_BLOCKED_BY_CLIENT:
    case net::ERR_INTERNET_DISCONNECTED:
    case net::ERR_NAME_NOT_RESOLVED:
    case net::ERR_NETWORK_CHANGED:
      return false;
    default:
      return true;
  }
}

class Watch : public content::NavigationThrottle {
 public:
  explicit Watch(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry),
        id_(navigation_handle()->GetNavigationId()) {
    State& state = States()[id_];
    state.tab = Tab::IdOf(navigation_handle()->GetWebContents());
    state.handle = navigation_handle();
  }

  ~Watch() override {
    Forget(request_);
    States().erase(id_);
  }

  ThrottleCheckResult WillStartRequest() override {
    const GURL& url = navigation_handle()->GetURL();
    const auto typed = Typed().extract(States()[id_].tab);
    if (!typed.empty() && typed.mapped() == url.GetHost() &&
        Asks(context()) && IsPlain(url, context())) {
      return Later(net::OK);
    }
    return Exposes(false) && !Upgrades() ? Hold() : PROCEED;
  }

  ThrottleCheckResult WillRedirectRequest() override {
    State& state = States()[id_];
    const GURL& url = navigation_handle()->GetURL();
    if (state.active && url.SchemeIs(url::kHttpsScheme)) {
      navigation_handle()->SetNavigationTimeout(
          Asks(context()) ? kPatience : kQuietPatience);
      return PROCEED;
    }
    if (!state.tried.contains(url.GetHost()) || !IsPlain(url, context())) {
      state.active = false;
      navigation_handle()->CancelNavigationTimeout();
      return Exposes(true) ? Hold() : PROCEED;
    }
    state.active = false;
    navigation_handle()->CancelNavigationTimeout();
    if (!Asks(context()) && !FromForm()) {
      PlainOnly().insert(url.GetHost());
      return PROCEED;
    }
    if (Pesters()) {
      return CANCEL_AND_IGNORE;
    }
    return Later(state.error);
  }

  ThrottleCheckResult WillProcessResponse() override {
    States()[id_].active = false;
    return PROCEED;
  }

  const char* GetNameForLogging() override { return "Watch"; }

 private:
  content::BrowserContext* context() {
    return navigation_handle()->GetWebContents()->GetBrowserContext();
  }

  ThrottleCheckResult Later(int error) {
    StopClock(id_);
    Tab::Asked(navigation_handle());
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Watch::AskPlain, weak_.GetWeakPtr(), error));
    return DEFER;
  }

  bool Pesters() {
    const Tab* tab = Tab::Find(States()[id_].tab);
    return !tab || tab->Pesters(navigation_handle());
  }

  bool Upgrades() {
    return navigation_handle()->GetRequestMethod() == "GET" &&
           Upgradable(navigation_handle()->GetURL(), context());
  }

  bool FromForm() {
    content::NavigationHandle* handle = navigation_handle();
    const std::optional<url::Origin>& from = handle->GetInitiatorOrigin();
    return handle->IsFormSubmission() && from &&
           from->GetTupleOrPrecursorTupleIfOpaque().scheme() ==
               url::kHttpsScheme;
  }

  bool Exposes(bool redirect) {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    if (agreed_ || !FromForm() || !url.SchemeIs(url::kHttpScheme) ||
        network::IsUrlPotentiallyTrustworthy(url)) {
      return false;
    }
    if (!redirect) {
      return true;
    }
    const net::HttpResponseHeaders* headers = handle->GetResponseHeaders();
    const int code = headers ? headers->response_code() : 0;
    if (handle->IsPost()) {
      return code == net::HTTP_TEMPORARY_REDIRECT ||
             code == net::HTTP_PERMANENT_REDIRECT;
    }
    const std::vector<GURL>& chain = handle->GetRedirectChain();
    return handle->GetRequestMethod() == "GET" && !chain.empty() &&
           !chain.front().query().empty() && !url.query().empty();
  }

  ThrottleCheckResult Hold() {
    if (Pesters()) {
      return CANCEL_AND_IGNORE;
    }
    StopClock(id_);
    Tab::Asked(navigation_handle());
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Watch::AskForm, weak_.GetWeakPtr()));
    return DEFER;
  }

  void AskForm() {
    request_ =
        Ask(States()[id_].tab, EngineAskPlain,
            url::Origin::Create(navigation_handle()->GetURL()).Serialize(),
            "form",
            base::BindOnce(&Watch::FormAnswered, weak_.GetWeakPtr()));
  }

  void FormAnswered(bool yes, const std::string&) {
    Tab::Answered(navigation_handle()->GetWebContents(), yes);
    if (!yes) {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
      return;
    }
    agreed_ = true;
    Resume();
  }

  void AskPlain(int error) {
    request_ =
        Ask(States()[id_].tab, EngineAskPlain,
            url::Origin::Create(navigation_handle()->GetURL()).Serialize(),
            FromForm()          ? "form"
            : error == net::OK ? std::string()
                               : net::ErrorToShortString(error),
            base::BindOnce(&Watch::Answered, weak_.GetWeakPtr()));
  }

  void Answered(bool yes, const std::string&) {
    Tab::Answered(navigation_handle()->GetWebContents(), yes);
    if (yes) {
      agreed_ = true;
      TrustOf(context()).AllowHttpForHost(
          navigation_handle()->GetURL().GetHost(), nullptr);
      Resume();
    } else {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
    }
  }

  const int64_t id_;
  EngineRequest request_ = 0;
  bool agreed_ = false;
  base::WeakPtrFactory<Watch> weak_{this};
};

class Early : public content::NavigationThrottle {
 public:
  explicit Early(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "Early"; }

 private:
  ThrottleCheckResult Check() {
    return Upgradable(
               navigation_handle()->GetURL(),
               navigation_handle()->GetWebContents()->GetBrowserContext())
               ? CANCEL_AND_IGNORE
               : PROCEED;
  }
};

class Upgrader : public content::URLLoaderRequestInterceptor,
                 public network::mojom::URLLoader {
 public:
  explicit Upgrader(int64_t id) : id_(id) {}

 private:
  void MaybeCreateLoader(const network::ResourceRequest& request,
                         content::BrowserContext* context,
                         LoaderCallback callback) override {
    auto found = States().find(id_);
    if (found == States().end() || request.method != "GET" ||
        !Upgradable(request.url, context) ||
        !found->second.tried.insert(request.url.GetHost()).second) {
      std::move(callback).Run({});
      return;
    }
    found->second.plain = request.url;
    found->second.active = true;
    GURL::Replacements secure;
    secure.SetSchemeStr(url::kHttpsScheme);
    std::move(callback).Run(
        base::BindOnce(&Upgrader::Begin, weak_.GetWeakPtr(),
                       request.url.ReplaceComponents(secure)));
  }

  bool MaybeCreateLoaderForResponse(
      const network::URLLoaderCompletionStatus& status,
      const network::ResourceRequest& request,
      network::mojom::URLResponseHeadPtr* head,
      mojo::ScopedDataPipeConsumerHandle* body,
      mojo::PendingReceiver<network::mojom::URLLoaderClient>* receiver,
      blink::ThrottlingURLLoader* loader) override {
    auto found = States().find(id_);
    if (found == States().end() || !found->second.active ||
        !WorthPlain(status.error_code)) {
      return false;
    }
    found->second.active = false;
    found->second.error = status.error_code;
    client_.reset();
    *receiver = client_.BindNewPipeAndPassReceiver();
    Send(found->second.plain, request);
    return true;
  }

  void Begin(const GURL& url,
             const network::ResourceRequest& request,
             mojo::PendingReceiver<network::mojom::URLLoader> receiver,
             mojo::PendingRemote<network::mojom::URLLoaderClient> client) {
    receiver_.reset();
    client_.reset();
    receiver_.Bind(std::move(receiver));
    client_.Bind(std::move(client));
    Send(url, request);
  }

  void Send(const GURL& url, const network::ResourceRequest& request) {
    auto head = network::mojom::URLResponseHead::New();
    head->headers = net::HttpResponseHeaders::TryToCreate(
        "HTTP/1.1 307 Temporary Redirect\r\nLocation: " + url.spec() +
        "\r\n\r\n");
    head->encoded_data_length = 0;
    head->request_start = head->response_start = base::TimeTicks::Now();
    client_->OnReceiveRedirect(
        net::RedirectInfo::ComputeRedirectInfo(
            request.method, request.url, request.site_for_cookies,
            request.update_first_party_url_on_redirect
                ? net::RedirectInfo::FirstPartyURLPolicy::
                      UPDATE_URL_ON_REDIRECT
                : net::RedirectInfo::FirstPartyURLPolicy::NEVER_CHANGE_URL,
            request.referrer_policy, request.referrer.spec(),
            request.request_initiator, 307, url, std::nullopt, false),
        std::move(head));
  }

  void FollowRedirect(network::HttpRequestHeadersUpdateParams headers,
                      const std::optional<GURL>& url) override {}
  void SetPriority(net::RequestPriority priority, int32_t within) override {}

  const int64_t id_;
  mojo::Receiver<network::mojom::URLLoader> receiver_{this};
  mojo::Remote<network::mojom::URLLoaderClient> client_;
  base::WeakPtrFactory<Upgrader> weak_{this};
};

}

void WatchNavigation(content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (handle.IsInPrimaryMainFrame() && Tab::IdOf(handle.GetWebContents())) {
    registry.AddThrottle(std::make_unique<Watch>(registry));
  } else if (handle.IsInOutermostMainFrame()) {
    registry.AddThrottle(std::make_unique<Early>(registry));
  }
}

void StopClock(int64_t navigation) {
  const auto found = States().find(navigation);
  if (found != States().end() && found->second.active) {
    found->second.handle->CancelNavigationTimeout();
  }
}

void StopClock(EngineTab tab, std::string_view host) {
  for (const auto& [id, state] : States()) {
    if (state.tab == tab && state.handle->GetURL().host() == host) {
      StopClock(id);
    }
  }
}

void ForgetTyped(EngineTab tab) {
  Typed().erase(tab);
}

void KeepPlain(EngineTab tab, const GURL& url) {
  content::BrowserContext* context =
      Tab::Find(tab)->web_contents()->GetBrowserContext();
  if (!IsPlain(url, context)) {
    return;
  }
  if (Asks(context)) {
    Typed()[tab] = url.GetHost();
  } else {
    PlainOnly().insert(url.GetHost());
  }
}

bool IsPlainOnly(const GURL& url) {
  return PlainOnly().contains(url.GetHost());
}

std::unique_ptr<content::URLLoaderRequestInterceptor> Upgrade(
    int64_t navigation) {
  return std::make_unique<Upgrader>(navigation);
}

bool Upgrading(content::WebContents* contents) {
  const EngineTab tab = Tab::IdOf(contents);
  for (const auto& [id, state] : States()) {
    if (state.tab == tab && state.active) {
      return true;
    }
  }
  return false;
}

}
