#import <Security/Security.h>
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <crt_externs.h>
#include <signal.h>
#include <spawn.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/apple/bridging.h"
#include "base/apple/bundle_locations.h"
#include "base/apple/foundation_util.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_view_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "components/remote_cocoa/app_shim/application_bridge.h"
#import "components/remote_cocoa/app_shim/cr_application.h"
#include "components/remote_cocoa/app_shim/ns_view_ids.h"
#import "content/app_shim_remote_cocoa/web_contents_view_cocoa.h"
#include "content/public/browser/remote_cocoa.h"
#include "content/public/browser/render_widget_host_view.h"
#import "content/public/browser/render_widget_host_view_mac_delegate.h"
#include "content/public/browser/web_contents.h"
#include "engine/back.h"
#include "engine/floating.h"
#include "engine/front.h"
#include "engine/host.h"
#include "engine/link.mojom.h"
#include "engine/pane.h"
#import "engine/pane_view.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "ui/accelerated_widget_mac/display_ca_layer_tree.h"
#include "ui/accelerated_widget_mac/window_resize_helper_mac.h"
#import "ui/base/cocoa/remote_accessibility_api.h"
#include "ui/base/cocoa/views_hostable.h"
#include "ui/base/resource/resource_bundle.h"
#import "ui/gfx/mac/coordinate_conversion.h"
#include "ui/display/screen.h"
#include "ui/events/cocoa/cocoa_event_utils.h"
#include "ui/gfx/ca_layer_params.h"

namespace engine {
namespace {

struct Listening {
  bool asked = false;
  bool wide = false;
};

Listening& Ears() {
  static Listening ears;
  return ears;
}

void SayEar(int what) {
  Words words;
  words.Int(what);
  Send(kVoice, std::move(words));
}

}

void SayEars() {
  if (Ears().asked) {
    SayEar(2);
  }
  if (Ears().wide) {
    SayEar(1);
  }
}

}

@interface EngineFrontApplication : CrApplication
@end

@implementation EngineFrontApplication

- (void)terminate:(id)sender {
  engine::QuitFront();
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString*)attribute {
  if ([attribute isEqualToString:@"AXEnhancedUserInterface"]) {
    engine::Ears().wide = [value boolValue];
    engine::SayEar([value boolValue] ? 1 : 0);
  }
  [super accessibilitySetValue:value forAttribute:attribute];
}

- (NSAccessibilityRole)accessibilityRole {
  if (!std::exchange(engine::Ears().asked, true)) {
    engine::SayEar(2);
  }
  return [super accessibilityRole];
}

@end

@interface EngineStage : NSView
@property(nonatomic) EngineTab tab;
@property(nonatomic, strong) id far;
@end

@implementation EngineStage

- (void)setFrameSize:(NSSize)size {
  if (self.tab && !NSEqualSizes(size, self.frame.size)) {
    engine::Words words;
    words.Int(static_cast<int64_t>(self.tab));
    words.Int(static_cast<int64_t>(size.width));
    words.Int(static_cast<int64_t>(size.height));
    engine::Send(engine::kPlace, std::move(words));
  }
  [super setFrameSize:size];
}

- (void)viewDidMoveToWindow {
  [super viewDidMoveToWindow];
  if (self.tab && self.window) {
    const std::vector<uint8_t> me =
        ui::RemoteAccessibility::GetTokenForLocalElement(self);
    const std::vector<uint8_t> window =
        ui::RemoteAccessibility::GetTokenForLocalElement(self.window);
    engine::Words words;
    words.Int(static_cast<int64_t>(self.tab));
    words.Text(base::as_string_view(base::span<const uint8_t>(me)));
    words.Text(base::as_string_view(base::span<const uint8_t>(window)));
    engine::Send(engine::kEars, std::move(words));
  }
}

- (BOOL)isAccessibilityElement {
  return self.far != nil;
}

- (NSAccessibilityRole)accessibilityRole {
  return NSAccessibilityGroupRole;
}

- (NSArray*)accessibilityChildren {
  return self.far ? @[ self.far ] : [super accessibilityChildren];
}

- (id)accessibilityHitTest:(NSPoint)point {
  return self.far ?: [super accessibilityHitTest:point];
}

- (id)accessibilityFocusedUIElement {
  return self.far ?: [super accessibilityFocusedUIElement];
}

