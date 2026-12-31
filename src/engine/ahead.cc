#include "engine/ahead.h"

#include "engine/addons.h"

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "components/network_hints/browser/simple_network_hints_handler_impl.h"
#include "content/public/browser/preload_pipeline_info.h"
#include "content/public/browser/preloading.h"
#include "content/public/browser/preloading_trigger_type.h"
#include "content/public/browser/prerender_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/pane.h"
#include "engine/route.h"
#include "engine/saver.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/network_anonymization_key.h"
#include "net/base/schemeful_site.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/mojom/connection_change_observer_client.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr base::TimeDelta kRest = base::Milliseconds(50);
constexpr base::TimeDelta kLongestWait = base::Days(7);

bool& Allowed() {
  static bool allowed = true;
  return allowed;
}

void Connect(content::RenderFrameHost* frame, const GURL& url) {
  if (!AheadAllowed() || !frame || !url.SchemeIsHTTPOrHTTPS() ||
      Routes::Get().Covers(frame)) {
    return;
  }
  frame->GetStoragePartition()->GetNetworkContext()->PreconnectSockets(
      1, url.GetWithEmptyPath(), network::mojom::CredentialsMode::kInclude,
      net::NetworkAnonymizationKey::CreateSameSite(net::SchemefulSite(url)),
      frame->GetNetworkRestrictionsID(),
      net::MutableNetworkTrafficAnnotationTag(), std::nullopt,
      mojo::NullRemote());
}

class Press : public content::AnchorElementPreconnectDelegate {
 public:
  explicit Press(content::RenderFrameHost& frame) : frame_(frame) {}

  void MaybePreconnect(const GURL& target) override {
    if (url::Origin origin = url::Origin::Create(target); origin != last_) {
      last_ = std::move(origin);
      Connect(&*frame_, target);
    }
  }

 private:
  const raw_ref<content::RenderFrameHost> frame_;
  url::Origin last_;
};

class Prefetches : public content::PrefetchServiceDelegate {
 public:
  explicit Prefetches(std::string languages)
      : languages_(std::move(languages)) {}

  std::string GetAcceptLanguageHeader() override { return languages_; }
  GURL GetDefaultPrefetchProxyHost() override { return GURL(); }
  std::string GetAPIKey() override { return std::string(); }
  GURL GetDefaultDNSCanaryCheckURL() override { return GURL(); }
  GURL GetDefaultTLSCanaryCheckURL() override { return GURL(); }

  void ReportOriginRetryAfter(const GURL& url, base::TimeDelta wait) override {
    later_[url::Origin::Create(url)] =
        base::TimeTicks::Now() + std::min(wait, kLongestWait);
  }

  bool IsOriginOutsideRetryAfterWindow(const GURL& url) override {
    std::erase_if(later_, [](const auto& entry) {
      return entry.second <= base::TimeTicks::Now();
    });
    return !later_.contains(url::Origin::Create(url));
  }

  void ClearData() override { later_.clear(); }
  bool DisableDecoysBasedOnUserSettings() override { return true; }

  content::PreloadingEligibility IsSomePreloadingEnabled(
      bool ignore_savers) override {
    return AheadAllowed() ? content::PreloadingEligibility::kEligible
                          : content::PreloadingEligibility::kPreloadingDisabled;
  }

  bool IsExtendedPreloadingEnabled() override { return false; }
  bool IsPreloadingPrefEnabled() override { return AheadAllowed(); }
  bool IsDataSaverEnabled() override { return false; }
  bool IsBatterySaverEnabled() override { return false; }
  bool IsDomainInPrefetchAllowList(const GURL& from) override { return true; }
  bool IsContaminationExempt(const url::Origin& from) override {
    return false;
  }

  void SetAcceptLanguageHeader(std::string languages) override {
    languages_ = std::move(languages);
  }

 private:
  std::string languages_;
  std::map<url::Origin, base::TimeTicks> later_;
};

}

void AllowAhead(bool on) {
  Allowed() = on;
}

bool AheadAllowed() {
  return Allowed() && !Saving() && AddonsAllow(kLooksAhead);
}

class Wish : public content::WebContentsUserData<Wish> {
 public:
  size_t Take(size_t wanted) {
    const base::TimeTicks now = base::TimeTicks::Now();
    left_ = std::min(kMostHints,
                     left_ + (now - last_).InSecondsF() * kHintsPerSecond);
    last_ = now;
    const size_t got = std::min(wanted, static_cast<size_t>(left_));
    left_ -= static_cast<double>(got);
    return got;
  }

 private:
  friend content::WebContentsUserData<Wish>;
  explicit Wish(content::WebContents* contents)
      : content::WebContentsUserData<Wish>(*contents) {}

