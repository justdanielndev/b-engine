#include "engine/away.h"

#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/secure.h"
#include "engine/tab.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kMostSites = 5000;

std::set<std::string, std::less<>>& Sites() {
  static base::NoDestructor<std::set<std::string, std::less<>>> all;
  return *all;
}

std::string_view Listed(std::string_view host) {
  while (!host.empty()) {
    if (const auto found = Sites().find(host); found != Sites().end()) {
      return *found;
    }
    const size_t dot = host.find('.');
    if (dot == std::string_view::npos) {
      break;
    }
    host.remove_prefix(dot + 1);
  }
  return std::string_view();
}

class Away : public content::NavigationThrottle {
 public:
  explicit Away(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ~Away() override { Forget(request_); }

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "Away"; }

 private:
  ThrottleCheckResult Check() {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    if (!handle->IsInOutermostMainFrame() || handle->IsPost() ||
        !url.SchemeIsHTTPOrHTTPS()) {
      return PROCEED;
    }
    const std::string host = url.GetHost();
    const std::string_view site = Listed(host);
    if (site.empty()) {
      return PROCEED;
    }
    if (!handle->IsInPrimaryMainFrame()) {
      return CANCEL_AND_IGNORE;
    }
    const std::string here = handle->GetWebContents()
                                 ->GetPrimaryMainFrame()
                                 ->GetLastCommittedOrigin()
                                 .host();
    if (Listed(here) == site || stays_) {
      return PROCEED;
    }
    StopClock(handle->GetNavigationId());
    request_ = Ask(Tab::IdOf(handle->GetWebContents()), EngineAskAway,
                   url::Origin::Create(url).Serialize(), url.spec(),
                   base::BindOnce(&Away::Answered, weak_.GetWeakPtr()));
    return DEFER;
  }

  void Answered(bool stays, const std::string&) {
    request_ = 0;
    if (stays) {
      stays_ = true;
      Resume();
    } else {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
    }
  }

  EngineRequest request_ = 0;
  bool stays_ = false;
  base::WeakPtrFactory<Away> weak_{this};
};

}

void WatchAway(content::NavigationThrottleRegistry& registry) {
  if (!Sites().empty()) {
    registry.AddThrottle(std::make_unique<Away>(registry));
  }
}

}

bool EngineAway(EngineText sites) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::set<std::string, std::less<>> next;
  bool whole = true;
  for (std::string_view one :
       base::SplitStringPiece(engine::View(sites), " \n",
                              base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const GURL url("https://" + std::string(one) + "/");
    if (url.is_valid() && url.GetHost() == one &&
        next.size() < engine::kMostSites) {
      next.emplace(one);
    } else {
      whole = false;
    }
  }
  if (whole || !next.empty()) {
    engine::Sites() = std::move(next);
  }
  return whole;
}
