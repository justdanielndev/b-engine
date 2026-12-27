#import <Cocoa/Cocoa.h>

#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include "base/memory/weak_ptr.h"
#include "base/strings/sys_string_conversions.h"
#include "cc/input/overscroll_behavior.h"
#include "content/public/browser/render_widget_host_view_mac_delegate.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_view_delegate.h"
#include "engine/front.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "third_party/blink/public/common/input/web_gesture_event.h"
#include "ui/events/blink/did_overscroll_params.h"

namespace engine {
EngineTab StageAt(NSEvent* event);
EngineTab StageHolding(NSWindow* window);

namespace {

std::string ChordOf(NSEvent* event, NSString* key) {
  std::string chord;
  for (const auto& [flag, name] :
       {std::pair(NSEventModifierFlagControl, "ctrl+"),
        std::pair(NSEventModifierFlagOption, "alt+"),
        std::pair(NSEventModifierFlagShift, "shift+")}) {
    if (event.modifierFlags & flag) {
      chord += name;
    }
  }
  return chord + base::SysNSStringToUTF8(key.lowercaseString);
}

bool TakesFirst(NSEvent* event, EngineTab tab) {
  if (event.type != NSEventTypeKeyDown ||
      !(event.modifierFlags & NSEventModifierFlagCommand)) {
    return false;
  }
  uint32_t state = 0;
  const bool whole = (KnownState(tab, state) ? state : EngineGet(tab)) &
                     EngineIsFullscreen;
  return (Reserved(ChordOf(event, event.charactersIgnoringModifiers), whole) ||
          Reserved(ChordOf(event, [event charactersByApplyingModifiers:
                                             NSEventModifierFlagCommand]),
                   whole)) &&
         [NSApp.mainMenu performKeyEquivalent:event];
}

}
}

@interface EngineSwiper : NSObject <RenderWidgetHostViewMacDelegate>
- (EngineTab)tab;
- (instancetype)initWithContents:(content::WebContents*)contents;
@end

@implementation EngineSwiper {
  base::WeakPtr<content::WebContents> _contents;
  CGFloat _x;
  CGFloat _y;
  BOOL _ignored;
  BOOL _spare;
  BOOL _refused;
  BOOL _tracking;
  BOOL _coasting;
}

- (instancetype)initWithContents:(content::WebContents*)contents {
  if ((self = [super init])) {
    _contents = contents->GetWeakPtr();
  }
  return self;
}

- (EngineTab)tab {
  return engine::Tab::IdOf(_contents.get());
}

- (BOOL)tell:(EngineSwipe)swipe {
  const EngineTab tab = [self tab];
  return tab && engine::Host().swiped(tab, swipe, _x);
}

- (BOOL)handleEvent:(NSEvent*)event {
  if (event.type != NSEventTypeScrollWheel) {
    return engine::TakesFirst(event, [self tab]);
  }
  if (event.phase == NSEventPhaseBegan) {
    if (_tracking) {
      [self tell:EngineSwipeCancel];
    }
    _x = _y = 0;
    _ignored = _spare = _refused = _tracking = _coasting = NO;
    return NO;
  }
  if (_coasting && event.momentumPhase != NSEventPhaseNone) {
    return YES;
  }
  if (_tracking) {
    _x += event.scrollingDeltaX;
    if (event.phase == NSEventPhaseEnded ||
        event.phase == NSEventPhaseCancelled) {
      _tracking = NO;
      _coasting = YES;
      [self tell:event.phase == NSEventPhaseEnded ? EngineSwipeEnd
                                                  : EngineSwipeCancel];
    } else {
      [self tell:EngineSwipeMove];
    }
    return YES;
  }
  if (event.phase != NSEventPhaseChanged || _refused) {
    return NO;
  }
  _x += event.scrollingDeltaX;
  _y += event.scrollingDeltaY;
  if (!_ignored || !_spare || !NSEvent.swipeTrackingFromScrollEventsEnabled ||
      std::abs(_x) < 8 || std::abs(_x) < 2 * std::abs(_y)) {
    return NO;
  }
  _tracking = [self tell:EngineSwipeBegin];
  _refused = !_tracking;
  return _tracking;
}

- (void)rendererHandledGestureScrollEvent:(const blink::WebGestureEvent&)event
                                 consumed:(BOOL)consumed {
  if (event.GetType() != blink::WebInputEvent::Type::kGestureScrollUpdate) {
    return;
  }
  if (consumed) {
    _refused = YES;
  } else {
    _ignored = YES;
  }
}

- (void)rendererHandledOverscrollEvent:(const ui::DidOverscrollParams&)params {
  _spare = params.overscroll_behavior.x == cc::OverscrollBehavior::Type::kAuto;
}

- (void)touchesBeganWithEvent:(NSEvent*)event {
}

- (void)touchesMovedWithEvent:(NSEvent*)event {
}

- (void)touchesCancelledWithEvent:(NSEvent*)event {
}

- (void)touchesEndedWithEvent:(NSEvent*)event {
}

@end

@interface EngineFrontSwiper : EngineSwiper
@end

@implementation EngineFrontSwiper {
  EngineTab _found;
}

- (EngineTab)tab {
  return _found;
}

- (BOOL)handleEvent:(NSEvent*)event {
  if (event.type == NSEventTypeScrollWheel &&
      event.phase == NSEventPhaseBegan) {
    _found = engine::StageAt(event);
  }
  if (event.type == NSEventTypeKeyDown) {
    return engine::TakesFirst(event, engine::StageHolding(event.window));
  }
  return [super handleEvent:event];
}

@end

namespace engine {
namespace {

class ViewDelegate : public content::WebContentsViewDelegate {
 public:
  explicit ViewDelegate(content::WebContents* contents) : contents_(contents) {}

 private:
  NSObject<RenderWidgetHostViewMacDelegate>* GetDelegateForHost(
      content::RenderWidgetHost* host,
      bool is_popup) override {
    return is_popup ? nil
                    : [[EngineSwiper alloc] initWithContents:contents_];
  }

  const raw_ptr<content::WebContents> contents_;
};

}

NSObject<RenderWidgetHostViewMacDelegate>* MakeFrontSwiper() {
  return [[EngineFrontSwiper alloc] init];
}

std::unique_ptr<content::WebContentsViewDelegate> MakeViewDelegate(
    content::WebContents* contents) {
  return std::make_unique<ViewDelegate>(contents);
}

}
