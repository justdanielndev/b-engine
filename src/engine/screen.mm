#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <memory>

#include "base/memory/raw_ptr.h"
#include "cc/layers/deadline_policy.h"
#include "content/public/browser/context_factory.h"
#include "engine/floating.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accelerated_widget_mac/accelerated_widget_mac.h"
#include "ui/accelerated_widget_mac/display_ca_layer_tree.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer_surface.h"
#include "ui/compositor/recyclable_compositor_mac.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/ca_layer_params.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size_conversions.h"

namespace engine {
class MacScreen;
}

@interface EngineScreen : NSView
@property(nonatomic) engine::MacScreen* owner;
@end

namespace engine {

class MacScreen : public Screen, public ui::AcceleratedWidgetMacNSView {
 public:
  explicit MacScreen(const gfx::Size& size)
      : view_([[EngineScreen alloc]
            initWithFrame:NSMakeRect(0, 0, size.width(), size.height())]),
        compositor_(content::GetContextFactory()) {
    CALayer* back = [CALayer layer];
    back.backgroundColor = NSColor.blackColor.CGColor;
    tree_ = std::make_unique<ui::DisplayCALayerTree>(back);
    view_.layer = back;
    view_.wantsLayer = YES;
    view_.owner = this;
    layer_.SetFallbackBackgroundColor(SkColors::kBlack);
    Fit();
    compositor_.compositor()->SetRootLayer(&layer_);
    compositor_.compositor()->SetBackgroundColor(SK_ColorBLACK);
    compositor_.widget()->SetNSView(this);
    compositor_.Unsuspend();
  }

  ~MacScreen() override {
    view_.owner = nullptr;
    [view_ removeFromSuperview];
    Leave();
    compositor_.widget()->ResetNSView();
    compositor_.compositor()->SetRootLayer(nullptr);
  }

  void Fit() {
    const gfx::Size size = Size();
    if (size.IsEmpty()) {
      return;
    }
    const display::Display display =
        display::Screen::Get()->GetDisplayNearestView(gfx::NativeView(view_));
    layer_.SetBounds(gfx::Rect(size));
    compositor_.UpdateSurface(
        gfx::ScaleToRoundedSize(size, display.device_scale_factor()),
        display.device_scale_factor(), display.GetColorSpaces(), display.id(),
        display.display_frequency());
    Draw();
  }

 private:
  void* View() override { return (__bridge void*)view_; }

  gfx::Size Size() override {
    return gfx::ToRoundedSize(gfx::SizeF(view_.bounds.size));
  }

  void Show(const viz::SurfaceId& surface) override {
    if (surface_.frame_sink_id() != surface.frame_sink_id()) {
      Leave();
      compositor_.compositor()->AddChildFrameSink(surface.frame_sink_id());
    }
    surface_ = surface;
    Draw();
  }

  void Draw() {
    if (surface_.is_valid()) {
      layer_.SetShowSurface(surface_, Size(),
                            cc::DeadlinePolicy::UseDefaultDeadline(), true);
    }
  }

  void Leave() {
    if (surface_.is_valid()) {
      compositor_.compositor()->RemoveChildFrameSink(surface_.frame_sink_id());
      surface_ = viz::SurfaceId();
    }
  }

  void AcceleratedWidgetCALayerParamsUpdated(
      gfx::CALayerParams params) override {
    tree_->UpdateCALayerTree(std::move(params));
  }

  EngineScreen* __strong view_;
  std::unique_ptr<ui::DisplayCALayerTree> tree_;
  ui::LayerSurface layer_;
  ui::RecyclableCompositorMac compositor_;
  viz::SurfaceId surface_;
};

std::unique_ptr<Screen> MakeScreen(const gfx::Size& size) {
  return std::make_unique<MacScreen>(size);
}

}

@implementation EngineScreen

@synthesize owner = _owner;

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  if (_owner) {
    _owner->Fit();
  }
}

- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  if (_owner) {
    _owner->Fit();
  }
}

@end
