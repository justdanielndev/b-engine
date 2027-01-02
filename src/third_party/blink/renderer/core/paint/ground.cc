#include "third_party/blink/renderer/core/paint/ground.h"

#include <cmath>
#include <utility>

#include "base/no_destructor.h"
#include "third_party/blink/renderer/core/css/properties/longhands.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/fullscreen/fullscreen.h"
#include "third_party/blink/renderer/core/layout/layout_box.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/page/page.h"
#include "third_party/blink/renderer/core/page/page_animator.h"
#include "third_party/blink/renderer/core/paint/fragment_data.h"
#include "third_party/blink/renderer/core/paint/paint_info.h"
#include "third_party/blink/renderer/core/paint/paint_layer.h"
#include "third_party/blink/renderer/core/paint/paint_layer_paint_order_iterator.h"
#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/graphics/compositor_element_id.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context.h"
#include "third_party/blink/renderer/platform/graphics/paint/drawing_recorder.h"
#include "third_party/blink/renderer/platform/graphics/paint/effect_paint_property_node.h"
#include "third_party/blink/renderer/platform/graphics/paint/scoped_paint_chunk_properties.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_set.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"

namespace blink {
namespace {

constexpr int kDeepest = 12;
constexpr int kWidest = 16;
constexpr double kBrightest = 0.06;

class Ground final : public GarbageCollected<Ground> {
 public:
  void Trace(Visitor* visitor) const {
    visitor->Trace(carries);
    visitor->Trace(bars);
  }

