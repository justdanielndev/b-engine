#include "engine/alike.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "components/url_formatter/spoof_checks/top_domains/top_domain_util.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/secure.h"
#include "engine/tab.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

using net::registry_controlled_domains::EXCLUDE_UNKNOWN_REGISTRIES;
using net::registry_controlled_domains::GetDomainAndRegistry;
using net::registry_controlled_domains::HostHasRegistryControlledDomain;
using net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES;
using url_formatter::top_domains::HostnameWithoutRegistry;

constexpr size_t kMostSites = 20000;
constexpr size_t kShortName = 5;
constexpr size_t kShortFamous = 4;
constexpr size_t kShortOwn = 3;
constexpr size_t kLongestSite = 6;
constexpr int kSlice = 50;
const char kFine[] = "fine";

struct Known {
  std::set<std::string, std::less<>> sites;
  std::set<std::string, std::less<>> whole;
  std::map<std::string, std::string> shapes;
  std::set<std::string> shaped;
  std::vector<std::string> unread;
  bool reading = false;
};

Known& Sites() {
  static base::NoDestructor<Known> all;
  return *all;
}

struct Fine : base::SupportsUserData::Data {
  std::set<std::string, std::less<>> sites;
};

std::string SiteOf(std::string_view host) {
  return GetDomainAndRegistry(host, INCLUDE_PRIVATE_REGISTRIES);
}

std::u16string Written(const std::string& site) {
  return url_formatter::UnsafeIDNToUnicodeWithDetails(site).result;
}

bool Short(const std::string& site) {
  return HostnameWithoutRegistry(site).size() < kShortName;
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

bool WellKnown(const std::string& site) {
  return std::ranges::any_of(Shapes(site), [&](const std::string& shape) {
    return url_formatter::LookupSkeletonInTopDomains(shape).domain == site;
  });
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
  if (Short(site) && base::IsStringASCII(Written(site))) {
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

std::string Inside(const std::string& host,
                   const std::string& site,
                   bool whichever) {
  std::string last;
  for (const char* marks : {".", ".-"}) {
    const std::vector<std::string_view> parts = base::SplitStringPiece(
        host, marks, base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
    for (size_t end = 2; end < parts.size(); ++end) {
      const size_t from = end > kLongestSite ? end - kLongestSite : 0;
      const std::string held = SiteOf(base::JoinString(
          base::span(parts).subspan(from, end - from), "."));
      const size_t length = HostnameWithoutRegistry(held).size();
      if (held.empty() || held == site || held == last ||
          length < kShortOwn ||
          HostnameWithoutRegistry(held) == HostnameWithoutRegistry(site) ||
          !HostHasRegistryControlledDomain(held, EXCLUDE_UNKNOWN_REGISTRIES,
                                           INCLUDE_PRIVATE_REGISTRIES)) {
        continue;
      }
      last = held;
      if (whichever || Sites().sites.contains(held) ||
          (length >= kShortFamous && Famous(held) == held)) {
        return held;
      }
    }
  }
  return std::string();
}

bool Below(std::string_view host) {
  while (!host.empty()) {
    if (Sites().whole.contains(host)) {
      return true;
    }
    const size_t dot = host.find('.');
    host.remove_prefix(dot == std::string_view::npos ? host.size() : dot + 1);
  }
  return false;
}

std::string Alike(const GURL& url) {
  const std::string host = url.GetHost();
  const std::string site = SiteOf(host);
  if (!url.SchemeIsHTTPOrHTTPS() || site.empty() ||
      Sites().sites.contains(site) || Below(host) || WellKnown(site)) {
    return std::string();
  }
  const std::string same = SameShape(site);
  return same.empty() || same == site || site.ends_with("." + same)
             ? Inside(host, site, false)
             : same;
}

void Learn() {
  Known& all = Sites();
  for (int i = 0; i < kSlice && !all.unread.empty(); ++i) {
    const std::string site = std::move(all.unread.back());
    all.unread.pop_back();
    if (!all.sites.contains(site) || !all.shaped.insert(site).second) {
      continue;
    }
    for (const std::string& shape : Shapes(site)) {
      all.shapes.emplace(shape, site);
    }
  }
  all.reading = !all.unread.empty();
  if (all.reading) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Learn));
  }
}

class Doubt : public content::NavigationThrottle {
 public:
  explicit Doubt(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ~Doubt() override { Forget(request_); }

  ThrottleCheckResult WillProcessResponse() override {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    const std::optional<url::Origin>& from = handle->GetInitiatorOrigin();
    const bool ahead = !handle->IsInPrimaryMainFrame();
    if (ahead && from) {
      const std::string host = url.GetHost();
      return host == from->host() || Inside(host, SiteOf(host), true).empty()
                 ? PROCEED
                 : CANCEL_AND_IGNORE;
    }
    Tab* tab = Tab::Find(Tab::IdOf(handle->GetWebContents()));
    const bool pesters = !ahead && tab && tab->Pesters(handle);
    if (pesters && (!from || from->host() != url.GetHost())) {
      return CANCEL_AND_IGNORE;
    }
    const std::string real = Alike(url);
    if (real.empty() || FineOnes().contains(SiteOf(url.GetHost()))) {
      return PROCEED;
    }
    if (ahead || !tab || pesters) {
      return CANCEL_AND_IGNORE;
    }
    StopClock(handle->GetNavigationId());
    Tab::Asked(handle);
    request_ = Ask(Tab::IdOf(handle->GetWebContents()), EngineAskAlike,
                   url::Origin::Create(url).Serialize(), real,
                   base::BindOnce(&Doubt::Answered, weak_.GetWeakPtr()));
    return DEFER;
  }

  const char* GetNameForLogging() override { return "Doubt"; }

 private:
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
    Tab::Answered(navigation_handle()->GetWebContents(), opens);
    if (!opens) {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
      return;
    }
    FineOnes().insert(SiteOf(navigation_handle()->GetURL().GetHost()));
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

void Acquaint(const std::vector<std::string>& hosts) {
  Known& all = Sites();
  std::set<std::string, std::less<>> sites;
  all.whole.clear();
  for (const std::string& host : hosts) {
    if (host.starts_with("*.")) {
      all.whole.insert(host.substr(2));
    } else if (const std::string site = SiteOf(host);
               !site.empty() && sites.size() < kMostSites) {
      sites.insert(site);
    }
  }
  all.sites = std::move(sites);
  std::erase_if(all.shapes, [&](const auto& one) {
    return !all.sites.contains(one.second);
  });
  std::erase_if(all.shaped, [&](const std::string& site) {
    return !all.sites.contains(site);
  });
  all.unread.clear();
  for (const std::string& site : all.sites) {
    if (!Short(site) && !all.shaped.contains(site)) {
      all.unread.push_back(site);
    }
  }
  if (!all.reading) {
    Learn();
  }
}

}
