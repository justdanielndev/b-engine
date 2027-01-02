#ifndef ENGINE_LINES_H_
#define ENGINE_LINES_H_

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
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

inline float RowAt(int row, int rows, float wide) {
  return wide / 2 * (1 - std::cos(std::numbers::pi_v<float> * row / rows));
}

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
                          std::max(lower + pen.room * .6f, letters_end + .1f)},
                         ink);
  Vector<Stretch> through;
  for (const auto& one : ink)
    if (std::isfinite(one.begin_) && std::isfinite(one.end_))
      through.push_back(Stretch{one.begin_, one.end_});
  if (through.empty())
    return {};

  const float top = upper - pen.room, bottom = lower + pen.room;
  const int slices =
                pen.wide < 3
                    ? 4
                    : std::clamp(static_cast<int>(std::ceil((bottom - top) /
                                                            (pen.wide / 8))),
                                 8, 24),
            rows = pen.wide < 3 ? 4 : 16;
  struct Piece {
    float from, to, top, bottom;
  };
  Vector<Piece> pieces;
  struct Stem {
    float from, to, left, right;
  };
  Vector<Stem> below;
  for (int n = slices - 1; n >= 0; --n) {
    const float a = top + (bottom - top) * n / slices,
                b = top + (bottom - top) * (n + 1) / slices;
    ink.clear();
    font.GetTextIntercepts(info, cjk, flags, {a, b}, ink);
    Vector<Stem> here;
    for (const auto& one : ink) {
      if (!std::isfinite(one.begin_) || !std::isfinite(one.end_))
        continue;
      const Stem* its = nullptr;
      for (const Stem& under : below)
        if (under.from <= one.end_ && under.to >= one.begin_ &&
            (!its || under.to - under.from > its->to - its->from))
          its = &under;
      Stem stem{one.begin_, one.end_, 0, 0};
      if (its && a < letters_end) {
        const float more = (b - a) * .1f;
        stem.from = std::max(stem.from, its->from - its->left - more);
        stem.to = std::min(stem.to, its->to + its->right + more);
      } else if (a < letters_end) {
        continue;
      }
      if (its) {
        stem.left = std::clamp(its->from - stem.from, 0.f, (b - a) * 2);
        stem.right = std::clamp(stem.to - its->to, 0.f, (b - a) * 2);
      }
      if (stem.from <= stem.to)
        here.push_back(stem);
    }
    for (const Stem& one : here)
      pieces.push_back(Piece{one.from, one.to, a, b});
    below = std::move(here);
  }
  struct Taken {
    float from, to;
    int row;
  };
  Vector<Taken> taken;
  for (int row = 0; row <= rows; ++row) {
    const float y = upper + RowAt(row, rows, pen.wide);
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

struct Shape {
  Vector<float> from, to;
};

inline Shape Smooth(const Vector<float>& from,
                    const Vector<float>& to,
                    float wide,
                    float round) {
  constexpr int kMost = 12;
  const int rows = static_cast<int>(from.size()) - 1,
            centres = rows < 16 ? 4 : kMost;
  float lo[kMost + 1], hi[kMost + 1], at[kMost + 1];
  int first = 0, last = -1;
  float best = -1;
  for (int n = 0, start = 0; n <= centres; ++n) {
    at[n] = round + (wide - 2 * round) * n / centres;
    lo[n] = -std::numeric_limits<float>::infinity();
    hi[n] = std::numeric_limits<float>::infinity();
    for (int row = 0; row <= rows; ++row) {
      const float off = RowAt(row, rows, wide) - at[n];
      if (std::abs(off) > round)
        continue;
      const float reach = std::sqrt(round * round - off * off);
      lo[n] = std::max(lo[n], from[row] + reach);
      hi[n] = std::min(hi[n], to[row] - reach);
    }
    if (lo[n] > hi[n]) {
      start = n + 1;
      continue;
    }
    float length = 0;
    for (int k = start; k <= n; ++k)
      length += hi[k] - lo[k] + round;
    if (length > best) {
      best = length;
      first = start;
      last = n;
    }
  }
  Shape shape;
  if (last < first)
    return shape;
  for (int row = 0; row <= rows; ++row) {
    const float y = RowAt(row, rows, wide);
    float a = std::numeric_limits<float>::infinity(), b = -a;
    for (int n = first; n <= last; ++n) {
      const float off = y - at[n];
      if (std::abs(off) > round * 1.001f)
        continue;
      const float reach = std::sqrt(std::max(0.f, round * round - off * off));
      a = std::min(a, lo[n] - reach);
      b = std::max(b, hi[n] + reach);
    }
    shape.from.push_back(a);
    shape.to.push_back(b);
  }
  return shape;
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
              feet = data->GetFontMetrics().FloatAscent() * .03f;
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
    const bool goes_on = (!begins && !one.before) || (!ends && !one.after);
    return one.to - one.from >= (goes_on ? pen.wide * .8f : shortest);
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
    const int rows = pen.wide < 3 ? 4 : 16;
    const float round = pen.wide * .36f, past = pen.wide * 2,
                start = begins ? x : std::round(x),
                stop = std::max(
                    start, ends ? x + length : std::round(x + length));
    for (const Part& one : left) {
      if (!reads(one))
        continue;
      Vector<float> from, to;
      for (int row = 0; row <= rows; ++row) {
        const float off = RowAt(row, rows, pen.wide) - half,
                    end = half -
                          std::sqrt(std::max(0.f, half * half - off * off));
        from.push_back(one.before ? one.before->to[row]
                       : begins   ? one.from + end
                                  : one.from - past);
        to.push_back(one.after ? one.after->from[row]
                     : ends    ? one.to - end
                               : one.to + past);
      }
      const Shape shape = Smooth(from, to, pen.wide, round);
      bool open = false;
      auto point = [&](float across, int row) {
        const SkPoint p{std::clamp(x + across, start, stop),
                        top + RowAt(row, rows, pen.wide)};
        open ? path.lineTo(p) : path.moveTo(p);
        open = true;
      };
      const int count = static_cast<int>(shape.from.size());
      for (int row = 0; row < count; ++row)
        if (shape.from[row] <= shape.to[row])
          point(shape.to[row], row);
      for (int row = count - 1; row >= 0; --row)
        if (shape.from[row] <= shape.to[row])
          point(shape.from[row], row);
      if (!open)
        continue;
      any = true;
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
