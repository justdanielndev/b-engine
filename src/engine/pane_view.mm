#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <memory>
#include <vector>

#include "content/public/browser/web_contents.h"
#include "engine/pane.h"
#include "ui/gfx/geometry/rect.h"

@interface EnginePaneView : NSView {
 @private
  std::vector<gfx::Rect> _open;
}
- (void)open:(const std::vector<gfx::Rect>&)boxes;
@end

@implementation EnginePaneView

- (instancetype)initWithFrame:(NSRect)frame {
  if ((self = [super initWithFrame:frame])) {
    self.wantsLayer = YES;
    self.layer.mask = [CAShapeLayer layer];
    self.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  }
  return self;
}

- (BOOL)isFlipped {
  return YES;
}

- (BOOL)isOpaque {
  return NO;
}

- (void)open:(const std::vector<gfx::Rect>&)boxes {
  _open = boxes;
  CGMutablePathRef path = CGPathCreateMutable();
  for (const gfx::Rect& box : _open) {
    NSRect one = NSInsetRect(box.ToCGRect(), -24, -24);
    if (!self.layer.contentsAreFlipped) {
      one.origin.y = NSHeight(self.bounds) - NSMaxY(one);
    }
    CGPathAddRect(path, nullptr, one);
  }
  [CATransaction begin];
  CATransaction.disableActions = YES;
  static_cast<CAShapeLayer*>(self.layer.mask).path = path;
  [CATransaction commit];
  CGPathRelease(path);
}

- (NSView*)hitTest:(NSPoint)point {
  const NSPoint at = [self convertPoint:point fromView:self.superview];
  for (const gfx::Rect& box : _open) {
    if (NSPointInRect(at, box.ToCGRect())) {
      return [super hitTest:point];
    }
  }
  return nil;
}

@end

namespace engine {
namespace {

class MacPaneView : public PaneView {
 public:
  MacPaneView(NSView* page, NSView* pane)
      : view_([[EnginePaneView alloc] initWithFrame:page.bounds]) {
    pane.frame = view_.bounds;
    pane.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [pane unregisterDraggedTypes];
    [view_ addSubview:pane];
    [page addSubview:view_ positioned:NSWindowAbove relativeTo:nil];
  }

  ~MacPaneView() override { [view_ removeFromSuperview]; }

  void Open(const std::vector<gfx::Rect>& boxes) override {
    [view_ open:boxes];
  }

 private:
  EnginePaneView* const view_;
};

}

std::unique_ptr<PaneView> PlacePane(content::WebContents* page,
                                    content::WebContents* pane) {
  return std::make_unique<MacPaneView>(
      page->GetNativeView().GetNativeNSView(),
      pane->GetNativeView().GetNativeNSView());
}

}