- (void)resizeSubviewsWithOldSize:(NSSize)size {
  for (NSView* view in self.subviews) {
    view.frame = self.bounds;
  }
}

- (void)didAddSubview:(NSView*)view {
  view.frame = self.bounds;
  if ([view isKindOfClass:EnginePaneView.class]) {
    return;
  }
  for (NSView* one in [self.subviews copy]) {
    if ([one isKindOfClass:EnginePaneView.class] &&
        one != self.subviews.lastObject) {
      [self addSubview:one positioned:NSWindowAbove relativeTo:nil];
    }
  }
}

@end

@interface EngineFloatView : NSView
@property(nonatomic) EngineTab tab;
@end

@implementation EngineFloatView

- (void)setFrameSize:(NSSize)size {
  if (self.tab && !NSEqualSizes(size, self.frame.size)) {
    engine::Words words;
    words.Int(static_cast<int64_t>(self.tab));
    words.Int(static_cast<int64_t>(size.width));
    words.Int(static_cast<int64_t>(size.height));
    engine::Send(engine::kFloatSize, std::move(words));
  }
  [super setFrameSize:size];
}

@end

namespace engine {
EngineStage* StageUnder(NSPoint point);
}

@implementation EngineFrontApplication (Focus)

- (id)accessibilityFocusedUIElement {
  NSView* view =
      base::apple::ObjCCast<NSView>(self.keyWindow.firstResponder);
  for (; view; view = view.superview) {
    if ([view isKindOfClass:EngineStage.class]) {
      return [view accessibilityFocusedUIElement];
    }
  }
  return [super accessibilityFocusedUIElement];
}

- (id)accessibilityHitTest:(NSPoint)point {
  id found = [super accessibilityHitTest:point];
  EngineStage* stage = nil;
  for (NSView* view = base::apple::ObjCCast<NSView>(found); view && !stage;
       view = view.superview) {
    stage = base::apple::ObjCCast<EngineStage>(view);
  }
  if (!stage && [found isKindOfClass:NSAccessibilityRemoteUIElement.class]) {
    stage = engine::StageUnder(point);
  }
  return stage.far ?: found;
}

@end

@interface NSView (EngineAbove)
- (void)setAccessibilityParentElement:(id)element;
@end

@interface EngineEars : NSAccessibilityElement
@property(nonatomic) EngineTab tab;
@property(nonatomic, strong) id above;
@property(nonatomic, strong) id around;
@end

@implementation EngineEars

- (std::vector<content::RenderWidgetHostView*>)pages {
  std::vector<content::RenderWidgetHostView*> pages;
  if (engine::Tab* tab = engine::Tab::Find(self.tab)) {
    for (content::WebContents* one :
         {engine::PaneOf(self.tab), tab->web_contents()}) {
      if (content::RenderWidgetHostView* page =
              one ? one->GetRenderWidgetHostView() : nullptr) {
        pages.push_back(page);
      }
    }
  }
  return pages;
}

- (NSView<NSAccessibility>*)viewOf:(content::RenderWidgetHostView*)page {
  NSView* view = page->GetNativeView().GetNativeNSView();
  if ([view respondsToSelector:@selector(setAccessibilityParentElement:)]) {
    [view setAccessibilityParentElement:self];
  }
  return static_cast<NSView<NSAccessibility>*>(view);
}

- (BOOL)isAccessibilityElement {
  return YES;
}

- (NSAccessibilityRole)accessibilityRole {
  return NSAccessibilityGroupRole;
}

- (id)accessibilityParent {
  return self.above;
}

- (id)accessibilityWindow {
  return self.around;
}

- (id)accessibilityTopLevelUIElement {
  return self.around;
}

- (NSRect)accessibilityFrame {
  const auto pages = [self pages];
  return pages.empty() ? NSZeroRect
                       : gfx::ScreenRectToNSRect(pages.back()->GetViewBounds());
}

- (NSArray*)accessibilityChildren {
  NSMutableArray* all = [NSMutableArray array];
  for (content::RenderWidgetHostView* page : [self pages]) {
    [all addObjectsFromArray:[self viewOf:page].accessibilityChildren ?: @[]];
  }
  return all;
}

- (id)accessibilityHitTest:(NSPoint)point {
  const gfx::Point at = gfx::ScreenPointFromNSPoint(point);
  for (content::RenderWidgetHostView* page : [self pages]) {
    const gfx::Rect box = page->GetViewBounds();
    id root = [self viewOf:page].accessibilityChildren.firstObject;
    if (root && box.Contains(at)) {
      const gfx::Point inside = at - box.OffsetFromOrigin();
      return [root
          accessibilityHitTest:NSMakePoint(inside.x(), inside.y())];
    }
  }
  return self;
}

