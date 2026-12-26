#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <map>
#include <memory>
#include <tuple>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "cc/layers/deadline_policy.h"
#include "content/public/browser/context_factory.h"
#include "engine/back.h"
#include "engine/floating.h"
#include "engine/front.h"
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
  MacScreen(EngineTab tab, const gfx::Size& size)
      : tab_(tab),
        view_([[EngineScreen alloc]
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
    Screens()[tab_] = this;
  }

  ~MacScreen() override {
    Screens().erase(tab_);
    if (InBack()) {
      TellFloat(0, gfx::Size(), 1);
    }
    view_.owner = nullptr;
    [view_ removeFromSuperview];
    Leave();
    compositor_.widget()->ResetNSView();
    compositor_.compositor()->SetRootLayer(nullptr);
  }

  static std::map<EngineTab, MacScreen*>& Screens() {
    static base::NoDestructor<std::map<EngineTab, MacScreen*>> all;
    return *all;
  }

  void Resize(int width, int height) {
    [view_ setFrameSize:NSMakeSize(width, height)];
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
    if (InBack()) {
      TellFloat(params.ca_context_id, params.pixel_size, params.scale_factor);
    }
    tree_->UpdateCALayerTree(std::move(params));
  }

  void TellFloat(uint32_t id, const gfx::Size& pixels, float scale) {
    const auto now = std::make_tuple(id, pixels.width(), pixels.height());
    if (std::exchange(told_, now) == now) {
      return;
    }
    Words words;
    words.Int(static_cast<int64_t>(tab_));
    words.Int(id);
    words.Int(pixels.width());
    words.Int(pixels.height());
    words.Real(scale);
    Tell(kFloat, std::move(words));
  }

  const EngineTab tab_;
  std::tuple<uint32_t, int, int> told_;
  EngineScreen* __strong view_;
  std::unique_ptr<ui::DisplayCALayerTree> tree_;
  ui::LayerSurface layer_;
  ui::RecyclableCompositorMac compositor_;
  viz::SurfaceId surface_;
};

std::unique_ptr<Screen> MakeScreen(EngineTab tab, const gfx::Size& size) {
  return std::make_unique<MacScreen>(tab, size);
}

void SizeScreen(EngineTab tab, int width, int height) {
  auto it = MacScreen::Screens().find(tab);
  if (it != MacScreen::Screens().end() && width > 0 && height > 0) {
    it->second->Resize(width, height);
  }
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
