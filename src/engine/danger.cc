#include "engine/danger.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "crypto/sha2.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/secure.h"
#include "engine/tab.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kLongest = 32768;
constexpr size_t kMostHosts = 5;
constexpr size_t kMostFolders = 4;

std::vector<uint32_t>& Marks() {
  static base::NoDestructor<std::vector<uint32_t>> marks;
  return *marks;
}

std::string Bare(std::string_view text) {
  std::string out;
  for (size_t i = text.size(); i-- > 0;) {
    out += text[i];
    while (out.size() > 2 && out.back() == '%' &&
           base::IsHexDigit(out[out.size() - 2]) &&
           base::IsHexDigit(out[out.size() - 3])) {
      const char letter =
          static_cast<char>(base::HexDigitToInt(out[out.size() - 2]) * 16 +
                            base::HexDigitToInt(out[out.size() - 3]));
      out.resize(out.size() - 3);
      out += letter;
    }
  }
  std::ranges::reverse(out);
  return out;
}

std::string Escaped(std::string_view text) {
  std::string out;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte <= 32 || byte >= 127 || c == '#' || c == '%') {
      out += base::StrCat({"%", base::HexEncode(base::span_from_ref(byte))});
    } else {
      out += c;
    }
  }
  return out;
}

std::string Settled(std::string_view path) {
  std::vector<std::string_view> kept;
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      path, "/", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  for (const std::string_view part : parts) {
    if (part == "..") {
      if (!kept.empty()) {
        kept.pop_back();
      }
    } else if (!part.empty() && part != ".") {
      kept.push_back(part);
    }
  }
  const std::string_view last = parts.empty() ? "" : parts.back();
  const bool folder = last.empty() || last == "." || last == "..";
  std::string out = "/" + base::JoinString(kept, "/");
  if (folder && !kept.empty()) {
    out += "/";
  }
  return out;
}

std::vector<std::string> Hosts(const GURL& url) {
  std::string host(base::TrimString(url.GetHost(), ".", base::TRIM_ALL));
  std::vector<std::string> hosts = {host};
  if (url.HostIsIPAddress()) {
    return hosts;
  }
  std::string root = net::registry_controlled_domains::GetDomainAndRegistry(
      host, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  if (root.empty()) {
    return hosts;
  }
  while (hosts.size() < kMostHosts && root.size() < host.size()) {
    hosts.push_back(root);
    const size_t dot = host.size() - root.size() - 1;
    if (!dot) {
      break;
    }
    const size_t before = host.rfind('.', dot - 1);
    root = host.substr(before == std::string::npos ? 0 : before + 1);
  }
  return hosts;
}

bool Marked(const std::string& hash) {
  const uint32_t mark = base::U32FromBigEndian(
      base::as_byte_span(hash).first<4>());
  return std::ranges::binary_search(Marks(), mark);
}

class Danger : public content::NavigationThrottle {
 public:
  explicit Danger(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}
  ~Danger() override { Forget(request_); }

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }

  ThrottleCheckResult WillProcessResponse() override {
    if (stopped_) {
      return CANCEL_AND_IGNORE;
    }
    held_ = request_ != 0;
    return held_ ? DEFER : PROCEED;
  }

  const char* GetNameForLogging() override { return "Danger"; }

 private:
  ThrottleCheckResult Check() {
    const GURL& url = navigation_handle()->GetURL();
    if (stopped_) {
      return CANCEL_AND_IGNORE;
    }
    if (!url.SchemeIsHTTPOrHTTPS()) {
      return PROCEED;
    }
    bool fresh = false;
    for (const std::string& form : Forms(url)) {
      const std::string hash = crypto::SHA256HashString(form);
      if (Marked(hash) && !cleared_.contains(hash)) {
        fresh |= open_.insert(hash).second;
      }
    }
    if (!fresh) {
      return PROCEED;
    }
    std::string found;
    for (const std::string& hash : open_) {
      found += std::string(1, '\0') + base::HexEncodeLower(hash);
    }
    Forget(std::exchange(request_, 0));
    StopClock(navigation_handle()->GetNavigationId());
    request_ = Ask(Tab::IdOf(navigation_handle()->GetWebContents()),
                   EngineAskDanger, url::Origin::Create(url).Serialize(),
                   url.spec() + found,
                   base::BindOnce(&Danger::Answered, weak_.GetWeakPtr()));
    return PROCEED;
  }

  void Answered(bool yes, const std::string&) {
    request_ = 0;
    stopped_ = !yes;
    if (yes) {
      cleared_.merge(open_);
      open_.clear();
    }
    if (!std::exchange(held_, false)) {
      return;
    }
    if (yes) {
      Resume();
    } else {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
    }
  }

  std::set<std::string> open_;
  std::set<std::string> cleared_;
  EngineRequest request_ = 0;
  bool held_ = false;
  bool stopped_ = false;
  base::WeakPtrFactory<Danger> weak_{this};
};

}

std::vector<std::string> Forms(const GURL& url) {
  const std::string whole = std::string(url.GetPath());
  const bool fits = whole.size() <= kLongest;
  const std::string path = Escaped(
      Settled(Bare(std::string_view(whole).substr(0, kLongest))));
  std::vector<std::string> paths;
  if (fits && url.has_query() && url.GetQuery().size() <= kLongest) {
    paths.push_back(base::StrCat({path, "?", Escaped(Bare(url.GetQuery()))}));
  }
  if (fits) {
    paths.push_back(path);
  }
  size_t end = 0;
  for (size_t i = 0; i < kMostFolders && end != std::string::npos; ++i) {
    std::string folder = path.substr(0, end + 1);
    if (folder != path) {
      paths.push_back(std::move(folder));
    }
    end = path.find('/', end + 1);
  }
  std::vector<std::string> forms;
  for (const std::string& host : Hosts(url)) {
    for (const std::string& one : paths) {
      forms.push_back(host + one);
    }
  }
  return forms;
}

bool KnowsDanger() {
  return !Marks().empty();
}

void WatchDanger(content::NavigationThrottleRegistry& registry) {
  if (!Marks().empty()) {
    registry.AddThrottle(std::make_unique<Danger>(registry));
  }
}

}

bool EngineDanger(EngineText marks) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (marks.length % 4 || (marks.length && !marks.bytes)) {
    return false;
  }
  std::vector<uint32_t> list;
  list.reserve(marks.length / 4);
  auto bytes = base::as_byte_span(
      std::string_view(marks.length ? marks.bytes : "", marks.length));
  while (!bytes.empty()) {
    list.push_back(base::U32FromBigEndian(bytes.take_first<4>()));
  }
  if (!std::ranges::is_sorted(list)) {
    return false;
  }
  engine::Marks() = std::move(list);
  return true;
}