- (id)accessibilityFocusedUIElement {
  const auto pages = [self pages];
  auto page = std::ranges::find_if(
      pages, [](auto* one) { return one->HasFocus(); });
  if (pages.empty()) {
    return self;
  }
  NSView<NSAccessibility>* view =
      [self viewOf:page == pages.end() ? pages.back() : *page];
  return view.accessibilityFocusedUIElement ?: self;
}

@end

namespace engine {

NSObject<RenderWidgetHostViewMacDelegate>* MakeFrontSwiper();
EngineTab StageAt(NSEvent* event);

namespace {

struct Float {
  EngineFloatView* __strong view;
  std::unique_ptr<ui::DisplayCALayerTree> tree;
};

std::map<EngineTab, Float>& Floats() {
  static base::NoDestructor<std::map<EngineTab, Float>> all;
  return *all;
}

constexpr uint64_t kPlaces = uint64_t{1} << 62;
constexpr uint64_t kPanes = uint64_t{1} << 61;

struct Pane {
  EnginePaneView* __strong view;
  std::unique_ptr<remote_cocoa::ScopedNSViewIdMapping> id;
};

std::map<EngineTab, Pane>& Panes() {
  static base::NoDestructor<std::map<EngineTab, Pane>> all;
  return *all;
}

struct Place {
  EngineStage* __strong view;
  std::unique_ptr<remote_cocoa::ScopedNSViewIdMapping> id;
};

std::map<EngineTab, Place>& Places() {
  static base::NoDestructor<std::map<EngineTab, Place>> all;
  return *all;
}

NSView* TypingIn(NSView* view) {
  for (NSView* one in view.subviews) {
    if (one.acceptsFirstResponder &&
        [one conformsToProtocol:@protocol(NSTextInputClient)]) {
      return one;
    }
    if (NSView* found = TypingIn(one)) {
      return found;
    }
  }
  return nil;
}

void DropPaneView(EngineTab tab) {
  auto node = Panes().extract(tab);
  if (node.empty()) {
    return;
  }
  NSView* pane = node.mapped().view;
  NSView* typing =
      base::apple::ObjCCast<NSView>(pane.window.firstResponder);
  if (typing && [typing isDescendantOf:pane]) {
    auto place = Places().find(tab);
    [pane.window makeFirstResponder:place == Places().end()
                                        ? nil
                                        : TypingIn(place->second.view)];
  }
  [pane removeFromSuperview];
}

mojo::AssociatedRemote<remote_cocoa::mojom::Application>& Cocoa() {
  static base::NoDestructor<
      mojo::AssociatedRemote<remote_cocoa::mojom::Application>>
      remote;
  return *remote;
}

class Hosted : public ui::ViewsHostableView::Host {
 public:
  Hosted(uint64_t place,
         NSView* view,
         ui::ViewsHostableView* page)
      : place_(place), view_(view), page_(page) {}

  void Fit(int width, int height) {
    view_.frame = NSMakeRect(0, 0, width, height);
  }

  ui::ViewsHostableView* page() const { return page_; }

  ui::Layer* GetUiLayer() const override { return nullptr; }

  remote_cocoa::mojom::Application* GetRemoteCocoaApplication()
      const override {
    return Cocoa().get();
  }

  uint64_t GetNSViewId() const override { return place_; }

  void OnHostableViewDestroying() override;

  base::ScopedClosureRunner CreateVideoCaptureLock() override {
    return base::ScopedClosureRunner();
  }