  static constexpr double kMostHints = 400;
  static constexpr double kHintsPerSecond = 40;

  double left_ = kMostHints;
  base::TimeTicks last_ = base::TimeTicks::Now();
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Wish);

class Hints : public network_hints::SimpleNetworkHintsHandlerImpl {
 public:
  explicit Hints(content::GlobalRenderFrameHostId frame)
      : network_hints::SimpleNetworkHintsHandlerImpl(frame), frame_(frame) {}

  void Own(mojo::SelfOwnedReceiverRef<
           network_hints::mojom::NetworkHintsHandler> self) {
    self_ = std::move(self);
  }

  void PrefetchDNS(const std::vector<url::SchemeHostPort>& hosts) override {
    const size_t some = Allowance(hosts.size());
    if (Tired(hosts.size() - some)) {
      return;
    }
    if (some && Open()) {
      std::vector<url::SchemeHostPort> open(hosts.begin(),
                                            hosts.begin() + some);
      std::erase_if(open, [](const url::SchemeHostPort& host) {
        return Routes::Get().Has(host.GetURL(), false);
      });
      network_hints::SimpleNetworkHintsHandlerImpl::PrefetchDNS(open);
    }
  }

  void Preconnect(const url::SchemeHostPort& host, bool signed_in) override {
    const size_t some = Allowance(1);
    if (Tired(1 - some)) {
      return;
    }
    if (some && Open()) {
      network_hints::SimpleNetworkHintsHandlerImpl::Preconnect(host, signed_in);
    }
  }

 private:
  size_t Allowance(size_t wanted) const {
    content::WebContents* contents = content::WebContents::FromRenderFrameHost(
        content::RenderFrameHost::FromID(frame_));
    return contents ? Wish::GetOrCreateForWebContents(contents)->Take(wanted)
                    : 0;
  }

  bool Open() const {
    content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
    return frame && AheadAllowed() && !IsAddonPage(frame) &&
           !Routes::Get().Covers(frame) &&
           !IsPane(content::WebContents::FromRenderFrameHost(frame));
  }

  bool Tired(size_t refused) {
    refused_ += refused;
    if (refused_ < kMostRefused || !self_) {
      return false;
    }
    self_->Close();
    return true;
  }

  static constexpr size_t kMostRefused = 2000;

  const content::GlobalRenderFrameHostId frame_;
  size_t refused_ = 0;
  mojo::SelfOwnedReceiverRef<network_hints::mojom::NetworkHintsHandler> self_;
};

void BindHints(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<network_hints::mojom::NetworkHintsHandler> receiver) {
  if (AheadAllowed()) {
    auto hints = std::make_unique<Hints>(frame->GetGlobalId());
    Hints* own = hints.get();
    own->Own(mojo::MakeSelfOwnedReceiver(std::move(hints),
                                         std::move(receiver)));
  }
}

std::unique_ptr<content::AnchorElementPreconnectDelegate> MakeAhead(
    content::RenderFrameHost& frame) {
  return std::make_unique<Press>(frame);
}

std::unique_ptr<content::PrefetchServiceDelegate> MakePrefetches(
    std::string languages) {
  return std::make_unique<Prefetches>(std::move(languages));
}

Ahead::Ahead(content::WebContents* contents) : contents_(contents) {}

Ahead::~Ahead() = default;

void Ahead::Hover(const GURL& url) {
  timer_.Stop();
  if (url.SchemeIsHTTPOrHTTPS() &&
      !contents_->GetPrimaryMainFrame()->GetLastCommittedOrigin().IsSameOriginWith(
          url)) {
    timer_.Start(FROM_HERE, kRest,
                 base::BindOnce(
                     [](content::WebContents* contents, const GURL& url) {
                       Connect(contents->GetPrimaryMainFrame(), url);
                     },
                     contents_.get(), url));
  }
}

void Ahead::Expect(const GURL& url, bool load) {
  if (loaded_ && expected_ == url && load) {
    return;
  }
  loaded_.reset();
  expected_ = url;
  if (!url.SchemeIsHTTPOrHTTPS() || !AheadAllowed()) {
    return;
  }
  Connect(contents_->GetPrimaryMainFrame(), url);
  if (load) {
    loaded_ = contents_->StartPrerendering(
        url, content::PreloadingTriggerType::kEmbedder, "Expected",
        net::HttpRequestHeaders(), std::nullopt, ui::PAGE_TRANSITION_TYPED,
        true, true, content::PreloadingHoldbackStatus::kUnspecified,
        content::PreloadPipelineInfo::Create(
            content::PreloadingType::kPrerender),
        nullptr, {}, {}, false, nullptr);
  }
}

void Ahead::Arrived() {
  timer_.Stop();
  loaded_.reset();
  expected_ = GURL();
}

}
