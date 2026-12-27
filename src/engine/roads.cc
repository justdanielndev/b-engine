#include "engine/roads.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_view_util.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "crypto/aead.h"
#include "crypto/random.h"
#include "engine/ahead.h"
#include "engine/host.h"
#include "engine/route.h"
#include "engine/sealed.h"
#include "net/base/net_errors.h"
#include "net/base/network_anonymization_key.h"
#include "net/base/schemeful_site.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/mojom/connection_change_observer_client.mojom.h"
#include "services/network/public/mojom/fetch_api.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr size_t kPlaces = 400;
constexpr size_t kWays = 8;
constexpr size_t kAtOnce = 4;
constexpr size_t kMostNeeds = 40;
constexpr double kFades = 0.6;
constexpr double kEnough = 1;
constexpr double kMost = 4;
constexpr double kLeast = 0.3;
constexpr int64_t kLargest = 1 << 20;
constexpr size_t kNonce = 12;
constexpr base::TimeDelta kSoon = base::Seconds(20);

struct Way {
  std::string origin;
  bool plain;
  double worth;
};

struct Place {
  base::Time when;
  std::vector<Way> ways;
};

class Roads {
 public:
  static Roads& Get() {
    static base::NoDestructor<Roads> all;
    return *all;
  }

  void Open() {
    if (Seals()) {
      base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
          base::BindOnce(&Read, File(), base::ToVector(KeyFor("roads"))),
          base::BindOnce(&Roads::Take, base::Unretained(this)));
    }
  }

  void Learn(const std::string& host, const Needs& needs) {
    Place& place = places_[host];
    place.when = base::Time::Now();
    for (Way& way : place.ways) {
      way.worth *= kFades;
    }
    for (const auto& [need, worth] : needs) {
      auto way = std::ranges::find_if(place.ways, [&](const Way& one) {
        return one.origin == need.first && one.plain == need.second;
      });
      if (way == place.ways.end()) {
        place.ways.push_back({need.first, need.second, worth});
      } else {
        way->worth = std::min(kMost, way->worth + worth);
      }
    }
    std::erase_if(place.ways,
                  [](const Way& way) { return way.worth < kLeast; });
    std::ranges::stable_sort(place.ways, std::ranges::greater(), &Way::worth);
    if (place.ways.size() > kWays) {
      place.ways.resize(kWays);
    }
    if (place.ways.empty()) {
      places_.erase(host);
    }
    if (places_.size() > kPlaces) {
      places_.erase(std::ranges::min_element(
          places_, {}, [](const auto& one) { return one.second.when; }));
    }
    Changed();
  }

  std::vector<Way> From(const std::string& host) const {
    std::vector<Way> best;
    auto place = places_.find(host);
    if (place != places_.end()) {
      for (const Way& way : place->second.ways) {
        if (way.worth >= kEnough && best.size() < kAtOnce) {
          best.push_back(way);
        }
      }
    }
    return best;
  }

  void Forget(std::string_view domain, base::Time from) {
    forgot_ = true;
    std::erase_if(places_, [&](const auto& one) {
      const std::string_view host = one.first;
      return one.second.when >= from &&
             (domain.empty() || host == domain ||
              (host.size() > domain.size() && host.ends_with(domain) &&
               host[host.size() - domain.size() - 1] == '.'));
    });
    Changed();
    Keep();
  }

  void Keep() {
    later_.Stop();
    if (!std::exchange(changed_, false) || !Seals()) {
      return;
    }
    base::DictValue all;
    for (const auto& [host, place] : places_) {
      base::ListValue ways;
      for (const Way& way : place.ways) {
        ways.Append(base::ListValue()
                        .Append(way.origin)
                        .Append(way.plain)
                        .Append(way.worth));
      }
      all.Set(host, base::DictValue()
                        .Set("when", place.when.InSecondsFSinceUnixEpoch())
                        .Set("ways", std::move(ways)));
    }
    if (std::optional<std::string> text = base::WriteJson(all)) {
      writer_->PostTask(FROM_HERE,
                        base::BindOnce(&Write, File(),
                                       base::ToVector(KeyFor("roads")), *text));
    }
  }

 private:
  static base::FilePath File() { return Folder().Append("Roads"); }

  static std::string Read(const base::FilePath& file,
                          const std::vector<uint8_t>& key) {
    std::optional<int64_t> size = base::GetFileSize(file);
    if (!size || *size > kLargest || *size < static_cast<int64_t>(kNonce)) {
      return std::string();
    }
    const std::optional<std::vector<uint8_t>> all = base::ReadFileToBytes(file);
    if (!all || all->size() < kNonce) {
      return std::string();
    }
    const auto [nonce, rest] = base::span(*all).split_at(kNonce);
    const std::optional<std::vector<uint8_t>> text = crypto::aead::Open(
        crypto::aead::AES_256_GCM_SIV, key, rest, nonce, {});
    return text ? std::string(base::as_string_view(*text)) : std::string();
  }

  static void Write(const base::FilePath& file,
                    const std::vector<uint8_t>& key,
                    const std::string& text) {
    std::vector<uint8_t> all(kNonce);
    crypto::RandBytes(all);
    const std::vector<uint8_t> sealed =
        crypto::aead::Seal(crypto::aead::AES_256_GCM_SIV, key,
                           base::as_byte_span(text), all, {});
    all.insert(all.end(), sealed.begin(), sealed.end());
    base::ImportantFileWriter::WriteFileAtomically(file,
                                                   base::as_string_view(all));
  }

  void Take(const std::string& text) {
    std::optional<base::DictValue> all =
        base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC);
    if (!all || forgot_) {
      return;
    }
    for (const auto [host, value] : *all) {
      const base::DictValue* one = value.GetIfDict();
      const base::ListValue* ways = one ? one->FindList("ways") : nullptr;
      if (!ways || places_.size() >= kPlaces || places_.contains(host)) {
        continue;
      }
      Place place;
      place.when = base::Time::FromSecondsSinceUnixEpoch(
          one->FindDouble("when").value_or(0));
      for (const base::Value& raw : *ways) {
        const base::ListValue* way = raw.GetIfList();
        if (!way || way->size() != 3 || !(*way)[0].is_string() ||
            !(*way)[1].is_bool() || place.ways.size() >= kWays) {
          continue;
        }
        const double worth = (*way)[2].GetIfDouble().value_or(0);
        const GURL origin((*way)[0].GetString());
        if (origin.SchemeIsHTTPOrHTTPS() && std::isfinite(worth)) {
          place.ways.push_back({origin.spec(), (*way)[1].GetBool(),
                                std::clamp(worth, 0.0, kMost)});
        }
      }
      if (!place.ways.empty()) {
        places_.emplace(host, std::move(place));
      }
    }
  }

  void Changed() {
    changed_ = true;
    if (!later_.IsRunning()) {
      later_.Start(FROM_HERE, kSoon, this, &Roads::Keep);
    }
  }

  std::map<std::string, Place> places_;
  bool changed_ = false;
  bool forgot_ = false;
  base::OneShotTimer later_;
  const scoped_refptr<base::SequencedTaskRunner> writer_ =
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
           base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
};

}