  int alpha = 255;
  std::optional<Color> color;
  bool flat = false;
  HeapHashSet<WeakMember<const LayoutObject>> carries;
  HeapHashMap<WeakMember<const LayoutObject>,
              Member<const EffectPaintPropertyNode>>
      bars;
};

using Grounds = GCedHeapHashMap<WeakMember<Page>, Member<Ground>>;

Grounds& All() {
  static base::NoDestructor<Persistent<Grounds>> all(
      MakeGarbageCollected<Grounds>());
  return **all;
}

Ground* Of(const Document& document) {
  if (All().empty() || !document.GetPage() ||
      !document.IsInOutermostMainFrame()) {
    return nullptr;
  }
  const auto found = All().find(document.GetPage());
  return found == All().end() ? nullptr : found->value.Get();
}

Color Fill(const LayoutObject& object) {
  return object.Style().VisitedDependentColor(
      GetCSSPropertyBackgroundColor());
}

bool IsDark(const Color& color) {
  const SkColor4f all = color.toSkColor4f();
  auto light = [](float one) {
    return one <= 0.04045f ? one / 12.92 : std::pow((one + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * light(all.fR) + 0.7152 * light(all.fG) +
             0.0722 * light(all.fB) <=
         kBrightest;
}

bool IsPlain(const ComputedStyle& style) {
  return !style.HasNonInitialOpacity() && !style.HasNonInitialFilter() &&
         !style.HasBlendMode() && !style.HasMask() && !style.HasClipPath() &&
         !style.HasNonInitialBackdropFilter();
}

bool IsSheet(const ComputedStyle& style) {
  return !style.HasBackgroundImage() && !style.HasBorderRadius() &&
         style.BackgroundClip() == EFillBox::kBorder;
}

bool Covers(const LayoutBox& box, const LayoutView& view) {
  const gfx::Rect at = box.AbsoluteBoundingBoxRect(
      {MapCoordinatesMode::kIgnoreScrollOffset});
  const gfx::Rect whole = ToPixelSnappedRect(
      box.Style().GetPosition() == EPosition::kFixed ? view.ViewRect()
                                                        : view.DocumentRect());
  return at.x() <= whole.x() && at.y() <= whole.y() &&
         at.right() >= whole.right() && at.bottom() >= whole.bottom();
}

bool HasBelow(const LayoutObject* object, const Ground& ground) {
  const auto* box = DynamicTo<LayoutBox>(object);
  if (!box || !box->Layer()) {
    return false;
  }
  PaintLayerPaintOrderIterator below(box->Layer(), kNegativeZOrderChildren);
  while (const PaintLayer* one = below.Next()) {
    if (!ground.carries.Contains(&one->GetLayoutObject())) {
      return true;
    }
  }
  return false;
}

void Find(LocalFrameView& frame, Ground& ground) {
  LayoutView* view = frame.GetLayoutView();
  Document& document = *frame.GetFrame().GetDocument();
  const Element* element = document.documentElement();
  const LayoutObject* root = element ? element->GetLayoutObject() : nullptr;
  if (ground.alpha == 255 || !view || !root || !root->IsBox() ||
      document.IsPrintingOrPaintingPreview() || document.InForcedColorsMode() ||
      Fullscreen::FullscreenElementFrom(document) ||
      view->Style().ColorSchemeForced() ||
      view->Style().HasBackgroundImage() || !IsPlain(root->Style())) {
    return;
  }
  view->Layer()->UpdateDescendantDependentFlags();
  if (view->Layer()->HasNonIsolatedDescendantWithBlendMode() ||
      To<LayoutBox>(root)->Layer()->HasNonIsolatedDescendantWithBlendMode()) {
    return;
  }
  Color color = frame.BaseBackgroundColor().Blend(Fill(*view));
  const Color first = color;
  const LayoutObject* at = root;
  for (int deep = 0; at && deep < kDeepest; ++deep) {
    const LayoutObject* next = nullptr;
    int wide = 0;
    for (const LayoutObject* one = at->SlowFirstChild(); one && wide < kWidest;
         one = one->NextSibling(), ++wide) {
      const auto* box = DynamicTo<LayoutBox>(one);
      if (box && box->Style().Visibility() == EVisibility::kVisible &&
          Covers(*box, *view)) {
        next = box;
        break;
      }
    }
    if (!next) {
      break;
    }
    const ComputedStyle& style = next->Style();
    if (!IsPlain(style) || style.HasTransform() ||
        (style.GetPosition() != EPosition::kStatic &&
         style.EffectiveZIndex() > 0)) {
      break;
    }
    if (!To<LayoutBox>(next)->BackgroundTransfersToView()) {
      if (style.HasBackgroundImage()) {
        return;
      }
      const Color fill = Fill(*next);
      if (fill.IsOpaque() && IsSheet(style)) {
        color = fill;
        ground.carries.insert(next);
      } else if (!fill.IsFullyTransparent()) {
        break;
      }
    }
    at = next;
  }
  ground.flat = !HasBelow(view, ground) && !HasBelow(root, ground);
  if (!ground.flat) {
    ground.carries.clear();
    color = first;
  }
  if (color.IsOpaque() && IsDark(color)) {
    color.SetAlpha(ground.alpha / 255.0f);
    ground.color = color;
  }
}

bool IsBar(const LayoutBox& box, const Ground& ground) {
  const ComputedStyle& style = box.Style();
  if (!ground.color || ground.carries.Contains(&box) ||
      (style.GetPosition() != EPosition::kFixed &&
       style.GetPosition() != EPosition::kSticky) ||
      !IsSheet(style) || box.IsTablePart() || box.IsFragmented() ||
      !box.FirstFragment().HasLocalBorderBoxProperties()) {
    return false;
  }
  Color color = *ground.color;
  color.SetAlpha(1);
  return Fill(box) == color &&
         &box.FirstFragment().LocalBorderBoxProperties().Effect().Unalias() ==
             &box.View()
                  ->FirstFragment()
                  .ContentsProperties()
                  .Effect()
                  .Unalias();
}

}

void SetGroundShare(Page& page, int alpha) {
  if (All().empty() && alpha == 255) {
    return;
  }
  auto added = All().insert(&page, nullptr);
  if (added.is_new_entry) {
    added.stored_value->value = MakeGarbageCollected<Ground>();
  }
  Ground& ground = *added.stored_value->value;
  if (std::exchange(ground.alpha, alpha) == alpha) {
    return;
  }
  auto* frame = DynamicTo<LocalFrame>(page.MainFrame());
  if (frame && frame->View() && frame->View()->GetLayoutView()) {
    frame->View()->GetLayoutView()->SetBackgroundNeedsFullPaintInvalidation();
    page.Animator().ScheduleVisualUpdate(frame);
  }
}

void UpdateGround(LocalFrameView& view) {
  const Document* document = view.GetFrame().GetDocument();
  Ground* ground = document ? Of(*document) : nullptr;
  if (!ground) {
    return;
  }
  const std::optional<Color> color = std::exchange(ground->color, std::nullopt);
  const bool flat = std::exchange(ground->flat, false);
  HeapHashSet<WeakMember<const LayoutObject>> carries;
  carries.swap(ground->carries);
  Find(view, *ground);
  if (view.GetLayoutView() &&
      (color != ground->color || flat != ground->flat ||
       carries != ground->carries)) {
    view.GetLayoutView()->SetSubtreeShouldDoFullPaintInvalidation();
    view.GetLayoutView()->SetBackgroundNeedsFullPaintInvalidation();
  }
}

std::optional<Color> GroundOf(const Document& document) {
  const Ground* ground = Of(document);
  return ground && !document.IsPrintingOrPaintingPreview() ? ground->color
                                                           : std::nullopt;
}

bool IsGround(const LayoutBox& box) {
  const Ground* ground = Of(box.GetDocument());
  if (!ground || !ground->color ||
      box.GetDocument().IsPrintingOrPaintingPreview()) {
    return false;
  }
  if (ground->carries.Contains(&box) || IsBar(box, *ground)) {
    return true;
  }
  Color color = *ground->color;
  color.SetAlpha(1);
  if (Fill(box) != color) {
    return false;
  }
  const LayoutView* view = box.View();
  for (const LayoutObject* one = &box; one && one != view;
       one = one->Parent()) {
    const ComputedStyle& style = one->Style();
    const auto* each = DynamicTo<LayoutBox>(one);
    if (ground->carries.Contains(one)) {
      continue;
    }
    if (each && IsBar(*each, *ground)) {
      return true;
    }
    if (style.HasBackgroundImage() || !IsPlain(style) || one->IsFloating() ||
        style.GetPosition() != EPosition::kStatic || style.HasTransform()) {
      return false;
    }
    const Color fill = Fill(*one);
    if (!fill.IsFullyTransparent() && fill != color &&
        !(each && each->BackgroundTransfersToView())) {
      return false;
    }
  }
  return ground->flat;
}

void PaintBar(const PaintInfo& info,
              const LayoutBox& box,
              const PhysicalRect& rect,
              const DisplayItemClient& client) {
  Ground* ground = Of(box.GetDocument());
  if (!ground || box.GetDocument().IsPrintingOrPaintingPreview() ||
      !IsBar(box, *ground)) {
    return;
  }
  PaintController& controller = info.context.GetPaintController();
  const PropertyTreeStateOrAlias& now =
      controller.CurrentPaintChunkProperties();
  auto& kept = ground->bars.insert(&box, nullptr).stored_value->value;
  if (!kept || kept->Parent() != &now.Effect() ||
      &kept->LocalTransformSpace() != &now.Transform() ||
      kept->OutputClip() != &now.Clip()) {
    EffectPaintPropertyNode::State state;
    state.local_transform_space = &now.Transform();
    state.output_clip = &now.Clip();
    state.blend_mode = SkBlendMode::kSrc;
    state.compositor_element_id =
        CompositorElementIdFromUniqueObjectId(NewUniqueObjectId());
    kept = EffectPaintPropertyNode::Create(now.Effect(), std::move(state));
  }
  ScopedPaintChunkProperties scoped(controller, *kept, client,
                                    DisplayItem::kFixedAttachmentBackground);
  if (DrawingRecorder::UseCachedDrawingIfPossible(
          info.context, client, DisplayItem::kFixedAttachmentBackground)) {
    return;
  }
  const gfx::Rect at = ToPixelSnappedRect(rect);
  DrawingRecorder recorder(info.context, client,
                           DisplayItem::kFixedAttachmentBackground, at);
  info.context.FillRect(at, *ground->color, AutoDarkMode::Disabled());
}

}
