#include "engine/own.h"

#include <set>

#include "base/no_destructor.h"
#include "content/public/browser/browser_thread.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "net/base/schemeful_site.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace content {
extern bool (*g_related_pages)(const url::Origin&, const url::Origin&);
}

namespace engine {
namespace {

std::set<net::SchemefulSite>& Sites() {
  static base::NoDestructor<std::set<net::SchemefulSite>> sites;
  return *sites;
}

bool Related(const url::Origin& from, const url::Origin& to) {
  return !from.opaque() && !to.opaque() &&
         Sites().contains(net::SchemefulSite(from)) &&
         Sites().contains(net::SchemefulSite(to));
}

}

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

void SetUpOwn() {
  content::g_related_pages = &Related;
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
