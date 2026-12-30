#ifndef ENGINE_PICK_H_
#define ENGINE_PICK_H_

#include <stdint.h>

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "ui/gfx/geometry/rect.h"

namespace blink {
class WebLocalFrame;
}

namespace engine {

enum PickKind : uint32_t { kPickList, kPickColor, kPickDate };

class PickLink {
 public:
  virtual ~PickLink() = default;
  virtual void Change(const gfx::Rect& box, const std::string& detail) = 0;
};

using PickSaid =
    base::RepeatingCallback<void(bool good, bool over, const std::string&)>;
using PickOpen = std::unique_ptr<PickLink> (*)(blink::WebLocalFrame* frame,
                                               PickKind kind,
                                               const gfx::Rect& box,
                                               const std::string& detail,
                                               PickSaid said);

using TipShow = void (*)(blink::WebLocalFrame* frame,
                         const gfx::Rect& box,
                         const std::string& text,
                         bool from_right);

extern PickOpen g_pick;
extern TipShow g_tip;

}

#endif
