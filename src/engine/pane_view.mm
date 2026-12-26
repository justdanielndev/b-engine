#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "content/public/browser/web_contents.h"
#include "engine/back.h"
#include "engine/front.h"
#include "engine/pane.h"
#include "engine/pane_view.h"
#include "engine/tab.h"
#include "ui/gfx/geometry/rect.h"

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

- (void)didAddSubview:(NSView*)view {
  view.frame = self.bounds;
}

- (void)resizeSubviewsWithOldSize:(NSSize)size {
  for (NSView* view in self.subviews) {
    view.frame = self.bounds;
  }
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

class FarPaneView : public PaneView {
 public:
  FarPaneView(EngineTab tab, content::WebContents* pane)
      : tab_(tab), pane_(pane) {
    All()[tab_] = this;
    Show();
  }

  ~FarPaneView() override {
    All().erase(tab_);
    DetachPane(tab_);
    Words words;
    words.Int(static_cast<int64_t>(tab_));
    words.Int(0);
    Tell(kPane, std::move(words));
  }

  static std::map<EngineTab, FarPaneView*>& All() {
    static base::NoDestructor<std::map<EngineTab, FarPaneView*>> all;
    return *all;
  }

  void Show() {
    Words words;
    words.Int(static_cast<int64_t>(tab_));
    words.Int(1);
    Tell(kPane, std::move(words));
    Open(open_);
  }

  void Open(const std::vector<gfx::Rect>& boxes) override {
    open_ = boxes;
    Words words;
    words.Int(static_cast<int64_t>(tab_));
    words.Int(2);
    words.Int(static_cast<int64_t>(open_.size()));
    for (const gfx::Rect& box : open_) {
      words.Int(box.x());
      words.Int(box.y());
      words.Int(box.width());
      words.Int(box.height());
    }
    Tell(kPane, std::move(words));
  }

  content::WebContents* pane() const { return pane_; }

 private:
  const EngineTab tab_;
  const raw_ptr<content::WebContents> pane_;
  std::vector<gfx::Rect> open_;
};

}

std::unique_ptr<PaneView> PlacePane(content::WebContents* page,
                                    content::WebContents* pane) {
  if (InBack()) {
    return std::make_unique<FarPaneView>(Tab::IdOf(page), pane);
  }
  return std::make_unique<MacPaneView>(
      page->GetNativeView().GetNativeNSView(),
      pane->GetNativeView().GetNativeNSView());
}

content::WebContents* PaneOf(EngineTab tab) {
  auto it = FarPaneView::All().find(tab);
  return it == FarPaneView::All().end() ? nullptr : it->second->pane();
}

void ShowPane(EngineTab tab) {
  auto it = FarPaneView::All().find(tab);
  if (it != FarPaneView::All().end()) {
    it->second->Show();
  }
}

}
