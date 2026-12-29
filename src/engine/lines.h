#ifndef ENGINE_LINES_H_
#define ENGINE_LINES_H_

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "base/command_line.h"
#include "third_party/blink/renderer/core/paint/decoration_line_painter.h"
#include "third_party/blink/renderer/platform/fonts/font.h"
#include "third_party/blink/renderer/platform/fonts/simple_font_data.h"
#include "third_party/blink/renderer/platform/fonts/text_fragment_paint_info.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRRect.h"

namespace blink {

inline bool RoomyLines() {
  static const bool on =
      !base::CommandLine::ForCurrentProcess()->HasSwitch("plain-lines");
  return on;
}

struct Pen {
  explicit Pen(float thickness)
      : wide(std::max(1.f, std::floor(thickness))),
        room(std::clamp(wide * .7f, 1.f, 10.f)) {}
  float wide;
  float room;
};

inline float RoomBelow(const Font& font, float thickness) {
  const SimpleFontData* data = font.PrimaryFont();
  const Pen pen(thickness);
  return data ? data->GetFontMetrics().FloatDescent() + pen.room + pen.wide : 0;
}

struct Stretch {
  float from, to;
};

struct Gap {
  Vector<float> from, to;
  float first() const { return *std::ranges::min_element(from); }
  float last() const { return *std::ranges::max_element(to); }
};

inline Vector<Gap> GapsOf(const Font& font,
                          const TextFragmentPaintInfo& info,
                          Font::InkSkipCjkHandling cjk,
                          const cc::PaintFlags& flags,
                          const Pen& pen,
                          float middle,
                          float letters_end) {
  const float half = pen.wide / 2, upper = middle - half, lower = middle + half;
  Vector<Font::TextIntercept> ink;
  font.GetTextIntercepts(info, cjk, flags,
                         {std::max(upper + .5f, letters_end),
                          std::max(lower - .5f, letters_end + .1f)},
                         ink);
  Vector<Stretch> through;
  for (const auto& one : ink)
    if (std::isfinite(one.begin_) && std::isfinite(one.end_))
      through.push_back(Stretch{one.begin_, one.end_});
  if (through.empty())
    return {};

  const float top = std::max(upper - pen.room,
                             std::min(letters_end, upper + .5f)),
              bottom = lower + pen.room;
  const int slices = pen.wide < 3
                         ? 4
                         : std::min(14, static_cast<int>(std::ceil(
                                            (bottom - top) /
                                            std::max(1.f, pen.wide / 5)))),
            rows = pen.wide < 3
                       ? 1
                       : std::min(10, static_cast<int>(std::ceil(pen.wide)));
  struct Piece {
    float from, to, top, bottom;
  };
  Vector<Piece> pieces;
  for (int n = 0; n < slices; ++n) {
    const float a = top + (bottom - top) * n / slices,
                b = top + (bottom - top) * (n + 1) / slices;
    ink.clear();
    font.GetTextIntercepts(info, cjk, flags, {a, b}, ink);
    for (const auto& one : ink)
      if (std::isfinite(one.begin_) && std::isfinite(one.end_))
        pieces.push_back(Piece{one.begin_, one.end_, a, b});
  }
  struct Taken {
    float from, to;
    int row;
  };
  Vector<Taken> taken;
  for (int row = 0; row <= rows; ++row) {
    const float y = upper + pen.wide * row / rows;
    for (const Piece& one : pieces) {
      const float off = std::max({0.f, one.top - y, y - one.bottom});
      if (off >= pen.room)
        continue;
      const float away = std::sqrt(pen.room * pen.room - off * off);
      taken.push_back(Taken{one.from - away, one.to + away, row});
    }
  }
  std::ranges::sort(taken, {}, &Taken::from);
  Vector<Gap> gaps;
  for (wtf_size_t n = 0; n < taken.size();) {
    float end = taken[n].to;
    wtf_size_t next = n + 1;
    while (next < taken.size() && taken[next].from <= end)
      end = std::max(end, taken[next++].to);
    if (std::ranges::any_of(through, [&](const Stretch& its) {
          return its.from <= end && its.to >= taken[n].from;
        })) {
      constexpr float kNone = std::numeric_limits<float>::infinity();
      Gap gap;
      gap.from.Fill(kNone, rows + 1);
      gap.to.Fill(-kNone, rows + 1);
      for (wtf_size_t k = n; k < next; ++k) {
        gap.from[taken[k].row] =
            std::min(gap.from[taken[k].row], taken[k].from);
        gap.to[taken[k].row] = std::max(gap.to[taken[k].row], taken[k].to);
      }

      for (int row = 1; row <= rows; ++row)
        if (gap.from[row] == kNone) {
          gap.from[row] = gap.from[row - 1];
          gap.to[row] = gap.to[row - 1];
        }
      for (int row = rows - 1; row >= 0; --row)
        if (gap.from[row] == kNone) {
          gap.from[row] = gap.from[row + 1];
          gap.to[row] = gap.to[row + 1];
        }
      gaps.push_back(std::move(gap));
    }
    n = next;
  }
  return gaps;
}

inline bool DrawRoomyLine(GraphicsContext& context,
                          const Font& font,
                          const TextFragmentPaintInfo& info,
                          const DecorationGeometry& line,
                          gfx::PointF origin,
                          float baseline,
                          Font::InkSkipCjkHandling cjk,
                          bool begins,
                          bool ends,
                          const Color& color,
                          const AutoDarkMode& dark) {
  const bool dots = line.style == kDottedStroke;
  if (!dots && line.style != kSolidStroke)
    return false;
  const float length = line.line.width();
  const SimpleFontData* data = font.PrimaryFont();
  if (!data || !std::isfinite(length) || length <= 0 ||
      info.text_fit_scaling_factor != 1)
    return false;
  const Pen pen(line.Thickness());
  const float half = pen.wide / 2, y = std::floor(line.line.y() + .5f),
              feet = data->GetFontMetrics().FloatAscent() * .06f;
  float middle = y + half - baseline;

  struct Part {
    float from, to;
    const Gap* before;
    const Gap* after;
  };
  auto free = [&](const Vector<Gap>& gaps) {
    Vector<Part> all;
    float at = 0;
    const Gap* before = nullptr;
    for (const Gap& one : gaps) {
      if (one.first() > at)
        all.push_back(Part{at, std::min(one.first(), length), before,
                           one.first() < length ? &one : nullptr});
      at = std::max(at, one.last());
      before = &one;
      if (at >= length)
        break;
    }
    if (at < length)
      all.push_back(Part{at, length, before, nullptr});
    return all;
  };
  Vector<Gap> gaps = GapsOf(font, info, cjk, context.FillFlags(), pen, middle,
                            feet),
              others;
  Vector<Part> left = free(gaps);
  const float shortest = pen.wide * 1.8f;
  auto reads = [&](const Part& one) {
    return one.to - one.from >= shortest || (!begins && !one.before) ||
           (!ends && !one.after);
  };
  float drawn = 0;
  for (const Part& one : left)
    if (reads(one))
      drawn += one.to - one.from;
  if (begins && ends && !gaps.empty() && drawn < length * .3f) {
    const float below = data->GetFontMetrics().FloatDescent() +
                        std::max(1.f, pen.room / 2) + half;
    if (below > middle) {
      const float under = std::ceil(below + baseline - half) + half - baseline;
      others = GapsOf(font, info, cjk, context.FillFlags(), pen, under, feet);
      Vector<Part> still = free(others);
      float now = 0;
      for (const Part& one : still)
        if (reads(one))
          now += one.to - one.from;
      if (now > drawn) {
        middle = under;
        left = std::move(still);
      }
    }
  }
  const float x = origin.x(), top = middle - half + baseline;
  SkPathBuilder path;
  bool any = false;
  if (dots) {
    const float first = half, last = length - half;
    const int count = std::max(
        1, static_cast<int>(std::round((last - first) / (pen.wide * 2))));
    const float step = (last - first) / count;
    for (int n = 0; n <= count; ++n) {
      const float at = first + step * n;
      if (std::ranges::none_of(left, [&](const Part& one) {
            return at - half >= one.from - .01f && at + half <= one.to + .01f;
          }))
        continue;
      any = true;
      const SkRect box =
          SkRect::MakeXYWH(x + at - half, top, pen.wide, pen.wide);
      if (pen.wide < 3)
        path.addRect(
            SkRect::MakeXYWH(std::round(box.x()), box.y(), pen.wide, pen.wide));
      else
        path.addOval(box);
    }
  } else {
    const float low = top + pen.wide;
    for (const Part& one : left) {
      if (!reads(one))
        continue;
      any = true;
      const float a = x + one.from, b = x + one.to;
      if (one.before) {
        const Vector<float>& edge = one.before->to;
        const int rows = static_cast<int>(edge.size()) - 1;
        for (int row = rows; row >= 0; --row) {
          const SkPoint p{x + edge[row], top + pen.wide * row / rows};
          if (row == rows)
            path.moveTo(p);
          else
            path.lineTo(p);
        }
      } else if (begins) {
        path.moveTo(a + half, low);
        path.arcTo(SkRect::MakeXYWH(a, top, pen.wide, pen.wide), 90, 180,
                   false);
      } else {
        path.moveTo(a, low);
        path.lineTo(a, top);
      }
      if (one.after) {
        const Vector<float>& edge = one.after->from;
        const int rows = static_cast<int>(edge.size()) - 1;
        for (int row = 0; row <= rows; ++row)
          path.lineTo(x + edge[row], top + pen.wide * row / rows);
      } else if (ends) {
        path.arcTo(SkRect::MakeXYWH(b - pen.wide, top, pen.wide, pen.wide), 270,
                   180, false);
      } else {
        path.lineTo(b, top);
        path.lineTo(b, low);
      }
      path.close();
    }
  }
  if (!any)
    return true;
  context.SetStrokeColor(color);
  cc::PaintFlags flags = context.FillFlags();
  flags.setColor(context.StrokeFlags().getColor4f());
  flags.setAntiAlias(true);
  context.DrawPath(path.detach(), flags, dark);
  return true;
}

}

#endif