void OpenRoads() {
  Roads::Get().Open();
}

void KeepRoads() {
  Roads::Get().Keep();
}

void ForgetRoads(std::string_view domain, base::Time from) {
  Roads::Get().Forget(domain, from);
}

Road::Road(content::WebContents* contents)
    : content::WebContentsObserver(contents) {}

Road::~Road() = default;

bool Road::Learns() {
  return AheadAllowed() && !web_contents()->GetBrowserContext()->IsOffTheRecord() &&
         !Routes::Get().Covers(web_contents()->GetPrimaryMainFrame());
}

void Road::Go(content::NavigationHandle* handle) {
  const GURL& url = handle->GetURL();
  if (!handle->IsInPrimaryMainFrame() || handle->IsSameDocument() ||
      handle->IsServedFromBackForwardCache() || !url.SchemeIsHTTPOrHTTPS() ||
      url.GetHost() == gone_ || !Learns()) {
    return;
  }
  gone_ = url.GetHost();
  content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
  for (const Way& way : Roads::Get().From(gone_)) {
    frame->GetStoragePartition()->GetNetworkContext()->PreconnectSockets(
        1, GURL(way.origin),
        way.plain ? network::mojom::CredentialsMode::kOmit
                  : network::mojom::CredentialsMode::kInclude,
        net::NetworkAnonymizationKey::CreateSameSite(net::SchemefulSite(url)),
        frame->GetNetworkRestrictionsID(),
        net::MutableNetworkTrafficAnnotationTag(), std::nullopt,
        mojo::NullRemote());
  }
}

void Road::DidStartNavigation(content::NavigationHandle* handle) {
  if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument()) {
    gone_.clear();
  }
  Go(handle);
}

void Road::DidRedirectNavigation(content::NavigationHandle* handle) {
  Go(handle);
}

void Road::DidFinishNavigation(content::NavigationHandle* handle) {
  if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted() ||
      handle->IsSameDocument()) {
    return;
  }
  needs_.clear();
  host_ = handle->GetURL().GetHost();
  counting_ = !handle->IsServedFromBackForwardCache() &&
              !handle->IsErrorPage() &&
              handle->GetURL().SchemeIsHTTPOrHTTPS() && Learns();
}

void Road::ResourceLoadComplete(content::RenderFrameHost* frame,
                                const content::GlobalRequestID& request,
                                const GURL& original,
                                const blink::mojom::ResourceLoadInfo& info) {
  using To = network::mojom::RequestDestination;
  if (!counting_ || info.was_cached || info.net_error != net::OK ||
      !info.final_url.SchemeIsHTTPOrHTTPS() ||
      frame != web_contents()->GetPrimaryMainFrame() ||
      info.request_destination == To::kDocument ||
      info.final_url.DeprecatedGetOriginAsURL() ==
          frame->GetLastCommittedURL().DeprecatedGetOriginAsURL()) {
    return;
  }
  const To to = info.request_destination;
  const bool first = to == To::kStyle || to == To::kScript || to == To::kFont;
  std::pair<std::string, bool> need(
      info.final_url.DeprecatedGetOriginAsURL().spec(), to == To::kFont);
  if (needs_.contains(need) || needs_.size() < kMostNeeds) {
    double& worth = needs_[std::move(need)];
    worth = std::max(worth, first ? 2.0 : 1.0);
  }
}

void Road::DocumentOnLoadCompletedInPrimaryMainFrame() {
  if (std::exchange(counting_, false)) {
    Roads::Get().Learn(host_, needs_);
  }
  needs_.clear();
}

}