 private:
  const uint64_t place_;
  NSView* __weak view_;
  const raw_ptr<ui::ViewsHostableView> page_;
};

std::map<uint64_t, std::unique_ptr<Hosted>>& HostedPages() {
  static base::NoDestructor<std::map<uint64_t, std::unique_ptr<Hosted>>> all;
  return *all;
}

void Hosted::OnHostableViewDestroying() {
  page_->ViewsHostableDetach();
  HostedPages().erase(place_);
}

void MakeWidget(uint64_t id,
                mojo::ScopedInterfaceEndpointHandle host,
                mojo::ScopedInterfaceEndpointHandle view) {
  remote_cocoa::CreateRenderWidgetHostNSView(
      id, std::move(host), std::move(view),
      base::BindOnce(&MakeFrontSwiper));
}

}

namespace {

void HostView(content::WebContents* contents,
              uint64_t place,
              int width,
              int height) {
  if (!Cocoa() || !contents || HostedPages().contains(place)) {
    return;
  }
  NSView* view = contents->GetNativeView().GetNativeNSView();
  if (![view conformsToProtocol:@protocol(ViewsHostable)]) {
    return;
  }
  ui::ViewsHostableView* page =
      [static_cast<NSView<ViewsHostable>*>(view) viewsHostableView];
  if (!page) {
    return;
  }
  auto hosted = std::make_unique<Hosted>(place, view, page);
  Hosted* host = hosted.get();
  HostedPages()[place] = std::move(hosted);
  host->Fit(width, height);
  page->ViewsHostableAttach(host);
  page->ViewsHostableSetVisible(true);
}

}

void AttachView(EngineTab tab, uint64_t place, int width, int height) {
  Tab* found = Tab::Find(tab);
  if (found && place == kPlaces + tab) {
    HostView(found->web_contents(), place, width, height);
    ShowPane(tab);
  }
}

void DetachPane(EngineTab tab) {
  auto hosted = HostedPages().extract(kPanes + tab);
  if (!hosted.empty()) {
    hosted.mapped()->page()->ViewsHostableDetach();
  }
}

void PlaceView(EngineTab tab, int width, int height) {
  for (const uint64_t place : {kPlaces + tab, kPanes + tab}) {
    auto it = HostedPages().find(place);
    if (it != HostedPages().end()) {
      it->second->Fit(width, height);
    }
  }
}

void DetachViews() {
  auto all = std::exchange(HostedPages(), {});
  for (auto& [tab, hosted] : all) {
    hosted->page()->ViewsHostableDetach();
  }
  Cocoa().reset();
}

void TakeCocoa(
    mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application> remote) {
  Cocoa().reset();
  Cocoa().Bind(std::move(remote),
               ui::WindowResizeHelperMac::Get()->task_runner());
}

mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application> GiveCocoa() {
  mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application> remote;
  remote_cocoa::ApplicationBridge* bridge =
      remote_cocoa::ApplicationBridge::Get();
  bridge->BindReceiver(remote.InitWithNewEndpointAndPassReceiver());
  bridge->SetContentNSViewCreateCallbacks(
      base::BindRepeating(&MakeWidget),
      base::BindRepeating(&remote_cocoa::CreateWebContentsNSView));
  return remote;
}

void* FrontView(EngineTab tab) {
  Place& place = Places()[tab];
  if (!place.view) {
    const uint64_t id = kPlaces + tab;
    place.view = [[EngineStage alloc] initWithFrame:NSMakeRect(0, 0, 800, 600)];
    place.view.autoresizesSubviews = YES;
    place.id = std::make_unique<remote_cocoa::ScopedNSViewIdMapping>(
        id, place.view);
    Words words;
    words.Int(static_cast<int64_t>(tab));
    words.Int(static_cast<int64_t>(id));
    words.Int(800);
    words.Int(600);
    Send(kAttach, std::move(words));
    place.view.tab = tab;
  }
  return (__bridge void*)place.view;
}

void DropPlace(EngineTab tab) {
  DropPaneView(tab);
  if (auto node = Places().extract(tab); !node.empty()) {
    [node.mapped().view removeFromSuperview];
  }
  if (auto node = Floats().extract(tab); !node.empty()) {
    [node.mapped().view removeFromSuperview];
  }
}

std::vector<EngineTab> DropPlaces() {
  std::vector<EngineTab> floated;
  auto floats = std::exchange(Floats(), {});
  for (auto& [tab, made] : floats) {
    floated.push_back(tab);
    [made.view removeFromSuperview];
  }
  auto panes = std::exchange(Panes(), {});
  for (auto& [tab, pane] : panes) {
    [pane.view removeFromSuperview];
  }
  auto places = std::exchange(Places(), {});
  for (auto& [tab, place] : places) {
    [place.view removeFromSuperview];
  }
  return floated;
}

void* Floating(EngineTab tab) {
  Float& made = Floats()[tab];
  if (!made.view) {
    made.view = [[EngineFloatView alloc] initWithFrame:NSMakeRect(0, 0, 480, 270)];
    CALayer* back = [CALayer layer];
    back.backgroundColor = NSColor.blackColor.CGColor;
    made.tree = std::make_unique<ui::DisplayCALayerTree>(back);
    made.view.layer = back;
    made.view.wantsLayer = YES;
    made.view.tab = tab;
  }
  return (__bridge void*)made.view;
}

EngineTab StageAt(NSEvent* event) {
  NSView* all = event.window.contentView;
  const NSPoint at = [all.superview convertPoint:event.locationInWindow
                                        fromView:nil];
  for (NSView* view = [all hitTest:at]; view; view = view.superview) {
    if ([view isKindOfClass:EngineStage.class]) {
      return static_cast<EngineStage*>(view).tab;
    }
  }
  return 0;
}

EngineStage* StageUnder(NSPoint point) {
  EngineStage* best = nil;
  for (auto& [tab, place] : Places()) {
    EngineStage* one = place.view;
    NSWindow* window = one.window;
    if (!one.far || !window.visible || one.hiddenOrHasHiddenAncestor ||
        !NSPointInRect(point, [window convertRectToScreen:
                                          [one convertRect:one.bounds
                                                    toView:nil]])) {
      continue;
    }
    NSView* all = window.contentView;
    NSView* hit =
        [all hitTest:[all.superview
                         convertPoint:[window convertPointFromScreen:point]
                             fromView:nil]];
    if (![hit isDescendantOf:one]) {
      continue;
    }
    if (!best || window.orderedIndex < best.window.orderedIndex) {
      best = one;
    }
  }
  return best;
}

void HoldFocus(EngineTab tab) {
  if (Tab* found = Tab::Find(tab)) {
    NSView* place = found->web_contents()->GetNativeView().GetNativeNSView();
    [place.window makeFirstResponder:place];
  }
}

bool FocusHere(EngineTab tab) {
  const auto it = Places().find(tab);
  NSView* stage = it == Places().end() ? nil : it->second.view;
  if (!stage.window) {
    return false;
  }
  NSView* page = nil;
  for (NSView* place in stage.subviews) {
    if (![place isKindOfClass:WebContentsViewCocoa.class]) {
      continue;
    }
    for (NSView* one in place.subviews) {
      if (!one.hidden && one.acceptsFirstResponder) {
        page = one;
      }
    }
  }
  [stage.window makeFirstResponder:page ?: stage];
  return true;
}

EngineTab StageHolding(NSWindow* window) {
  for (NSView* view = base::apple::ObjCCast<NSView>(window.firstResponder);
       view; view = view.superview) {
    if ([view isKindOfClass:EngineStage.class]) {
      return static_cast<EngineStage*>(view).tab;
    }
  }
  return 0;
}

void TakeNative(uint32_t what, Reader& in) {
  if (what == kKey) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const std::string raw = in.Text();
    NSEvent* key =
        in.good() ? ui::EventFromData(base::as_byte_span(raw)) : nil;
    if (key.type == NSEventTypeKeyDown) {
      dispatch_async(dispatch_get_main_queue(), ^{
        const auto it = Places().find(tab);
        if (it != Places().end() &&
            HoldsKeys((__bridge void*)it->second.view)) {
          [NSApp.mainMenu performKeyEquivalent:key];
        }
      });
    }
    return;
  }
  if (what == kFloat) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    gfx::CALayerParams params;
    params.ca_context_id = static_cast<uint32_t>(in.Int());
    const int width = static_cast<int>(in.Int());
    const int height = static_cast<int>(in.Int());
    params.pixel_size = gfx::Size(width, height);
    params.scale_factor = static_cast<float>(in.Real());
    if (!in.good()) {
      return;
    }
    if (!params.ca_context_id) {
      auto it = Floats().find(tab);
      if (it != Floats().end()) {
        [it->second.view removeFromSuperview];
        Floats().erase(it);
      }
      return;
    }
    Floating(tab);
    Floats()[tab].tree->UpdateCALayerTree(std::move(params));
    return;
  }
  if (what == kPane) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const int64_t kind = in.Int();
    if (!in.good() || kind == 0 || WasClosed(tab)) {
      DropPaneView(tab);
      return;
    }
    if (kind == 1) {
      DropPaneView(tab);
      NSView* stage = (__bridge NSView*)FrontView(tab);
      Pane& pane = Panes()[tab];
      pane.view = [[EnginePaneView alloc] initWithFrame:stage.bounds];
      pane.id = std::make_unique<remote_cocoa::ScopedNSViewIdMapping>(
          kPanes + tab, pane.view);
      [stage addSubview:pane.view positioned:NSWindowAbove relativeTo:nil];
      Words words;
      words.Int(static_cast<int64_t>(tab));
      words.Int(static_cast<int64_t>(NSWidth(stage.bounds)));
      words.Int(static_cast<int64_t>(NSHeight(stage.bounds)));
      Send(kPaneHere, std::move(words));
      return;
    }
    std::vector<gfx::Rect> boxes;
    for (int64_t left = std::min<int64_t>(in.Int(), 64); left > 0; --left) {
      const int x = static_cast<int>(in.Int());
      const int y = static_cast<int>(in.Int());
      const int width = static_cast<int>(in.Int());
      const int height = static_cast<int>(in.Int());
      boxes.emplace_back(x, y, width, height);
    }
    auto it = Panes().find(tab);
    if (in.good() && it != Panes().end()) {
      [it->second.view open:boxes];
    }
    return;
  }
  if (what == kEars) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const std::string stage = in.Text();
    const std::string window = in.Text();
    Tab* found = in.good() ? Tab::Find(tab) : nullptr;
    if (!found) {
      return;
    }
    [NSAccessibilityRemoteUIElement setRemoteUIApp:YES];
    NSAccessibilityRemoteUIElement* above =
        ui::RemoteAccessibility::GetRemoteElementFromToken(
            base::ToVector(base::as_byte_span(stage)));
    NSAccessibilityRemoteUIElement* around =
        ui::RemoteAccessibility::GetRemoteElementFromToken(
            base::ToVector(base::as_byte_span(window)));
    above.windowUIElement = around;
    above.topLevelUIElement = around;
    EngineEars* ears = [EngineEars accessibilityElementWithRole:NSAccessibilityGroupRole
                                                          frame:NSZeroRect
                                                          label:nil
                                                         parent:above];
    ears.tab = tab;
    ears.above = above;
    ears.around = around;
    for (const uint64_t place : {kPlaces + tab, kPanes + tab}) {
      auto hosted = HostedPages().find(place);
      if (hosted != HostedPages().end()) {
        hosted->second->page()->ViewsHostableSetParentAccessible(
            gfx::NativeViewAccessible(ears));
      }
    }
    static char kKey;
    objc_setAssociatedObject(
        found->web_contents()->GetNativeView().GetNativeNSView(), &kKey, ears,
        OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    const std::vector<uint8_t> token =
        ui::RemoteAccessibility::GetTokenForLocalElement(ears);
    Words words;
    words.Int(static_cast<int64_t>(tab));
    words.Int(getpid());
    words.Text(base::as_string_view(base::span<const uint8_t>(token)));
    Tell(kEarsHere, std::move(words));
    return;
  }
  if (what == kEarsHere) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const int pid = static_cast<int>(in.Int());
    const std::string token = in.Text();
    auto it = Places().find(tab);
    if (in.good() && it != Places().end()) {
      [NSAccessibilityRemoteUIElement registerRemoteUIProcessIdentifier:pid];
      it->second.view.far = ui::RemoteAccessibility::GetRemoteElementFromToken(
          base::ToVector(base::as_byte_span(token)));
    }
    return;
  }
  if (what == kPaneHere) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const int width = static_cast<int>(in.Int());
    const int height = static_cast<int>(in.Int());
    if (in.good()) {
      HostView(PaneOf(tab), kPanes + tab, width, height);
    }
    return;
  }
  if (what == kFloatSize) {
    const EngineTab tab = static_cast<EngineTab>(in.Int());
    const int width = static_cast<int>(in.Int());
    const int height = static_cast<int>(in.Int());
    if (in.good()) {
      SizeScreen(tab, width, height);
    }
    return;
  }
  if (what == kVoice) {
    const int64_t wanted = in.Int();
    if (wanted == 2) {
      std::ignore = [NSApp accessibilityRole];
    } else {
      [NSApp accessibilitySetValue:@(wanted == 1)
                      forAttribute:@"AXEnhancedUserInterface"];
    }
  }
}

