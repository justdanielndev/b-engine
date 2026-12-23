#ifndef ENGINE_FLOATING_H_
#define ENGINE_FLOATING_H_

#include <memory>

#include "components/viz/common/surfaces/surface_id.h"
#include "ui/gfx/geometry/size.h"

namespace content {
class VideoOverlayWindow;
class VideoPictureInPictureWindowController;
}

namespace engine {

class Screen {
 public:
  virtual ~Screen() = default;
  virtual void* View() = 0;
  virtual gfx::Size Size() = 0;
  virtual void Show(const viz::SurfaceId& surface) = 0;
};

std::unique_ptr<Screen> MakeScreen(const gfx::Size& size);
std::unique_ptr<content::VideoOverlayWindow> MakeFloating(
    content::VideoPictureInPictureWindowController* controller);

}

#endif
