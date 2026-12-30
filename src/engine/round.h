#ifndef ENGINE_ROUND_H_
#define ENGINE_ROUND_H_

#include <algorithm>
#include <array>
#include <cmath>

#include "base/command_line.h"
#include "base/no_destructor.h"
#include "engine/rounds.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/editing/frame_selection.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/layout/inline/inline_cursor.h"
#include "third_party/blink/renderer/core/layout/layout_replaced.h"
#include "third_party/blink/renderer/core/layout/layout_text.h"
#include "third_party/blink/renderer/core/layout/layout_text_combine.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/layout/physical_box_fragment.h"
#include "third_party/blink/renderer/core/paint/fragment_data.h"
#include "third_party/blink/renderer/core/paint/object_paint_invalidator.h"
#include "third_party/blink/renderer/core/paint/paint_layer.h"
#include "third_party/blink/renderer/platform/geometry/float_rounded_rect.h"
#include "third_party/blink/renderer/platform/geometry/path.h"
#include "third_party/blink/renderer/platform/geometry/path_builder.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context_state_saver.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/wtf/hash_functions.h"
#include "ui/gfx/geometry/rect_conversions.h"

namespace blink {

uint64_t g_selections = 0;

bool RoundsOn() {
  static const bool on =
      base::CommandLine::ForCurrentProcess()->HasSwitch("rounds");
  return on;
}

namespace {

constexpr wtf_size_t kMostPieces = 20000;
constexpr wtf_size_t kFewPieces = 400;
constexpr float kPart = 0.24f;
constexpr float kMostRound = 5;
constexpr float kStep = 5;

struct Shape {
  DISALLOW_NEW();
  gfx::Rect was;
  gfx::Rect box;
  std::array<float, 4> out = {};
  std::array<float, 4> beside = {};
  std::array<float, 4> beyond = {};
  bool operator==(const Shape&) const = default;
  bool Plain() const {
    return out == std::array<float, 4>() && beside == out && beyond == out &&
           was == box;
  }
};

struct Piece {
  DISALLOW_NEW();
  const void* item = nullptr;
  const void* next = nullptr;
  UntracedMember<const LayoutObject> of;
  std::array<const void*, 3> room = {};
  Shape shape;
  float most = 0;
  bool whole = false;
  bool text = false;
  wtf_size_t bar = 0;
};

struct Bar {
  DISALLOW_NEW();
  std::array<const void*, 3> room = {};
  gfx::Rect box;
  float most = 0;
  bool whole = true;
};

class Bars {
 public:
  explicit Bars(Vector<Bar>& all) : all_(all) {
    for (wtf_size_t n = 0; n < all.size(); ++n) {
      const gfx::Rect& box = all[n].box;
      for (int row = Row(box.y());
           row <= Row(box.bottom() - 1) && row - Row(box.y()) < 64; ++row)
        rows_.insert(Key(all[n].room, row), Vector<wtf_size_t>())
            .stored_value->value.push_back(n);
    }
  }

  bool Covers(const Bar& of, int x, int y, int right, int down) const {
    return At(of, right > 0 ? x : x - 1, down > 0 ? y : y - 1);
  }
  bool At(const Bar& of, int x, int y) const {
    const auto row = rows_.find(Key(of.room, Row(y)));
    if (row == rows_.end())
      return false;
    return std::ranges::any_of(row->value, [&](wtf_size_t n) {
      return all_[n].room == of.room && all_[n].box.Contains(x, y);
    });
  }
  template <typename Do>
  void Near(const Bar& of, int y, Do&& what) const {
    const auto row = rows_.find(Key(of.room, Row(y)));
    if (row == rows_.end())
      return;
    for (wtf_size_t n : row->value)
      if (all_[n].room == of.room && all_[n].box.y() <= y &&
          all_[n].box.bottom() > y)
        what(all_[n]);
  }