void DeliverRaw(const std::string& text) {}

void RunRaw(const std::string& text) {}

namespace {

base::FilePath HelperIn(const base::FilePath& framework) {
  return framework.Append("Helpers")
      .Append("Engine Helper.app")
      .Append("Contents")
      .Append("MacOS")
      .Append("Engine Helper");
}

}

base::FilePath BackProgram() {
  return HelperIn(base::apple::FrameworkBundlePath());
}

base::FilePath ProgramIn(const base::FilePath& folder) {
  return HelperIn(folder.Append("Engine.framework"));
}

namespace {

std::optional<base::apple::ScopedCFTypeRef<SecRequirementRef>> OwnRule() {
  base::apple::ScopedCFTypeRef<SecCodeRef> me;
  base::apple::ScopedCFTypeRef<SecRequirementRef> apple;
  if (SecCodeCopySelf(kSecCSDefaultFlags, me.InitializeInto()) !=
          errSecSuccess ||
      SecRequirementCreateWithString(CFSTR("anchor apple generic"),
                                     kSecCSDefaultFlags,
                                     apple.InitializeInto()) != errSecSuccess) {
    return std::nullopt;
  }
  if (SecCodeCheckValidity(me.get(), kSecCSDefaultFlags, apple.get()) !=
      errSecSuccess) {
    return base::apple::ScopedCFTypeRef<SecRequirementRef>();
  }
  base::apple::ScopedCFTypeRef<SecStaticCodeRef> mine;
  base::apple::ScopedCFTypeRef<CFDictionaryRef> about;
  if (SecCodeCopyStaticCode(me.get(), kSecCSDefaultFlags,
                            mine.InitializeInto()) != errSecSuccess ||
      SecCodeCopySigningInformation(mine.get(), kSecCSSigningInformation,
                                    about.InitializeInto()) != errSecSuccess) {
    return std::nullopt;
  }
  NSString* team = base::apple::ObjCCast<NSString>(
      base::apple::CFToNSPtrCast(about.get())[base::apple::CFToNSPtrCast(
          kSecCodeInfoTeamIdentifier)]);
  if (!team.length) {
    return std::nullopt;
  }
  NSString* words = [NSString
      stringWithFormat:@"anchor apple generic and "
                       @"certificate leaf[subject.OU] = \"%@\"",
                       team];
  base::apple::ScopedCFTypeRef<SecRequirementRef> rule;
  if (SecRequirementCreateWithString(base::apple::NSToCFPtrCast(words),
                                     kSecCSDefaultFlags,
                                     rule.InitializeInto()) != errSecSuccess) {
    return std::nullopt;
  }
  return rule;
}

}

