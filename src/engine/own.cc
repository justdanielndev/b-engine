#include "engine/own.h"

#include <algorithm>
#include <deque>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/route.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/schemeful_site.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/is_potentially_trustworthy.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace content {
extern bool (*g_related_pages)(NavigationHandle&,
                               const url::Origin&,
                               const url::Origin&);
extern void (*g_moving_page)(int64_t);
extern bool (*g_covered_page)(RenderFrameHost*);
}

namespace engine {
namespace {

constexpr size_t kMostNames = 32;
constexpr size_t kMostMovers = 64;

std::deque<int64_t>& Movers() {
  static base::NoDestructor<std::deque<int64_t>> movers;
  return *movers;
}

std::set<net::SchemefulSite>& Sites() {
  static base::NoDestructor<std::set<net::SchemefulSite>> sites;
  return *sites;
}

class Given : public content::DocumentUserData<Given> {
 public:
  const std::string& to() const { return to_; }

 private:
  friend class content::DocumentUserData<Given>;
  Given(content::RenderFrameHost* frame, std::string to)
      : content::DocumentUserData<Given>(frame), to_(std::move(to)) {}

  const std::string to_;

  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(Given);

std::string Named(const net::HttpResponseHeaders* headers,
                  std::string_view name) {
  return headers ? headers->GetNormalizedHeader(name).value_or(std::string())
                 : std::string();
}

bool Lists(std::string_view list, const url::Origin& origin) {
  if (!network::IsOriginPotentiallyTrustworthy(origin)) {
    return false;
  }
  std::vector<std::string_view> names = base::SplitStringPiece(
      list, " ,", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (names.size() > kMostNames) {
    return false;
  }
  return std::ranges::any_of(names, [&](std::string_view name) {
    if (name == origin.Serialize()) {
      return true;
    }
    const std::string scheme = base::StrCat({origin.scheme(), "://"});
    if (!name.starts_with(scheme) ||
        !name.substr(scheme.size()).starts_with("*.")) {
      return false;
    }
    const GURL base(base::StrCat({scheme, name.substr(scheme.size() + 2)}));
    return base.is_valid() && base.EffectiveIntPort() == origin.port() &&
           !net::registry_controlled_domains::GetDomainAndRegistry(
                base, net::registry_controlled_domains::
                          INCLUDE_PRIVATE_REGISTRIES)
                .empty() &&
           origin.DomainIs(base.GetHost()) && origin.host() != base.GetHost();
  });
}

bool Related(content::NavigationHandle& handle,
             const url::Origin& from,
             const url::Origin& to) {
  if (from.opaque() || to.opaque() || !handle.IsInPrimaryMainFrame()) {
    return false;
  }
  if (Sites().contains(net::SchemefulSite(from)) &&
      Sites().contains(net::SchemefulSite(to))) {
    return true;
  }
  const Given* given = Given::GetForCurrentDocument(
      handle.GetWebContents()->GetPrimaryMainFrame());
  return given && Lists(given->to(), to) &&
         Lists(Named(handle.GetResponseHeaders(), "Page-Motion-From"), from);
}

}

const char kNewest[] =
    "AOMAriaRelationshipPropertiesAriaOwns,AccessKeyLabel,"
    "CSSAnimationIterationComposite,CSSColorMixVariadic,"
    "CSSLangExtendedRanges,CSSTextTransformFullSizeKana,"
    "CSSTextTransformFullWidth,CSSTimelineScopeAll,ExtendedTextMetrics,"
    "HeadingOffset,InputTypeColorEnhancements,"
    "WebVTTLineAndPositionAlignment,WebVTTRegions";
const char kNotYet[] = "AudioVideoTracks";

extern const char kNext[] =
    "CSSGridLanesLayout,CSSGridLanesCrossTrackReadingFlow,CSSMixins,"
    "CSSIdentFunction,CSSInheritFunction,CSSCrossFade,CSSCustomMedia,"
    "CSSLineClamp,CSSContainerProgressNotation,CSSMediaProgressNotation,"
    "CSSProgressNotationNoClamp,CSSPseudoHasSlotted,CSSScopeImport,"
    "CSSTextAlignMatchParent,CSSTextDecorationSkipSpaces,"
    "CSSHangingPunctuation,CSSTextSpacing,CSSTreeScopedScrollTimeline,"
    "CSSTimelineScopeGlobal,CSSViewTransitionAutoName,TwoPhaseViewTransition,"
    "ViewTransitionShadowRoots,NavigateEventDeferCrossDocumentCommit,"
    "CSSAnimationNavigationBehavior,RouteMatching,EventTrigger,GroupEffect,"
    "BasicShapeCornerRadius,CSSBorderRadiusSideShorthands,"
    "CSSCaretColorWithOptionalSecondValue,CSSImageAnimation,"
    "CSSPaintAPIArguments,CSSLinkParametersProperty,"
    "CSSTextTransformFullWidth,CSSTextTransformFullSizeKana,"
    "CSSTextTransformMultiKeyword,CSSUserSelectContain,CssMaxContentSizing,"
    "CssSizeShrinkContent,CSSPseudoElementInterface,"
    "CSSPseudoElementScrollButton,CSSPseudoElementSelectorText,"
    "CSSCounterResetReversed,CSSScrollSnapTypePair,OverscrollAreas,"
    "SingleAxisScrollContainers,SingleAxisScrollContainersForScrollSnap,"
    "DeclarativeCSSModules,DeclarativeCSSModulesStyleTag,DeclarativeFragment,"
    "DeclarativeSkeletons,ModuleLinkStyleSheet,AppearanceBase,"
    "CustomizableCombobox,CustomizableSelectMultiplePopup,"
    "CustomizableSelectNewUAStyles,FilterableSelect,InputInSelect,"
    "SelectedcontentMultiple,SelectedcontentelementAttribute,MenuElements,"
    "HTMLSwitchAttribute,HTMLInterestForInterestButtonPseudo,"
    "HTMLCommandForScrollCommands,HTMLCommandActionsV2,"
    "HTMLElementScrollParent,Focusgroup,FocusgroupV2,DialogNewFocusBehavior,"
    "KeyboardAccessibleTooltip,InvertedColors,PrefersReducedData,"
    "Canvas2dLayers,Canvas2dLayersWithOptions,Canvas2dCanvasFilter,"
    "Canvas2dMesh,CanvasGradientCSSColor4,CanvasHDR,CanvasToneMapping,"
    "SvgCss3dTransforms,SvgPathLengthCssProperty,SVGPathDataAPI,"
    "ElementInternalsBehaviors,ScrollIntoViewAlignAuto,"
    "SetSequentialFocusStartingPoint,TextEmphasisPositionAuto,"
    "IncrementalFontTransfer,GeometryUtils,GeometryUtilsForCSSPseudoElement,"
    "DisplayContentsFocusable,FractionalScrollOffsets,"
    "ScrollTimelineCurrentTime,InputDefaultIndeterminateAttribute,"
    "SignatureBasedInlineIntegrity,TrustedTypesFromLiteral,FetchRetry";

bool IsOwn(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() &&
         Sites().contains(net::SchemefulSite(url));
}

void KeepGiven(content::NavigationHandle* handle) {
  std::string to = Named(handle->GetResponseHeaders(), "Page-Motion-To");
  if (!to.empty() && !handle->IsPageActivation()) {
    Given::CreateForCurrentDocument(handle->GetRenderFrameHost(),
                                    std::move(to));
  }
}

bool MovesItself(int64_t navigation) {
  return std::ranges::contains(Movers(), navigation);
}

void SetUpOwn() {
  content::g_related_pages = &Related;
  content::g_covered_page = [](content::RenderFrameHost* frame) {
    return Routes::Get().Covers(frame);
  };
  content::g_moving_page = [](int64_t navigation) {
    Movers().push_back(navigation);
    if (Movers().size() > kMostMovers) {
      Movers().pop_front();
    }
  };
}

}

bool EngineOwn(EngineText site, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url(engine::View(site));
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  if (on) {
    engine::Sites().insert(net::SchemefulSite(url));
  } else {
    engine::Sites().erase(net::SchemefulSite(url));
  }
  return true;
}
