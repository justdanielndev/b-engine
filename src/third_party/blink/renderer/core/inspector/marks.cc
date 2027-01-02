#include "third_party/blink/renderer/core/inspector/marks.h"

#include "base/time/time.h"
#include "third_party/blink/renderer/core/css/css_property_names.h"
#include "third_party/blink/renderer/core/css/media_values.h"
#include "third_party/blink/renderer/core/css/properties/longhands.h"
#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/layout/layout_box.h"
#include "third_party/blink/renderer/core/layout/layout_embedded_content.h"
#include "third_party/blink/renderer/core/layout/layout_inline.h"
#include "third_party/blink/renderer/core/layout/layout_object.h"
#include "third_party/blink/renderer/core/layout/layout_text.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/paint/contoured_border_geometry.h"
#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/geometry/contoured_rect.h"
#include "ui/gfx/geometry/quad_f.h"

namespace blink {

namespace {

constexpr base::TimeDelta kMoves = base::Milliseconds(130);
constexpr float kWholePage = 0.9f;
constexpr wtf_size_t kMostLines = 200;
constexpr int kMostSeen = 500;
constexpr wtf_size_t kMostNear = 80;

DOMNodeId g_last = kInvalidDOMNodeId;
base::TimeTicks g_until;

std::unique_ptr<protocol::ListValue> Numbers(std::initializer_list<float> all) {
  auto list = protocol::ListValue::create();
  for (float one : all) {
    list->pushValue(protocol::FundamentalValue::create(one));
  }
  return list;
}

std::unique_ptr<protocol::ListValue> Channels(const Color& color) {
  const SkColor4f raw = color.toSkColor4f();
  return Numbers({raw.fR * 255, raw.fG * 255, raw.fB * 255});
}

std::unique_ptr<protocol::ListValue> Sides(const PhysicalBoxStrut& strut,
                                           float zoom) {
  return Numbers({strut.top.ToFloat() / zoom, strut.right.ToFloat() / zoom,
                  strut.bottom.ToFloat() / zoom, strut.left.ToFloat() / zoom});
}

struct Under {
  Color behind;
  Color ground;
  bool picture = false;
};

Under LookUnder(const LayoutObject& object, LocalFrameView& main) {
  Under under;
  under.ground = main.DocumentBackgroundColor();
  Color over = Color::kTransparent;
  bool done = false;
  bool whole = false;
  const gfx::Size view = main.Size();
  const LayoutObject* at = object.Parent();
  const LocalFrameView* frame = object.GetFrameView();
  while (frame && !(done && whole)) {
    for (; at && !(done && whole); at = at->Parent()) {
      const ComputedStyle& style = at->Style();
      if (style.HasBackgroundImage() && !done) {
        under.picture = true;
      }
      const Color color =
          style.VisitedDependentColor(GetCSSPropertyBackgroundColor());
      if (color.IsFullyTransparent()) {
        continue;
      }
      if (!done) {
        over = color.Blend(over);
        done = over.IsOpaque();
      }
      if (const auto* box = DynamicTo<LayoutBox>(at);
          box && color.IsOpaque() && !whole &&
          box->PhysicalBorderBoxRect().Width().ToFloat() >=
              view.width() * kWholePage &&
          box->PhysicalBorderBoxRect().Height().ToFloat() >=
              view.height() * kWholePage) {
        under.ground = color;
        whole = true;
      }
    }
    const LayoutEmbeddedContent* owner = frame->GetFrame().OwnerLayoutObject();
    if (!owner) {
      break;
    }
    at = owner;
    frame = owner->GetFrameView();
  }
  under.behind = done ? over : main.DocumentBackgroundColor().Blend(over);
  return under;
}

std::unique_ptr<protocol::ListValue> Near(const LayoutObject& object,
                                          const LocalFrameView& frame,
                                          const gfx::Size& view,
                                          float scale,
                                          bool& picture) {
  auto near = protocol::ListValue::create();
  const float large = view.Area64() / 4.0f;
  const gfx::Rect self =
      frame.FrameToViewport(object.AbsoluteBoundingBoxRect());
  int left = kMostSeen;
  for (const LayoutObject* inside = &object;
       inside->Parent() && left > 0 && near->size() < kMostNear;
       inside = inside->Parent()) {
    const LayoutObject* const around = inside->Parent();
    const LayoutObject* at = around->SlowFirstChild();
    while (at && left-- > 0 && near->size() < kMostNear) {
      if (at == inside) {
        at = at->NextInPreOrderAfterChildren(around);
        continue;
      }
      const ComputedStyle& style = at->Style();
      const auto* text = DynamicTo<LayoutText>(at);
      const bool shows =
          text ? !text->TransformedText().ContainsOnlyWhitespaceOrEmpty()
               : at->IsLayoutReplaced() || style.HasBackground() ||
                     style.HasBorder();
      bool whole = false;
      if (shows && style.Visibility() == EVisibility::kVisible) {
        const gfx::Rect rect =
            frame.FrameToViewport(at->AbsoluteBoundingBoxRect());
        const float area = rect.size().Area64();
        if (at->IsLayoutReplaced() || style.HasBackgroundImage()) {
          picture |= gfx::IntersectRects(rect, self).size().Area64() * 4 >
                     self.size().Area64();
        }
        if (rect.Intersects(gfx::Rect(view)) && area > 0 && area < large) {
          near->pushValue(Numbers({rect.x() * scale, rect.y() * scale,
                                   rect.width() * scale,
                                   rect.height() * scale}));
          whole = true;
        }
      }
      at = whole ? at->NextInPreOrderAfterChildren(around)
                 : at->NextInPreOrder(around);
    }
  }
  return near;
}

}

std::unique_ptr<protocol::DictionaryValue> BuildMarks(Node* node,
                                                      float scale,
                                                      bool leads) {
  const LayoutObject* object = node->GetLayoutObject();
  LocalFrameView* frame = node->GetDocument().View();
  if (!object || !frame) {
    return nullptr;
  }
  LocalFrame& root = frame->GetFrame().LocalFrameRoot();
  auto marks = protocol::DictionaryValue::create();
  const DOMNodeId key = node->GetDomNodeId();
  marks->setInteger("key", key);
  marks->setBoolean("leads", leads);
  const bool still =
      MediaValues::CreateDynamicIfFrameExists(&root)->PrefersReducedMotion();
  marks->setBoolean("still", still);
  if (leads && key != g_last) {
    g_last = key;
    g_until = still ? base::TimeTicks() : base::TimeTicks::Now() + kMoves;
  }

  Under under = LookUnder(*object, *root.View());
  marks->setArray("behind", Channels(under.behind));
  marks->setArray("ground", Channels(under.ground));
  if (leads) {
    marks->setArray("near", Near(*object, *frame, root.View()->Size(), scale,
                                 under.picture));
  }
  marks->setBoolean("picture", under.picture);
  const ComputedStyle& style = object->Style();
  marks->setArray("inside",
                  Channels(under.behind.Blend(style.VisitedDependentColor(
                      GetCSSPropertyBackgroundColor()))));
  marks->setBoolean("filled",
                    object->IsLayoutReplaced() || style.HasBackgroundImage());

  const float zoom = style.EffectiveZoom();
  if (const auto* box = DynamicTo<LayoutBox>(object)) {
    const PhysicalRect rect = box->PhysicalBorderBoxRect();
    const FloatRoundedRect::Radii radii =
        ContouredBorderGeometry::PixelSnappedContouredBorder(box->Style(),
                                                             rect)
            .GetRadii();
    marks->setArray("size", Numbers({rect.Width().ToFloat() / zoom,
                                     rect.Height().ToFloat() / zoom}));
    auto corners = protocol::ListValue::create();
    for (const gfx::SizeF& corner : {radii.TopLeft(), radii.TopRight(),
                                     radii.BottomRight(), radii.BottomLeft()}) {
      corners->pushValue(
          protocol::FundamentalValue::create(corner.width() / zoom));
      corners->pushValue(
          protocol::FundamentalValue::create(corner.height() / zoom));
    }
    marks->setArray("radii", std::move(corners));
    marks->setArray("margin", Sides(box->MarginOutsets(), zoom));
    marks->setArray("padding", Sides(box->PaddingOutsets(), zoom));
  } else if (const auto* line = DynamicTo<LayoutInline>(object)) {
    PhysicalBoxStrut margin = line->MarginOutsets();
    margin.top = LayoutUnit();
    margin.bottom = LayoutUnit();
    marks->setArray("margin", Sides(margin, zoom));
    marks->setArray("padding", Sides(line->PaddingOutsets(), zoom));
  }
  if (!object->IsBox()) {
    Vector<gfx::QuadF> quads;
    object->AbsoluteQuads(quads);
    if (quads.size() > 1 && quads.size() <= kMostLines) {
      auto lines = protocol::ListValue::create();
      for (const gfx::QuadF& quad : quads) {
        std::array<gfx::PointF, 4> points = {quad.p1(), quad.p2(), quad.p3(),
                                             quad.p4()};
        auto list = protocol::ListValue::create();
        for (const gfx::PointF& point : points) {
          const gfx::PointF moved = frame->FrameToViewport(point);
          list->pushValue(
              protocol::FundamentalValue::create(moved.x() * scale));
          list->pushValue(
              protocol::FundamentalValue::create(moved.y() * scale));
        }
        lines->pushValue(std::move(list));
      }
      marks->setArray("lines", std::move(lines));
    }
  }
  return marks;
}

bool MarksMove() {
  return base::TimeTicks::Now() < g_until;
}

}
