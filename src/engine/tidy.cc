#include "engine/tidy.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr base::TimeDelta kSoon = base::Seconds(10);
constexpr int kMostSoon = 3;

constexpr auto kPersonal = base::MakeFixedFlatSet<std::string_view>({
    "__hsfp", "__hssc", "__hstc", "__s", "_bhlid", "_hsenc", "_openstat",
    "at_recipient_id", "at_recipient_list", "bbeml", "bsft_clkid", "bsft_uid",
    "dclid", "epik", "et_rid", "fbclid", "gbraid", "gclid", "gclsrc",
    "guce_referrer_sig", "hsctatracking", "igsh", "igshid", "irclickid",
    "li_fat_id", "mc_eid", "mkt_tok", "ml_subscriber", "ml_subscriber_hash",
    "msclkid", "oly_anon_id", "oly_enc_id", "rb_clickid", "s_cid", "srsltid",
    "ttclid", "twclid", "vero_conv", "vero_id", "wbraid", "wickedid", "yclid",
    "ymclid", "ysclid",
});

bool Matches(std::string_view name, bool labels) {
  const std::string lower = base::ToLowerASCII(name);
  return kPersonal.contains(lower) ||
         (labels && (lower.starts_with("utm_") || lower == "ref_src" ||
                     lower == "ref_url" || lower == "si" ||
                     lower == "mc_cid"));
}

class Swept : public content::WebContentsUserData<Swept> {
 public:
  static bool Again(content::WebContents* contents) {
    Swept* swept = GetOrCreateForWebContents(contents);
    const base::TimeTicks now = base::TimeTicks::Now();
    if (now - swept->since_ > kSoon) {
      swept->since_ = now;
      swept->times_ = 0;
    }
    return ++swept->times_ <= kMostSoon;
  }

 private:
  friend class content::WebContentsUserData<Swept>;

  explicit Swept(content::WebContents* contents)
      : content::WebContentsUserData<Swept>(*contents) {}

  base::TimeTicks since_;
  int times_ = 0;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Swept);

class Tidy : public content::NavigationThrottle {
 public:
  explicit Tidy(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "Tidy"; }

 private:
  ThrottleCheckResult Check() {
    content::NavigationHandle* handle = navigation_handle();
    const GURL& url = handle->GetURL();
    if (!handle->IsInPrimaryMainFrame() || handle->IsPost() ||
        !url.has_query() || !url.SchemeIsHTTPOrHTTPS()) {
      return PROCEED;
    }
    const std::optional<url::Origin>& from = handle->GetInitiatorOrigin();
    if (from && net::registry_controlled_domains::SameDomainOrHost(
                    *from, url::Origin::Create(url),
                    net::registry_controlled_domains::
                        INCLUDE_PRIVATE_REGISTRIES) &&
        handle->GetRedirectChain().size() < 2) {
      return PROCEED;
    }
    GURL clean = Tidied(url, false);
    if (clean == url ||
        std::ranges::contains(handle->GetRedirectChain(), clean) ||
        !Swept::Again(handle->GetWebContents())) {
      return PROCEED;
    }
    content::OpenURLParams params =
        content::OpenURLParams::FromNavigationHandle(handle);
    params.url = std::move(clean);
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
    return CANCEL_AND_IGNORE;
  }
};

}

GURL Tidied(const GURL& url, bool labels) {
  if (!url.is_valid() || !url.has_query()) {
    return url;
  }
  std::vector<std::string_view> kept;
  bool changed = false;
  for (std::string_view part :
       base::SplitStringPiece(url.query(), "&", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_ALL)) {
    if (Matches(part.substr(0, part.find('=')), labels)) {
      changed = true;
    } else {
      kept.push_back(part);
    }
  }
  if (!changed) {
    return url;
  }
  const std::string query = base::JoinString(kept, "&");
  GURL::Replacements replace;
  if (query.empty()) {
    replace.ClearQuery();
  } else {
    replace.SetQueryStr(query);
  }
  return url.ReplaceComponents(replace);
}

void KeepTidy(content::NavigationThrottleRegistry& registry) {
  registry.AddThrottle(std::make_unique<Tidy>(registry));
}

}

size_t EngineTidy(EngineText address, char* out, size_t room) {
  const std::string_view given = engine::View(address);
  const GURL url(given);
  const std::string text = url.is_valid()
                               ? engine::Tidied(url, true).spec()
                               : std::string(given);
  if (out) {
    text.copy(out, std::min(room, text.size()));
  }
  return text.size();
}
