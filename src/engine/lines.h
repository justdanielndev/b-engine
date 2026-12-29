#ifndef ENGINE_LINES_H_
#define ENGINE_LINES_H_

#include <algorithm>
#include <cmath>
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
        room(std::clamp(wide * 1.1f, 1.f, 13.f)) {}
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

inline Vector<Stretch> TakenBy(const Font& font,
                               const TextFragmentPaintInfo& info,
                               Font::InkSkipCjkHandling cjk,
                               const cc::PaintFlags& flags,
                               const Pen& pen,
                               float middle,
                               float letters_end) {
  const float reach = pen.wide / 2 + pen.room, half = pen.wide / 2;
  Vector<Font::TextIntercept> through;
  font.GetTextIntercepts(info, cjk, flags,
                         {std::max(middle - half + .5f, letters_end),
                          std::max(middle + half - .5f, letters_end + .1f)},
                         through);
  if (through.empty())
    return {};
  const float top =
                  std::max(middle - reach,
                           std::min(letters_end, middle - pen.wide / 2 + .5f)),
              bottom = middle + reach;
  Vector<Stretch> taken;
  Vector<Font::TextIntercept> ink;
  font.GetTextIntercepts(info, cjk, flags, {top, bottom}, ink);
  if (ink.empty())
    return taken;
  constexpr int kSlices = 4;
  for (int n = 0; n < kSlices; ++n) {
    const float from = std::max(top, middle - reach + 2 * reach * n / kSlices),
                to = middle - reach + 2 * reach * (n + 1) / kSlices;
    if (to - from < .05f)
      continue;
    const float off =
        from <= middle && to >= middle
            ? 0
            : std::min(std::abs(from - middle), std::abs(to - middle));
    const float away = std::sqrt(std::max(0.f, reach * reach - off * off));
    ink.clear();
    font.GetTextIntercepts(info, cjk, flags, {from, to}, ink);
    for (const auto& one : ink)
      if (std::isfinite(one.begin_) && std::isfinite(one.end_))
        taken.push_back(Stretch{one.begin_ - away, one.end_ + away});
  }
  Vector<Stretch> counts;
  for (const Stretch& one : taken)
    if (std::ranges::any_of(through, [&](const auto& its) {
          return its.begin_ <= one.to && its.end_ >= one.from;
        }))
      counts.push_back(one);
  std::ranges::sort(counts, {}, &Stretch::from);
  return counts;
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
  const float first = begins || dots ? half : 0,
              last = length - (ends || dots ? half : 0);
  auto free = [&](const Vector<Stretch>& taken) {
    Vector<Stretch> all;
    float at = first;
    for (const Stretch& one : taken) {
      if (one.from > at)
        all.push_back(Stretch{at, std::min(one.from, last)});
      at = std::max(at, one.to);
      if (at >= last)
        break;
    }
    if (at <= last)
      all.push_back(Stretch{at, last});
    return all;
  };
  Vector<Stretch> taken = TakenBy(font, info, cjk, context.FillFlags(), pen,
                                  middle, feet),
                  left = free(taken);
  const float shortest = pen.wide * 1.2f;
  auto reads = [&](const Stretch& one) {
    return one.to - one.from >= shortest || (!begins && one.from <= first) ||
           (!ends && one.to >= last);
  };
  float drawn = 0;
  for (const Stretch& one : left)
    if (reads(one))
      drawn += one.to - one.from + pen.wide;
  if (begins && ends && !taken.empty() && drawn < length * .3f) {
    const float below = data->GetFontMetrics().FloatDescent() +
                        std::max(1.f, pen.room / 2) + half;
    if (below > middle) {
      const float under = std::ceil(below + baseline - half) + half - baseline;
      Vector<Stretch> still =
          free(TakenBy(font, info, cjk, context.FillFlags(), pen, under, feet));
      float now = 0;
      for (const Stretch& one : still)
        if (reads(one))
          now += one.to - one.from + pen.wide;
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
    const int count = std::max(
        1, static_cast<int>(std::round((last - first) / (pen.wide * 2))));
    const float step = (last - first) / count;
    for (int n = 0; n <= count; ++n) {
      const float at = first + step * n;
      if (std::ranges::none_of(left, [&](const Stretch& one) {
            return at >= one.from - .01f && at <= one.to + .01f;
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
    for (const Stretch& one : left) {
      if (!reads(one))
        continue;
      any = true;
      const bool open_start = !begins && one.from <= first,
                 open_end = !ends && one.to >= last;
      const SkRect box =
          SkRect::MakeLTRB(x + one.from - (open_start ? 0 : half), top,
                           x + one.to + (open_end ? 0 : half), top + pen.wide);
      const SkVector round{half, half}, none{0, 0},
          corners[] = {open_start ? none : round, open_end ? none : round,
                       open_end ? none : round, open_start ? none : round};
      SkRRect shape;
      shape.setRectRadii(box, corners);
      path.addRRect(shape);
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
