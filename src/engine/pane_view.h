#ifndef ENGINE_PANE_VIEW_H_
#define ENGINE_PANE_VIEW_H_

#import <Cocoa/Cocoa.h>

#include <vector>

#include "ui/gfx/geometry/rect.h"

@interface EnginePaneView : NSView {
 @private
  std::vector<gfx::Rect> _open;
}
- (void)open:(const std::vector<gfx::Rect>&)boxes;
@end

#endif