bool Trusted(int pid) {
  const auto rule = OwnRule();
  if (!rule || !*rule) {
    return rule.has_value();
  }
  base::apple::ScopedCFTypeRef<SecCodeRef> guest;
  NSDictionary* who =
      @{base::apple::CFToNSPtrCast(kSecGuestAttributePid) : @(pid)};
  return SecCodeCopyGuestWithAttributes(
             nullptr, base::apple::NSToCFPtrCast(who), kSecCSDefaultFlags,
             guest.InitializeInto()) == errSecSuccess &&
         SecCodeCheckValidity(guest.get(), kSecCSDefaultFlags, rule->get()) ==
             errSecSuccess;
}

base::Process SpawnHalted(const base::CommandLine& line, int in) {
  posix_spawnattr_t how;
  posix_spawn_file_actions_t files;
  if (posix_spawnattr_init(&how) != 0) {
    return base::Process();
  }
  if (posix_spawn_file_actions_init(&files) != 0) {
    posix_spawnattr_destroy(&how);
    return base::Process();
  }
  std::vector<char*> words;
  for (const std::string& one : line.argv()) {
    words.push_back(const_cast<char*>(one.c_str()));
  }
  words.push_back(nullptr);
  pid_t pid = 0;
  const bool good =
      posix_spawnattr_setflags(&how, POSIX_SPAWN_CLOEXEC_DEFAULT |
                                         POSIX_SPAWN_START_SUSPENDED) == 0 &&
      posix_spawn_file_actions_adddup2(&files, in, STDIN_FILENO) == 0 &&
      posix_spawn_file_actions_addinherit_np(&files, STDOUT_FILENO) == 0 &&
      posix_spawn_file_actions_addinherit_np(&files, STDERR_FILENO) == 0 &&
      posix_spawn(&pid, words[0], &files, &how, words.data(),
                  *_NSGetEnviron()) == 0;
  posix_spawn_file_actions_destroy(&files);
  posix_spawnattr_destroy(&how);
  return good ? base::Process(pid) : base::Process();
}

