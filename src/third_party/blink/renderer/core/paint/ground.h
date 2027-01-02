#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_PAINT_GROUND_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_PAINT_GROUND_H_

#include <optional>

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/graphics/color.h"

namespace blink {

class Document;
class LayoutBox;
class LocalFrameView;
class Page;
class DisplayItemClient;
struct PaintInfo;
struct PhysicalRect;

CORE_EXPORT void SetGroundShare(Page& page, int alpha);
void UpdateGround(LocalFrameView& view);
std::optional<Color> GroundOf(const Document& document);
bool IsGround(const LayoutBox& box);
void PaintBar(const PaintInfo& info,
              const LayoutBox& box,
              const PhysicalRect& rect,
              const DisplayItemClient& client);

}

#endif
