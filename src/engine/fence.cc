#include "engine/fence.h"

#include <map>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "content/public/browser/browser_thread.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "extensions/common/constants.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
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
