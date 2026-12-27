#include "engine/alike.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "components/url_formatter/spoof_checks/top_domains/top_domain_util.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

using net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES;
using net::registry_controlled_domains::GetDomainAndRegistry;
using url_formatter::top_domains::HostnameWithoutRegistry;

constexpr size_t kMostSites = 20000;
constexpr size_t kShortName = 5;
constexpr size_t kMostParts = 24;
const char kFine[] = "fine";

struct Known {
  std::set<std::string, std::less<>> sites;
  std::map<std::string, std::string> shapes;
};

Known& Sites() {
  static base::NoDestructor<Known> all;
  return *all;
}

struct Fine : base::SupportsUserData::Data {
  std::set<std::string, std::less<>> sites;
};

std::u16string Written(const std::string& site) {
  return url_formatter::UnsafeIDNToUnicodeWithDetails(site).result;
}

std::set<std::string> Shapes(const std::string& site) {
  std::set<std::string> all;
  for (const std::string& shape :
       url_formatter::GetSkeletons(Written(site))) {
    all.insert(shape);
    all.insert(base::ToLowerASCII(shape));
  }
  return all;
}

std::string Famous(const std::string& site) {
  for (const std::string& shape : Shapes(site)) {
    const auto found = url_formatter::LookupSkeletonInTopDomains(shape);
    if (found.is_top_bucket) {
      return found.domain;
    }
  }
  return std::string();
}

std::string SameShape(const std::string& site) {
  if (HostnameWithoutRegistry(site).size() < kShortName &&
      base::IsStringASCII(Written(site))) {
    return std::string();
  }
  for (const std::string& shape : Shapes(site)) {
    const auto found = Sites().shapes.find(shape);
    if (found != Sites().shapes.end()) {
      return found->second;
    }
  }
  return Famous(site);
}

std::string Inside(const std::string& host, const std::string& site) {
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      host, ".-", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (parts.size() > kMostParts) {
    return std::string();
  }
  std::string start;
  for (size_t i = 0; i + 1 < parts.size(); ++i) {
    start += (i ? "." : "") + std::string(parts[i]);
    const std::string held =
        GetDomainAndRegistry(start, EXCLUDE_PRIVATE_REGISTRIES);
    if (held.empty() || held == site ||
        HostnameWithoutRegistry(held).size() < kShortName ||
        HostnameWithoutRegistry(held) == HostnameWithoutRegistry(site)) {
      continue;
    }
    if (Sites().sites.contains(held) || Famous(held) == held) {
      return held;
    }
  }
  return std::string();
}

std::string Alike(const GURL& url) {
  const std::string host = url.GetHost();
  const std::string site =
      GetDomainAndRegistry(host, EXCLUDE_PRIVATE_REGISTRIES);
  if (!url.SchemeIsHTTPOrHTTPS() || site.empty() ||
      Sites().sites.contains(site) || url_formatter::IsTopDomain(url)) {
    return std::string();
  }
  const std::string same = SameShape(site);
  return same.empty() || same == site ? Inside(host, site) : same;
}

class Doubt : public content::NavigationThrottle {
 public:
  explicit Doubt(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ~Doubt() override { Forget(request_); }

  ThrottleCheckResult WillProcessResponse() override {
    content::NavigationHandle* handle = navigation_handle();
    const std::string real = Alike(handle->GetURL());
    if (real.empty() || FineOnes().contains(Site())) {
      return PROCEED;
    }
    if (!handle->IsInPrimaryMainFrame()) {
      return CANCEL_AND_IGNORE;
    }
    request_ = Ask(Tab::IdOf(handle->GetWebContents()), EngineAskAlike,
                   url::Origin::Create(handle->GetURL()).Serialize(), real,
                   base::BindOnce(&Doubt::Answered, weak_.GetWeakPtr()));
    return DEFER;
  }

  const char* GetNameForLogging() override { return "Doubt"; }

 private:
  std::string Site() {
    return GetDomainAndRegistry(navigation_handle()->GetURL(),
                                EXCLUDE_PRIVATE_REGISTRIES);
  }

  std::set<std::string, std::less<>>& FineOnes() {
    content::BrowserContext* context =
        navigation_handle()->GetWebContents()->GetBrowserContext();
    if (!context->GetUserData(kFine)) {
      context->SetUserData(kFine, std::make_unique<Fine>());
    }
    return static_cast<Fine*>(context->GetUserData(kFine))->sites;
  }

  void Answered(bool opens, const std::string&) {
    request_ = 0;
    if (!opens) {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
      return;
    }
    FineOnes().insert(Site());
    Resume();
  }

  EngineRequest request_ = 0;
  base::WeakPtrFactory<Doubt> weak_{this};
};

}

void WatchAlike(content::NavigationThrottleRegistry& registry) {
  if (registry.GetNavigationHandle().IsInOutermostMainFrame()) {
    registry.AddThrottle(std::make_unique<Doubt>(registry));
  }
}

void Acquaint(const std::set<std::string>& sites) {
  Known next;
  for (const std::string& one : sites) {
    const std::string site =
        GetDomainAndRegistry(one, EXCLUDE_PRIVATE_REGISTRIES);
    if (site.empty() || next.sites.size() >= kMostSites ||
        !next.sites.insert(site).second) {
      continue;
    }
    for (const std::string& shape : Shapes(site)) {
      next.shapes.emplace(shape, site);
    }
  }
  Sites() = std::move(next);
}

}