bool LetGo(int pid) {
  return kill(pid, SIGCONT) == 0;
}

bool TrustedAt(const base::FilePath& program) {
  const auto rule = OwnRule();
  if (!rule || !*rule) {
    return rule.has_value();
  }
  const base::FilePath framework =
      program.DirName().DirName().DirName().DirName().DirName();
  base::apple::ScopedCFTypeRef<SecStaticCodeRef> code;
  return SecStaticCodeCreateWithPath(
             base::apple::FilePathToCFURL(framework).get(), kSecCSDefaultFlags,
             code.InitializeInto()) == errSecSuccess &&
         SecStaticCodeCheckValidity(
             code.get(), kSecCSCheckNestedCode | kSecCSStrictValidate,
             rule->get()) == errSecSuccess;
}

void PrepareFront() {
  FindBundles(2);
  remote_cocoa::ApplicationBridge::SetIsOutOfProcessAppShim();
}

void BeginFront() {
  ui::ResourceBundle::InitSharedInstanceWithPakPath(
      base::apple::PathForFrameworkBundleResource("engine.pak"));
  ui::WindowResizeHelperMac::Get()->Init(
      base::SingleThreadTaskRunner::GetCurrentDefault());
  static base::NoDestructor<display::ScopedNativeScreen> screen;
}

