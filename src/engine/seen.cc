#include "engine/seen.h"
#include "engine/secure.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "net/base/isolation_info.h"
#include "net/base/load_flags.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr int kAsSeen =
    net::LOAD_ONLY_FROM_CACHE | net::LOAD_SKIP_CACHE_VALIDATION |
    net::LOAD_BYPASS_PROXY;

class Look : public base::RefCounted<Look> {
 public:
  Look(scoped_refptr<network::SharedURLLoaderFactory> from,
       const GURL& url,
       SeenCallback done)
      : from_(std::move(from)), done_(std::move(done)) {
    std::vector<GURL> all = {url};
    if (url.SchemeIs(url::kHttpScheme) && !url.has_port() &&
        !IsPlainOnly(url)) {
      GURL::Replacements safe;
      safe.SetSchemeStr(url::kHttpsScheme);
      all.push_back(url.ReplaceComponents(safe));
    }
    for (const GURL& one : all) {
      left_.emplace_back(one, Seen::kNear);
      left_.emplace_back(one, Seen::kFar);
    }
  }

  void Next() {
    if (at_ == left_.size()) {
      std::move(done_).Run(Seen::kNot, base::Time());
      return;
    }
    const auto& [url, how] = left_[at_++];
    const url::Origin origin = url::Origin::Create(url);
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = url;
    request->load_flags = kAsSeen;
    request->mode = network::mojom::RequestMode::kNavigate;
    request->destination = network::mojom::RequestDestination::kDocument;
    request->credentials_mode = network::mojom::CredentialsMode::kInclude;
    request->site_for_cookies = net::SiteForCookies::FromOrigin(origin);
    request->is_outermost_main_frame = true;
    request->trusted_params.emplace();
    request->trusted_params->isolation_info = net::IsolationInfo::Create(
        net::IsolationInfo::RequestType::kMainFrame, origin, origin,
        request->site_for_cookies);
    if (how == Seen::kFar) {
      request->request_initiator = url::Origin();
    }
    loader_ = network::SimpleURLLoader::Create(std::move(request),
                                               MISSING_TRAFFIC_ANNOTATION);
    loader_->DownloadHeadersOnly(from_.get(),
                                 base::BindOnce(&Look::Got, this, how));
  }

 private:
  friend class base::RefCounted<Look>;
  ~Look() = default;

  void Got(Seen how, scoped_refptr<net::HttpResponseHeaders> headers) {
    if (!headers || headers->response_code() != 200) {
      Next();
      return;
    }
    const network::mojom::URLResponseHead* head = loader_->ResponseInfo();
    std::move(done_).Run(how, headers->GetDateValue().value_or(
                                  head ? head->response_time
                                       : base::Time::Now()));
  }

  const scoped_refptr<network::SharedURLLoaderFactory> from_;
  std::vector<std::pair<GURL, Seen>> left_;
  size_t at_ = 0;
  SeenCallback done_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
};

class Only : public blink::URLLoaderThrottle {
 public:
  explicit Only(Seen how) : how_(how) {}

 private:
  void WillStartRequest(network::ResourceRequest* request,
                        bool* defer) override {
    request->load_flags |= kAsSeen;
    if (how_ == Seen::kFar) {
      request->request_initiator = url::Origin();
    } else {
      request->request_initiator.reset();
    }
  }

  const Seen how_;
};

class Asked : public blink::URLLoaderThrottle {
 private:
  void WillStartRequest(network::ResourceRequest* request,
                        bool* defer) override {
    request->load_flags &= ~net::LOAD_SKIP_CACHE_VALIDATION;
    request->load_flags |= request->load_flags & net::LOAD_ONLY_FROM_CACHE
                               ? net::LOAD_BYPASS_CACHE
                               : net::LOAD_VALIDATE_CACHE;
  }
};

}

void LookForSeen(content::WebContents* contents, SeenCallback done) {
  content::NavigationEntry* entry =
      contents->GetController().GetLastCommittedEntry();
  if (!entry || entry->GetHasPostData() ||
      !entry->GetURL().SchemeIsHTTPOrHTTPS()) {
    std::move(done).Run(Seen::kNot, base::Time());
    return;
  }
  base::MakeRefCounted<Look>(contents->GetPrimaryMainFrame()
                                 ->GetStoragePartition()
                                 ->GetURLLoaderFactoryForBrowserProcess(),
                             entry->GetURL(), std::move(done))
      ->Next();
}

std::unique_ptr<blink::URLLoaderThrottle> NotSeen() {
  return std::make_unique<Asked>();
}

std::unique_ptr<blink::URLLoaderThrottle> OnlySeen(Seen how) {
  return std::make_unique<Only>(how);
}

}
