#include "engine/fence.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/render_frame_host.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "extensions/common/constants.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/early_hints.mojom.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kMostHosts = 500;

using Hosts = std::set<std::string, std::less<>>;

std::map<std::string, Hosts>& Limits() {
  static base::NoDestructor<std::map<std::string, Hosts>> all;
  return *all;
}

class Hop : public network::mojom::URLLoaderClient {
 public:
  static mojo::PendingRemote<network::mojom::URLLoaderClient> Before(
      const url::Origin& addon,
      mojo::PendingRemote<network::mojom::URLLoaderClient> to) {
    mojo::PendingRemote<network::mojom::URLLoaderClient> through;
    auto* hop = new Hop(addon, std::move(to));
    hop->receiver_.Bind(through.InitWithNewPipeAndPassReceiver());
    hop->receiver_.set_disconnect_handler(
        base::BindOnce(&Hop::Over, base::Unretained(hop)));
    return through;
  }

 private:
  Hop(const url::Origin& addon,
      mojo::PendingRemote<network::mojom::URLLoaderClient> to)
      : addon_(addon), to_(std::move(to)) {
    to_.set_disconnect_handler(
        base::BindOnce(&Hop::Over, base::Unretained(this)));
  }
  ~Hop() override = default;

  void Over() { delete this; }

  void OnReceiveEarlyHints(
      network::mojom::EarlyHintsPtr hints) override {
    to_->OnReceiveEarlyHints(std::move(hints));
  }
  void OnReceiveResponse(
      network::mojom::URLResponseHeadPtr head,
      mojo::ScopedDataPipeConsumerHandle body,
      std::optional<mojo_base::BigBuffer> metadata) override {
    to_->OnReceiveResponse(std::move(head), std::move(body),
                           std::move(metadata));
  }
  void OnReceiveRedirect(const net::RedirectInfo& next,
                         network::mojom::URLResponseHeadPtr head) override {
    if (MayReach(addon_, next.new_url)) {
      to_->OnReceiveRedirect(next, std::move(head));
      return;
    }
    to_->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
    Over();
  }
  void OnUploadProgress(int64_t at,
                        int64_t whole,
                        OnUploadProgressCallback heard) override {
    to_->OnUploadProgress(at, whole, std::move(heard));
  }
  void OnTransferSizeUpdated(int32_t more) override {
    to_->OnTransferSizeUpdated(more);
  }
  void OnComplete(const network::URLLoaderCompletionStatus& how) override {
    to_->OnComplete(how);
    Over();
  }

  const url::Origin addon_;
  mojo::Receiver<network::mojom::URLLoaderClient> receiver_{this};
  mojo::Remote<network::mojom::URLLoaderClient> to_;
};

class FrameFence : public content::NavigationThrottle {
 public:
  FrameFence(content::NavigationThrottleRegistry& registry,
             const url::Origin& addon)
      : content::NavigationThrottle(registry), addon_(addon) {}

  ThrottleCheckResult WillStartRequest() override { return Look(); }
  ThrottleCheckResult WillRedirectRequest() override { return Look(); }
  const char* GetNameForLogging() override { return "Fence"; }

 private:
  ThrottleCheckResult Look() {
    return MayReach(addon_, navigation_handle()->GetURL())
               ? PROCEED
               : ThrottleCheckResult(CANCEL, net::ERR_BLOCKED_BY_CLIENT);
  }

  const url::Origin addon_;
};

class Fence : public network::mojom::URLLoaderFactory {
 public:
  Fence(const url::Origin& addon,
        mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
        mojo::PendingRemote<network::mojom::URLLoaderFactory> target)
      : addon_(addon), target_(std::move(target)) {
    receivers_.Add(this, std::move(receiver));
    receivers_.set_disconnect_handler(
        base::BindRepeating(&Fence::Left, base::Unretained(this)));
    target_.set_disconnect_handler(
        base::BindOnce(&Fence::Lost, base::Unretained(this)));
  }