bool MakeFrontApplication() {
  [EngineFrontApplication sharedApplication];
  return [NSApp isKindOfClass:EngineFrontApplication.class];
}

std::string PackImage(void* image) {
  CGImageRef from = static_cast<CGImageRef>(image);
  if (!from) {
    return std::string();
  }
  const size_t width = CGImageGetWidth(from);
  const size_t height = CGImageGetHeight(from);
  Words words;
  words.Int(static_cast<int64_t>(width));
  words.Int(static_cast<int64_t>(height));
  std::string pixels(width * height * 4, 0);
  base::apple::ScopedCFTypeRef<CGColorSpaceRef> space(
      CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
  base::apple::ScopedCFTypeRef<CGContextRef> context(CGBitmapContextCreate(
      pixels.data(), width, height, 8, width * 4, space.get(),
      kCGImageAlphaPremultipliedLast));
  if (!context) {
    return std::string();
  }
  CGContextDrawImage(context.get(), CGRectMake(0, 0, width, height), from);
  words.Text(pixels);
  const mojo_base::BigBuffer raw = words.Take();
  return std::string(base::as_string_view(base::span<const uint8_t>(raw)));
}

void* UnpackImage(const std::string& packed) {
  Reader read(base::as_byte_span(packed));
  const size_t width = static_cast<size_t>(read.Int());
  const size_t height = static_cast<size_t>(read.Int());
  const std::string pixels = read.Text();
  if (!read.good() || !width || !height ||
      pixels.size() != width * height * 4) {
    return nullptr;
  }
  base::apple::ScopedCFTypeRef<CFDataRef> data(
      CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(pixels.data()),
                   static_cast<CFIndex>(pixels.size())));
  base::apple::ScopedCFTypeRef<CGDataProviderRef> provider(
      CGDataProviderCreateWithCFData(data.get()));
  base::apple::ScopedCFTypeRef<CGColorSpaceRef> space(
      CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
  return CGImageCreate(width, height, 8, 32, width * 4, space.get(),
                       kCGImageAlphaPremultipliedLast, provider.get(), nullptr,
                       false, kCGRenderingIntentDefault);
}

void* ImageFrom(int width, int height, base::span<const uint8_t> pixels) {
  base::apple::ScopedCFTypeRef<CFDataRef> data(
      CFDataCreate(nullptr, pixels.data(),
                   static_cast<CFIndex>(pixels.size())));
  base::apple::ScopedCFTypeRef<CGDataProviderRef> provider(
      CGDataProviderCreateWithCFData(data.get()));
  base::apple::ScopedCFTypeRef<CGColorSpaceRef> space(
      CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
  return CGImageCreate(
      static_cast<size_t>(width), static_cast<size_t>(height), 8, 32,
      static_cast<size_t>(width) * 4, space.get(),
      static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst) |
          kCGBitmapByteOrder32Little,
      provider.get(), nullptr, false, kCGRenderingIntentDefault);
}

void DropImage(void* image) {
  CGImageRelease(static_cast<CGImageRef>(image));
}

}
