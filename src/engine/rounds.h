#ifndef ENGINE_ROUNDS_H_
#define ENGINE_ROUNDS_H_

#include <stdint.h>

#include "ui/gfx/geometry/rect.h"

namespace blink {

class InlineCursor;
class LocalFrameView;
struct PhysicalRect;

extern uint64_t g_selections;

bool RoundsOn();
void ShapeSelection(LocalFrameView& view);
gfx::Rect RoomOfSelection(const InlineCursor& cursor, const PhysicalRect& rect);

}

#endif