  Fence(const Fence&) = delete;
  Fence& operator=(const Fence&) = delete;

  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& annotation) override {
    if (MayReach(addon_, request.url)) {
      if (Limits().contains(addon_.host())) {
        client = Hop::Before(addon_, std::move(client));
      }
      target_->CreateLoaderAndStart(std::move(loader), request_id, options,
                                    request, std::move(client), annotation);
      return;
    }
    mojo::Remote<network::mojom::URLLoaderClient>(std::move(client))
        ->OnComplete(
            network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
  }

  void Clone(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver)
      override {
    receivers_.Add(this, std::move(receiver));
  }

 private:
  ~Fence() override = default;

  void Left() {
    if (receivers_.empty()) {
      delete this;
    }
  }

  void Lost() { delete this; }

  const url::Origin addon_;
  mojo::ReceiverSet<network::mojom::URLLoaderFactory> receivers_;
  mojo::Remote<network::mojom::URLLoaderFactory> target_;
};

}

bool MayReach(const url::Origin& addon, const GURL& url) {
  if (addon.scheme() != extensions::kExtensionScheme ||
      !(url.SchemeIsHTTPOrHTTPS() || url.SchemeIsWSOrWSS())) {
    return true;
  }
  const auto found = Limits().find(addon.host());
  if (found == Limits().end()) {
    return true;
  }
  const std::string whole = url.GetHost();
  std::string_view host = whole;
  while (!host.empty()) {
    if (found->second.contains(base::StrCat({"-", host}))) {
      return false;
    }
    if (found->second.contains(host)) {
      return true;
    }
    const size_t dot = host.find('.');
    if (dot == std::string_view::npos) {
      break;
    }
    host.remove_prefix(dot + 1);
  }
  return false;
}

std::string BoundsOf(const std::string& id) {
  std::string hosts;
  if (const auto found = Limits().find(id); found != Limits().end()) {
    for (const std::string& one : found->second) {
      if (!one.starts_with("-")) {
        hosts += base::StrCat({" https://", one, " https://", "*.", one});
      }
    }
  }
  return base::StrCat(
      {"default-src 'self' data: blob:", hosts,
       "; script-src 'self' 'wasm-unsafe-eval'; style-src 'self' data: "
       "'unsafe-inline'; object-src 'none'"});
}

void FenceFrames(content::NavigationThrottleRegistry& registry) {
  if (Limits().empty()) {
    return;
  }
  for (content::RenderFrameHost* above =
           registry.GetNavigationHandle().GetParentFrameOrOuterDocument();
       above; above = above->GetParentOrOuterDocument()) {
    if (Limits().contains(above->GetLastCommittedOrigin().host()) &&
        above->GetLastCommittedOrigin().scheme() ==
            extensions::kExtensionScheme) {
      registry.AddThrottle(std::make_unique<FrameFence>(
          registry, above->GetLastCommittedOrigin()));
    }
  }
}

void FenceIn(const url::Origin& addon,
             network::URLLoaderFactoryBuilder& builder) {
  auto [receiver, target] = builder.Append();
  new Fence(addon, std::move(receiver), std::move(target));
}

}

bool EngineAddonReach(EngineText id, EngineText hosts) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string name(engine::View(id));
  engine::Hosts next;
  for (std::string_view one :
       base::SplitStringPiece(engine::View(hosts), " \n",
                              base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const std::string_view host = one.starts_with("-") ? one.substr(1) : one;
    const GURL url(base::StrCat({"https://", host, "/"}));
    if (!url.is_valid() || url.GetHost() != host ||
        next.size() >= engine::kMostHosts) {
      return false;
    }
    next.emplace(one);
  }
  if (name.empty()) {
    return false;
  }
  if (next.empty()) {
    engine::Limits().erase(name);
  } else {
    engine::Limits().insert_or_assign(name, std::move(next));
  }
  return true;
}