 private:
  static int Row(int y) { return y >> 6; }
  static uint64_t Key(const std::array<const void*, 3>& room, int row) {
    uint64_t key = static_cast<uint32_t>(row) * 0x9E3779B97F4A7C15ull;
    for (const void* one : room)
      key = (key ^ (reinterpret_cast<uintptr_t>(one) >> 4)) *
            0x9E3779B97F4A7C15ull;
    return (key >> 1) + 1;
  }
  Vector<Bar>& all_;
  HashMap<uint64_t, Vector<wtf_size_t>> rows_;
};

class Shapes final : public GarbageCollected<Shapes> {
 public:
  void Trace(Visitor* visitor) const { visitor->Trace(sums_); }

  HashMap<const void*, Shape> all_;
  HeapHashMap<WeakMember<const LayoutObject>, unsigned> sums_;
  unsigned layouts_ = 0;
  uint64_t selections_ = 0;
  bool many_ = false;
};

using AllShapes = GCedHeapHashMap<WeakMember<const LocalFrame>, Member<Shapes>>;
AllShapes& Known() {
  static base::NoDestructor<Persistent<AllShapes>> known(
      MakeGarbageCollected<AllShapes>());
  return **known;
}

std::array<const void*, 3> RoomOf(const LayoutObject* box, wtf_size_t part) {
  for (; box; box = box->Container()) {
    const FragmentDataList& parts = box->FragmentList();
    const FragmentData& data = parts.at(std::min(part, parts.size() - 1));
    if (!data.HasLocalBorderBoxProperties())
      continue;
    const auto state = data.ContentsProperties();
    return {&state.Transform(), &state.Clip(), &state.Effect()};
  }
  return {};
}

bool Collect(const LocalFrame& frame, Vector<Piece>& pieces) {
  const FrameSelection& selection = frame.Selection();
  const LayoutView* view = frame.GetDocument()->GetLayoutView();
  wtf_size_t seen = 0;
  for (const LayoutObject* one = view; one;) {
    if (++seen > 4 * kMostPieces)
      return false;

    if (one != view && !one->IsAnonymous() &&
        one->GetSelectionState() == SelectionState::kNone) {
      one = one->NextInPreOrderAfterChildren(view);
      continue;
    }
    const auto* text = DynamicTo<LayoutText>(one);
    const bool picture =
        one->IsLayoutReplaced() && one->IsInLayoutNGInlineFormattingContext();
    if ((text || picture) && one->IsSelected() &&
        one->IsInLayoutNGInlineFormattingContext() &&
        one->Style().Visibility() == EVisibility::kVisible &&
        !IsA<LayoutTextCombine>(one->Parent())) {
      InlineCursor cursor;
      for (cursor.MoveTo(*one); cursor;
           cursor.MoveToNextForSameLayoutObject()) {
        const FragmentItem* item = cursor.Current().Item();
        const LayoutBox* block = cursor.ContainerFragment().OwnerLayoutBox();
        if (!item || !block || item->IsHiddenDueToLayout() ||
            item->IsSvgText() ||
            cursor.ContainerFragmentIndex() >= block->FragmentList().size())
          continue;
        Piece piece;
        PhysicalRect rect;
        if (text) {
          if (!item->IsText() || !item->TextLength() ||
              (!item->TextShapeResult() && !item->IsLineBreak()))
            continue;
          const LayoutSelectionStatus status =
              selection.ComputeLayoutSelectionStatus(cursor);
          if (!status.HasValidRange())
            continue;
          rect = cursor.CurrentLocalSelectionRectForText(status);
          piece.whole = selection.ComputePaintingSelectionStateForCursor(
                            cursor.Current()) == SelectionState::kInside;
        } else {
          rect = cursor.CurrentLocalSelectionRectForReplaced();
        }
        const FragmentData& data =
            block->FragmentList().at(cursor.ContainerFragmentIndex());
        rect.offset += item->OffsetInContainerFragment() + data.PaintOffset();
        piece.shape.was = piece.shape.box = ToPixelSnappedRect(rect);
        if (piece.shape.box.IsEmpty())
          continue;
        piece.item = item;
        InlineCursor after = cursor;
        after.MoveToNextInlineLeaf();
        if (after)
          piece.next = after.Current().Item();
        piece.of = one;
        piece.room = RoomOf(block, cursor.ContainerFragmentIndex());
        piece.text = !!text;
        const int high = one->Style().IsHorizontalWritingMode()
                             ? piece.shape.box.height()
                             : piece.shape.box.width();
        piece.most =
            std::min(kPart * high, kMostRound * one->Style().EffectiveZoom());
        pieces.push_back(piece);
        if (pieces.size() > kMostPieces)
          return false;
      }
    }
    one = one->NextInPreOrder(view);
  }
  return true;
}

gfx::Rect Turned(const gfx::Rect& box) {
  return gfx::Rect(box.y(), box.x(), box.height(), box.width());
}

void Work(Vector<Piece>& pieces) {
  std::ranges::sort(pieces, [](const Piece& a, const Piece& b) {
    return std::tuple(a.room, a.shape.box.y(), a.shape.box.bottom(),
                      a.shape.box.x()) < std::tuple(b.room, b.shape.box.y(),
                                                    b.shape.box.bottom(),
                                                    b.shape.box.x());
  });
  Vector<Bar> bars;
  for (Piece& piece : pieces) {
    const gfx::Rect& box = piece.shape.box;
    const bool same = !bars.empty() && bars.back().room == piece.room &&
                      bars.back().box.y() == box.y() &&
                      bars.back().box.bottom() == box.bottom();
    if (same && bars.back().box.right() < box.x() &&
        box.x() - bars.back().box.right() < box.height()) {
      Piece& before = *(&piece - 1);
      const int from = before.shape.box.right(), to = box.x();
      if (before.next == piece.item && piece.text) {
        piece.shape.box.set_width(box.right() - from);
        piece.shape.box.set_x(from);
      } else if (piece.next == before.item && before.text) {
        before.shape.box.set_width(to - before.shape.box.x());
        bars.back().box.Union(before.shape.box);
      }
    }
    if (!same || bars.back().box.right() < box.x())
      bars.push_back(Bar{piece.room, box, piece.most, true});
    Bar& bar = bars.back();
    bar.box.Union(box);
    bar.most = std::min(bar.most, piece.most);
    bar.whole &= piece.whole;
    piece.bar = bars.size() - 1;
  }

  if (bars.size() < 2000) {
    const Bars near(bars);
    Vector<std::pair<wtf_size_t, int>> cuts;
    for (wtf_size_t n = 0; n < bars.size(); ++n) {
      const gfx::Rect box = bars[n].box;
      near.Near(bars[n], box.bottom() - 1, [&](const Bar& other) {
        const int over = box.bottom() - other.box.y();
        if (other.box.y() > box.y() && other.box.bottom() > box.bottom() &&
            over * 5 < std::min(box.height(), other.box.height()) * 2 &&
            other.box.x() < box.right() && box.x() < other.box.right())
          cuts.push_back(std::pair(n, other.box.y() + over / 2));
      });
    }
    Vector<gfx::Rect> before;
    for (const Bar& bar : bars)
      before.push_back(bar.box);
    for (const auto& [n, y] : cuts) {
      for (wtf_size_t other = 0; other < bars.size(); ++other) {
        if (other == n || bars[other].room != bars[n].room ||
            before[other].y() <= before[n].y() ||
            before[other].y() >= before[n].bottom() ||
            before[other].x() >= before[n].right() ||
            before[n].x() >= before[other].right())
          continue;
        gfx::Rect& low = bars[other].box;
        const int end = low.bottom();
        low.set_y(y);
        low.set_height(end - y);
      }
      bars[n].box.set_height(y - bars[n].box.y());
    }
  }

  const auto even = [&](Bar& bar, int y) {
    if (!bar.whole)
      return;
    const Bars near(bars);
    near.Near(bar, y, [&](const Bar& other) {
      const int step = std::ceil(kStep * bar.most / kMostRound);
      if (other.box.right() > bar.box.right() &&
          other.box.right() - bar.box.right() <= step)
        bar.box.set_width(other.box.right() - bar.box.x());
      if (other.box.x() < bar.box.x() && bar.box.x() - other.box.x() <= step) {
        bar.box.set_width(bar.box.right() - other.box.x());
        bar.box.set_x(other.box.x());
      }
    });
  };
  if (bars.size() < 200) {
    for (wtf_size_t n = 0; n < bars.size(); ++n)
      even(bars[n], bars[n].box.y() - 1);
    for (wtf_size_t n = bars.size(); n-- > 0;)
      even(bars[n], bars[n].box.bottom());
  }

  const Bars near(bars);
  Vector<Shape> shapes(bars.size());
  for (wtf_size_t n = 0; n < bars.size(); ++n) {
    const Bar& bar = bars[n];
    const gfx::Rect& box = bar.box;
    Shape& shape = shapes[n];
    shape.box = box;
    for (int corner = 0; corner < 4; ++corner) {
      const bool right = corner == 1 || corner == 2, low = corner >= 2;
      const int x = right ? box.right() : box.x(),
                y = low ? box.bottom() : box.y();
      const int side = right ? 1 : -1, down = low ? 1 : -1;
      const bool beside = near.Covers(bar, x, y, side, -down),
                 beyond = near.Covers(bar, x, y, -side, down),
                 across = near.Covers(bar, x, y, side, down);
      const float high = std::min(bar.most, box.height() / 2.f);
      if (!beside && !beyond && !across) {
        float room = box.width() / 2.f;
        near.Near(bar, low ? y : y - 1, [&](const Bar& other) {
          const int end = right ? other.box.right() : other.box.x();
          const int gap = right ? x - end : end - x;
          if (gap >= 0)
            room = std::min(room, gap / 2.f);
        });
        shape.out[corner] = std::min(high, room);
      } else if (!beside && beyond && across) {
        float room = bar.most;
        near.Near(bar, low ? y : y - 1, [&](const Bar& other) {
          const int gap = right ? other.box.right() - x : x - other.box.x();
          if (gap > 0)
            room = std::min({room, gap / 2.f, other.most});
        });
        near.Near(bar, low ? y - 1 : y, [&](const Bar& other) {
          const int gap = right ? other.box.x() - x : x - other.box.right();
          if (gap >= 0)
            room = std::min(room, gap / 2.f);
        });
        shape.beside[corner] = std::min(room, high);
      }
      if (shape.out[corner] < 1)
        shape.out[corner] = 0;
      if (shape.beside[corner] < 1)
        shape.beside[corner] = 0;
    }
  }

  for (Piece& piece : pieces) {
    const Shape& line = shapes[piece.bar];
    Shape& own = piece.shape;
    const bool first =
        &piece == &pieces.front() || (&piece - 1)->bar != piece.bar;
    const bool last =
        &piece == &pieces.back() || (&piece + 1)->bar != piece.bar;
    if (first) {
      const int end = own.box.right();
      own.box.set_x(line.box.x());
      own.box.set_width(end - line.box.x());
    }
    if (last)
      own.box.set_width(line.box.right() - own.box.x());
    own.box.set_y(line.box.y());
    own.box.set_height(line.box.height());
    for (int corner = 0; corner < 4; ++corner) {
      const bool right = corner == 1 || corner == 2;
      if (right ? !last : !first)
        continue;
      own.out[corner] = std::min(line.out[corner], own.box.width() / 2.f);
      own.beside[corner] = line.beside[corner];
    }
  }
}

void TurnBack(Piece& piece) {
  Shape& shape = piece.shape;
  shape.was = Turned(shape.was);
  shape.box = Turned(shape.box);
  std::swap(shape.out[1], shape.out[3]);
  std::swap(shape.beside[1], shape.beside[3]);
  shape.beyond = shape.beside;
  shape.beside = {};
}

unsigned SumOf(const Shape& shape, unsigned sum) {
  for (float one : shape.out)
    sum = HashInts(sum, static_cast<unsigned>(one * 64));
  for (float one : shape.beside)
    sum = HashInts(sum, static_cast<unsigned>(one * 64));
  for (float one : shape.beyond)
    sum = HashInts(sum, static_cast<unsigned>(one * 64));
  sum = HashInts(sum, shape.was.x() - shape.box.x());
  return HashInts(sum, shape.box.right() - shape.was.right() +
                           7 * (shape.box.bottom() - shape.was.bottom()) +
                           31 * (shape.box.y() - shape.was.y()));
}

FloatRoundedRect Rounded(const gfx::RectF& box,
                         const std::array<float, 4>& corners) {
  const auto size = [&](int corner) {
    return gfx::SizeF(corners[corner], corners[corner]);
  };
  return FloatRoundedRect(box, size(0), size(1), size(3), size(2));
}

Path PathOf(const Shape& shape) {
  const gfx::RectF box(shape.box);
  PathBuilder path;
  path.AddRoundedRect(Rounded(box, shape.out));
  constexpr float kBend = 0.5522847f;
  for (int corner = 0; corner < 4; ++corner) {
    const bool right = corner == 1 || corner == 2, low = corner >= 2;
    const float x = right ? box.right() : box.x(),
                y = low ? box.bottom() : box.y();

    const auto fill = [&](float dx, float dy) {
      path.MoveTo({x, y});
      path.LineTo({x + dx, y});
      path.CubicTo({x + dx * (1 - kBend), y}, {x, y + dy * (1 - kBend)},
                   {x, y + dy});
      path.Close();
    };
    if (const float size = shape.beside[corner])
      fill(right ? size : -size, low ? -size : size);
    if (const float size = shape.beyond[corner])
      fill(right ? -size : size, low ? size : -size);
  }
  return path.Finalize();
}

void PaintPath(GraphicsContext& context,
               const Path& path,
               const Color& color,
               const AutoDarkMode& dark,
               const std::optional<AffineTransform>& rotation) {
  if (color.IsFullyTransparent())
    return;
  GraphicsContextStateSaver saver(context);
  if (rotation)
    context.ConcatCTM(rotation->Inverse());
  context.SetFillColor(color);
  context.SetShouldAntialias(true);
  context.FillPath(path, dark);
}

const Shape* ShapeFor(const InlineCursor& cursor, const PhysicalRect& rect) {
  if (!RoundsOn())
    return nullptr;
  const LocalFrame* frame = cursor.Current().GetLayoutObject()->GetFrame();
  const auto known = Known().find(frame);
  if (known == Known().end())
    return nullptr;
  const auto found = known->value->all_.find(cursor.Current().Item());
  return found != known->value->all_.end() &&
                 found->value.was == ToPixelSnappedRect(rect)
             ? &found->value
             : nullptr;
}

bool PaintShape(GraphicsContext& context,
                const ComputedStyle& style,
                const Color& color,
                const InlineCursor& cursor,
                const PhysicalRect& rect,
                const std::optional<AffineTransform>& rotation) {
  const Shape* shape = ShapeFor(cursor, rect);
  if (!shape)
    return false;
  PaintPath(context, PathOf(*shape), color,
            AutoDarkMode(PaintAutoDarkMode(
                style, DarkModeFilter::ElementRole::kSelection)),
            rotation);
  return true;
}

bool PaintHit(GraphicsContext& context,
              const ComputedStyle& style,
              const Color& color,
              const PhysicalRect& rect,
              const std::optional<AffineTransform>& rotation,
              TextDirection direction,
              bool begins,
              bool ends) {
  if (!RoundsOn() || (!begins && !ends))
    return false;
  const gfx::RectF box(ToPixelSnappedRect(rect));
  if (box.IsEmpty())
    return false;
  const WritingMode mode = style.GetWritingMode();
  const bool flat = IsHorizontalWritingMode(mode);
  if ((direction == TextDirection::kRtl) != (mode == WritingMode::kSidewaysLr))
    std::swap(begins, ends);
  const float most =
      std::min({kPart * (flat ? box.height() : box.width()),
                4 * style.EffectiveZoom(), box.width() / 2, box.height() / 2});
  const float a = begins ? most : 0, b = ends ? most : 0;
  PathBuilder path;
  path.AddRoundedRect(
      Rounded(box, flat ? std::array{a, b, b, a} : std::array{a, a, b, b}));
  PaintPath(context, path.Finalize(), color,
            AutoDarkMode(PaintAutoDarkMode(
                style, DarkModeFilter::ElementRole::kSelection)),
            rotation);
  return true;
}

}

gfx::Rect RoomOfSelection(const InlineCursor& cursor,
                          const PhysicalRect& rect) {
  const Shape* shape = ShapeFor(cursor, rect);
  return shape ? gfx::ToEnclosingRect(PathOf(*shape).BoundingRect())
               : gfx::Rect();
}

void ShapeSelection(LocalFrameView& view) {
  const LocalFrame& frame = view.GetFrame();
  const LayoutView* root =
      frame.GetDocument() ? frame.GetDocument()->GetLayoutView() : nullptr;
  const auto known = Known().find(&frame);
  if (!root || root->GetSelectionState() == SelectionState::kNone) {
    if (known != Known().end())
      Known().erase(known);
    return;
  }
  Shapes* shapes = known != Known().end() ? known->value.Get() : nullptr;
  if (!shapes) {
    shapes = MakeGarbageCollected<Shapes>();
    Known().insert(&frame, shapes);
  } else if (shapes->many_ &&
             shapes->layouts_ == view.LayoutCountForTesting() &&
             shapes->selections_ == g_selections)
    return;
  shapes->layouts_ = view.LayoutCountForTesting();
  shapes->selections_ = g_selections;
  Vector<Piece> pieces, columns;
  if (!Collect(frame, pieces))
    pieces.clear();
  shapes->many_ = pieces.size() > kFewPieces || pieces.empty();
  for (const Piece& one : pieces)
    if (!one.of->Style().IsHorizontalWritingMode()) {
      columns.push_back(one);
      columns.back().shape.was = columns.back().shape.box =
          Turned(one.shape.box);
    }
  pieces.erase(
      std::remove_if(pieces.begin(), pieces.end(),
                     [](const Piece& one) {
                       return !one.of->Style().IsHorizontalWritingMode();
                     }),
      pieces.end());
  if (!pieces.empty())
    Work(pieces);
  if (!columns.empty())
    Work(columns);
  for (Piece& one : columns) {
    TurnBack(one);
    pieces.push_back(one);
  }
  shapes->all_.clear();
  HeapHashMap<WeakMember<const LayoutObject>, unsigned> sums;
  for (const Piece& one : pieces) {
    if (!one.text)
      continue;
    auto sum = sums.insert(one.of.Get(), 1);
    sum.stored_value->value = SumOf(one.shape, sum.stored_value->value);
    if (!one.shape.Plain())
      shapes->all_.Set(one.item, one.shape);
  }
  const auto again = [](const LayoutObject* one) {
    const DisplayItemClient* client = one->GetSelectionDisplayItemClient();
    if (!client)
      return;
    ObjectPaintInvalidator painter(*one);
    painter.SlowSetPaintingLayerNeedsRepaint();
    painter.InvalidateDisplayItemClient(*client,
                                        PaintInvalidationReason::kSelection);
  };
  for (const auto& [one, sum] : sums) {
    const auto before = shapes->sums_.find(one);
    if (before == shapes->sums_.end() || before->value != sum)
      again(one);
  }
  for (const auto& [one, sum] : shapes->sums_)
    if (const LayoutObject* there = LayoutObject::GetWeak(one);
        there && !sums.Contains(there))
      again(there);
  shapes->sums_ = std::move(sums);
}

}

#endif
