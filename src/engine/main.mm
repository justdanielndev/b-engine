#import <Cocoa/Cocoa.h>
#import <CoreMedia/CoreMedia.h>
#import <VideoToolbox/VideoToolbox.h>
#include <pthread.h>

#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <variant>

#include "base/apple/bridging.h"
#include "base/apple/bundle_locations.h"
#include "base/apple/foundation_util.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/apple/scoped_mach_port.h"
#include "base/apple/scoped_nsautorelease_pool.h"
#include "base/auto_reset.h"
#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/features.h"
#include "base/mac/scoped_sending_event.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/weak_ptr.h"
#include "base/message_loop/message_pump_apple.h"
#include "base/metrics/record_histogram_checker.h"
#include "base/metrics/statistics_recorder.h"
#include "base/observer_list.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/strings/sys_string_conversions.h"
#include "components/input/native_web_keyboard_event.h"
#include "content/public/app/content_main.h"
#include "content/public/app/content_main_delegate.h"
#include "content/public/browser/browser_accessibility_state.h"
#include "content/public/browser/eye_dropper.h"
#include "content/public/browser/eye_dropper_listener.h"
#include "content/public/browser/native_event_processor_mac.h"
#include "content/public/browser/native_event_processor_observer_mac.h"
#include "content/public/browser/scoped_accessibility_mode.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_client.h"
#include "content/public/common/content_paths.h"
#include "content/public/common/content_switches.h"
#include "content/public/renderer/content_renderer_client.h"
#include "content/public/utility/content_utility_client.h"
#include "engine/addons.h"
#include "engine/back.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/fresh.h"
#include "engine/front.h"
#include "engine/host.h"
#include "engine/sealed.h"
#include "engine/sealed_files.h"
#include "engine/renderer.h"
#include "engine/tab.h"
#include "engine/trust.h"
#include "net/base/network_anonymization_key.h"
#include "net/cert/internal/system_trust_store.h"
#include "net/http/http_cache.h"
#include "net/ssl/client_cert_store_mac.h"
#include "services/device/public/cpp/geolocation/geolocation_system_permission_manager.h"
#include "services/device/public/cpp/geolocation/system_geolocation_source_apple.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColorSpace.h"
#include "third_party/skia/include/utils/mac/SkCGUtils.h"
#include "ui/accessibility/ax_mode.h"
#include "ui/base/cocoa/accessibility_focus_overrider.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/display/screen.h"
#include "ui/events/cocoa/cocoa_event_utils.h"
#include "ui/gfx/image/image.h"

@interface EngineApplication
    : NSApplication <CrAppControlProtocol, NativeEventProcessor>
@end

@implementation EngineApplication {
  base::ObserverList<content::NativeEventProcessorObserver>::Unchecked
      _observers;
  std::unique_ptr<content::ScopedAccessibilityMode> _some;
  std::unique_ptr<content::ScopedAccessibilityMode> _all;
  BOOL _handling;
  BOOL _voice;
  BOOL _wanted;
}

- (BOOL)isHandlingSendEvent {
  return _handling;
}

- (void)setHandlingSendEvent:(BOOL)handling {
  _handling = handling;
}

- (id)accessibilityFocusedUIElement {
  return ui::AccessibilityFocusOverrider::GetFocusedUIElement()
             ?: [super accessibilityFocusedUIElement];
}

- (void)sendEvent:(NSEvent*)event {
  base::AutoReset<BOOL> scope(&_handling, YES);
  content::ScopedNotifyNativeEventProcessorObserver notify(&_observers, event);
  [super sendEvent:event];
}

- (void)terminate:(id)sender {
  engine::QuitLoop();
}

- (void)addNativeEventProcessorObserver:
    (content::NativeEventProcessorObserver*)observer {
  _observers.AddObserver(observer);
}

- (void)removeNativeEventProcessorObserver:
    (content::NativeEventProcessorObserver*)observer {
  _observers.RemoveObserver(observer);
}

- (void)observeValueForKeyPath:(NSString*)path
                      ofObject:(id)object
                        change:(NSDictionary*)change
                       context:(void*)context {
  if ([path isEqualToString:@"voiceOverEnabled"] &&
      context == content::BrowserAccessibilityState::GetInstance()) {
    _voice = base::apple::ObjCCast<NSNumber>(change[NSKeyValueChangeNewKey])
                 .boolValue;
    [self settle];
    return;
  }
  [super observeValueForKeyPath:path
                       ofObject:object
                         change:change
                        context:context];
}

- (void)settle {
  if (!_voice && !_wanted) {
    _all.reset();
  } else if (auto* state = content::BrowserAccessibilityState::GetInstance();
             state && !_all) {
    _all = state->CreateScopedModeForProcess(ui::kAXModeComplete |
                                             ui::AXMode::kFromPlatform |
                                             ui::AXMode::kScreenReader);
  }
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString*)attribute {
  if ([attribute isEqualToString:@"AXEnhancedUserInterface"]) {
    _wanted = [value boolValue];
    [NSObject cancelPreviousPerformRequestsWithTarget:self
                                             selector:@selector(settle)
                                               object:nil];
    [self performSelector:@selector(settle) withObject:nil afterDelay:2];
  }
  [super accessibilitySetValue:value forAttribute:attribute];
}

- (NSAccessibilityRole)accessibilityRole {
  if (auto* state = content::BrowserAccessibilityState::GetInstance();
      state && !_some && !_all) {
    _some = state->CreateScopedModeForProcess(ui::kAXModeBasic |
                                              ui::AXMode::kFromPlatform);
  }
  return [super accessibilityRole];
}

@end

namespace engine {
namespace {

constexpr char kOff[] =
    "V8Flag_shortcut_strings_with_stack,"
    "AttributionReporting,FencedFrames,PrivacySandboxAdsAPIsOverride,"
    "TopicsAPI,PrivateStateTokens,AIWriterAPI,AIRewriterAPI,"
    "AIProofreadingAPI,WebOTP,WebPayments,HardwareMediaKeyHandling";

constexpr char kOn[] =
    "WebContentsDiscard,HideDelegatedFrameHostMac,AdjustGpuProcessPriority,"
    "KeepHostResolverJobAliveForCache,DnsTaskAllowPartialAddressResults,"
    "EarlyCookieLoadOnPreconnect,PrioritizeMainFrameNavigationNetworkResponse,"
    "BatterySaverModeAlignWakeUps";

constexpr char kWeb[] = "WebShare";

class Resources : public content::ContentClient {
 public:
  void AddAdditionalSchemes(Schemes* schemes) override { AddSchemes(schemes); }

  std::u16string GetLocalizedString(int id) override {
    return l10n_util::GetStringUTF16(id);
  }

  std::string_view GetDataResource(int id,
                                   ui::ResourceScaleFactor scale) override {
    return ui::ResourceBundle::GetSharedInstance().GetRawDataResourceForScale(
        id, scale);
  }

  scoped_refptr<base::RefCountedMemory> GetDataResourceBytes(int id) override {
    return ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(id);
  }

  std::string GetDataResourceString(int id) override {
    return ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(id);
  }

  gfx::Image& GetNativeImageNamed(int id) override {
    return ui::ResourceBundle::GetSharedInstance().GetNativeImageNamed(id);
  }
};

class NoStats : public base::RecordHistogramChecker {
 public:
  bool ShouldRecord(uint32_t hash) const override { return false; }
};

class Main : public content::ContentMainDelegate {
 public:
  std::optional<int> BasicStartupComplete() override {
    base::StatisticsRecorder::SetRecordChecker(std::make_unique<NoStats>());
    OfferSeal();
    base::CommandLine* line = base::CommandLine::ForCurrentProcess();
    const bool child = line->HasSwitch(switches::kProcessType);
    if (!child) {
      line->AppendSwitchASCII(switches::kDisableFeatures, kOff);
      line->AppendSwitchASCII(switches::kEnableFeatures, kOn);
      line->AppendSwitchASCII(switches::kEnableBlinkFeatures, kWeb);
    }
    if (!FindBundles(child || InBack() ? 9 : 2)) {
      return 1;
    }
    base::PathService::OverrideAndCreateIfNeeded(
        content::CHILD_PROCESS_EXE,
        base::apple::FrameworkBundlePath()
            .Append("Helpers")
            .Append("Engine Helper.app")
            .Append("Contents")
            .Append("MacOS")
            .Append("Engine Helper"),
        true, false);
    return std::nullopt;
  }

  void PreSandboxStartup() override {
    ui::ResourceBundle::InitSharedInstanceWithPakPath(
        base::apple::PathForFrameworkBundleResource("engine.pak"));
  }

  std::optional<int> PostEarlyInitialization(InvokedIn invoked_in) override {
    net::HttpCache::SplitCacheFeatureEnableByDefault();
    net::NetworkAnonymizationKey::PartitionByDefault();
    base::features::Init();
    if (std::holds_alternative<InvokedInBrowserProcess>(invoked_in)) {
      screen_ = std::make_unique<display::ScopedNativeScreen>();
      net::InitializeTrustStoreMacCache();
    }
    return std::nullopt;
  }

 protected:
  std::optional<int> PreBrowserMain() override {
    if (InBack()) {
      [EngineApplication sharedApplication];
      [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    }
    return content::ContentMainDelegate::PreBrowserMain();
  }

  content::ContentClient* CreateContentClient() override {
    return &resources_;
  }

  content::ContentRendererClient* CreateContentRendererClient() override {
    renderer_ = MakeRenderer();
    return renderer_.get();
  }

  content::ContentUtilityClient* CreateContentUtilityClient() override {
    utility_ = MakeUtility();
    return utility_.get();
  }

  content::ContentBrowserClient* CreateContentBrowserClient() override {
    client_ = std::make_unique<Client>();
    return client_.get();
  }

 private:
  Resources resources_;
  std::unique_ptr<display::ScopedNativeScreen> screen_;
  std::unique_ptr<Client> client_;
  std::unique_ptr<content::ContentRendererClient> renderer_;
  std::unique_ptr<content::ContentUtilityClient> utility_;
};

int Run(int argc, const char** argv) {
  base::apple::ScopedNSAutoreleasePool pool;
  Main main;
  content::ContentMainParams params(&main);
  params.argc = argc;
  params.argv = argv;
  params.autorelease_pool = &pool;
  return content::ContentMain(std::move(params));
}

}

std::unique_ptr<device::GeolocationSystemPermissionManager> MakeLocation() {
  return device::SystemGeolocationSourceApple::
      CreateGeolocationSystemPermissionManager();
}

std::unique_ptr<net::ClientCertStore> MakeIdentities() {
  return std::make_unique<net::ClientCertStoreMac>();
}

namespace {

class Dropper : public content::EyeDropper {
 public:
  explicit Dropper(content::EyeDropperListener* listener)
      : listener_(listener) {
    base::WeakPtr<Dropper> self = weak_.GetWeakPtr();
    [sampler_ showSamplerWithSelectionHandler:^(NSColor* color) {
      if (self) {
        self->Picked(color);
      }
    }];
  }

 private:
  void Picked(NSColor* color) {
    NSColor* plain =
        [color colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    if (!plain) {
      listener_->ColorSelectionCanceled();
      return;
    }
    auto part = [](CGFloat value) {
      return static_cast<int>(std::lround(value * 255));
    };
    listener_->ColorSelected(SkColorSetRGB(part(plain.redComponent),
                                           part(plain.greenComponent),
                                           part(plain.blueComponent)));
  }

  const raw_ptr<content::EyeDropperListener> listener_;
  NSColorSampler* __strong sampler_ = [[NSColorSampler alloc] init];
  base::WeakPtrFactory<Dropper> weak_{this};
};

}

bool ChipPlaysAv1() {
  static const bool plays =
      VTIsHardwareDecodeSupported(kCMVideoCodecType_AV1);
  return plays;
}

base::apple::ScopedCFTypeRef<IOSurfaceRef> SurfaceOf(const SkBitmap& bitmap) {
  if (bitmap.drawsNothing()) {
    return base::apple::ScopedCFTypeRef<IOSurfaceRef>();
  }
  const size_t row = IOSurfaceAlignProperty(
      kIOSurfaceBytesPerRow, static_cast<size_t>(bitmap.width()) * 4);
  NSDictionary* how = @{
    base::apple::CFToNSPtrCast(kIOSurfaceWidth) : @(bitmap.width()),
    base::apple::CFToNSPtrCast(kIOSurfaceHeight) : @(bitmap.height()),
    base::apple::CFToNSPtrCast(kIOSurfaceBytesPerElement) : @4,
    base::apple::CFToNSPtrCast(kIOSurfaceBytesPerRow) : @(row),
    base::apple::CFToNSPtrCast(kIOSurfacePixelFormat) :
        @(uint32_t{kCVPixelFormatType_32BGRA}),
  };
  base::apple::ScopedCFTypeRef<IOSurfaceRef> surface(
      IOSurfaceCreate((__bridge CFDictionaryRef)how));
  if (!surface ||
      IOSurfaceLock(surface.get(), 0, nullptr) != kIOReturnSuccess) {
    return base::apple::ScopedCFTypeRef<IOSurfaceRef>();
  }
  const SkImageInfo info =
      SkImageInfo::Make(bitmap.dimensions(), kBGRA_8888_SkColorType,
                        kPremul_SkAlphaType, SkColorSpace::MakeSRGB());
  const bool read = bitmap.readPixels(
      info, IOSurfaceGetBaseAddress(surface.get()),
      IOSurfaceGetBytesPerRow(surface.get()), 0, 0);
  IOSurfaceUnlock(surface.get(), 0, nullptr);
  if (!read) {
    return base::apple::ScopedCFTypeRef<IOSurfaceRef>();
  }
  IOSurfaceSetValue(surface.get(), kIOSurfaceColorSpace, kCGColorSpaceSRGB);
  return surface;
}

mojo::PlatformHandle SurfacePort(const SkBitmap& bitmap) {
  const auto surface = SurfaceOf(bitmap);
  return surface ? mojo::PlatformHandle(base::apple::ScopedMachSendRight(
                       IOSurfaceCreateMachPort(surface.get())))
                 : mojo::PlatformHandle();
}

base::apple::ScopedCFTypeRef<IOSurfaceRef> SurfaceFrom(
    mojo::PlatformHandle handle) {
  return base::apple::ScopedCFTypeRef<IOSurfaceRef>(
      IOSurfaceLookupFromMachPort(handle.GetMachSendRight().get()));
}

void GiveShot(void* context, EngineShotDone done, const SkBitmap& bitmap) {
  const auto surface = SurfaceOf(bitmap);
  done(context, surface.get());
}

void GiveSnap(void* context,
              EngineSnapDone done,
              const SkBitmap& bitmap,
              const std::string& about) {
  base::apple::ScopedCFTypeRef<CGImageRef> image(SkCreateCGImageRef(bitmap));
  done(context, image.get(), Text(about));
}

std::unique_ptr<content::EyeDropper> MakeDropper(
    content::EyeDropperListener* listener) {
  return std::make_unique<Dropper>(listener);
}

Paper GetPaper() {
  NSPrintInfo* info = NSPrintInfo.sharedPrintInfo;
  return {info.paperSize.width, info.paperSize.height, info.topMargin,
          info.bottomMargin,    info.leftMargin,       info.rightMargin};
}

bool HoldsKeys(void* view) {
  NSView* mine = (__bridge NSView*)view;
  NSResponder* now = mine.window.firstResponder;
  return (!NSApp.keyWindow || NSApp.keyWindow == mine.window) &&
         [now isKindOfClass:NSView.class] &&
         [static_cast<NSView*>(now) isDescendantOf:mine];
}

bool PassKey(EngineTab tab,
             content::WebContents* contents,
             const input::NativeWebKeyboardEvent& event) {
  NSEvent* key = event.os_event.Get();
  if (event.skip_if_unhandled || key.type != NSEventTypeKeyDown) {
    return false;
  }
  if (InBack()) {
    const std::vector<uint8_t> raw = ui::EventToData(key);
    Words words;
    words.Int(static_cast<int64_t>(tab));
    words.Text(base::as_string_view(base::span<const uint8_t>(raw)));
    Tell(kKey, std::move(words));
    return (key.modifierFlags & NSEventModifierFlagCommand) != 0;
  }
  return HoldsKeys((__bridge void*)contents->GetNativeView().GetNativeNSView()) &&
         [NSApp.mainMenu performKeyEquivalent:key];
}

void ShowView(content::WebContents* contents) {
  contents->GetNativeView().GetNativeNSView().hidden = NO;
}

void DropView(content::WebContents* contents) {
  [contents->GetNativeView().GetNativeNSView() removeFromSuperview];
}

void* NativeView(EngineTab tab) {
  Tab* found = Tab::Find(tab);
  return found ? (__bridge void*)found->web_contents()
                     ->GetNativeView()
                     .GetNativeNSView()
               : nullptr;
}

}

bool engine::FindBundles(int up) {
  base::FilePath contents;
  base::PathService::Get(base::FILE_EXE, &contents);
  for (int i = 0; i < up; ++i) {
    contents = contents.DirName();
  }
  if (contents.BaseName().value() != "Contents") {
    return false;
  }
  base::apple::SetOverrideOuterBundlePath(contents.DirName());
  if (InBack()) {
    base::apple::SetOverrideMainBundlePath(contents.DirName());
  }
  base::apple::SetOverrideFrameworkBundlePath(
      contents.Append("Frameworks").Append("Engine.framework"));
  base::apple::SetBaseBundleIDOverride(
      base::SysNSStringToUTF8(base::apple::OuterBundle().bundleIdentifier));
  return true;
}

namespace {

void SignInAhead() {
  static bool begun = false;
  if (std::exchange(begun, true)) {
    return;
  }
  pthread_attr_t kind;
  pthread_attr_init(&kind);
  pthread_attr_setdetachstate(&kind, PTHREAD_CREATE_DETACHED);
  pthread_attr_set_qos_class_np(&kind, QOS_CLASS_USER_INTERACTIVE, 0);
  pthread_t thread;
  pthread_create(
      &thread, &kind,
      [](void*) -> void* {
        CGMainDisplayID();
        return nullptr;
      },
      nullptr);
  pthread_attr_destroy(&kind);
}

}

void EngineWarm(void) {
  SignInAhead();
  if (engine::FindBundles(2)) {
    engine::Warm();
  }
}

int EngineRun(const EngineHost* host) {
  static bool used = false;
  if (used || !NSThread.isMainThread || !engine::SetHost(host)) {
    return 1;
  }
  SignInAhead();
  if (!engine::KeyFits()) {
    return 2;
  }
  used = true;
  if (host->apart) {
    engine::FindBundles(2);
    engine::StartEarly();
    if (!engine::MakeFrontApplication()) {
      return 1;
    }
    std::string own = NSProcessInfo.processInfo.arguments[0].UTF8String;
    std::array<const char*, 2> args = {own.c_str(), nullptr};
    return engine::RunFront(1, args.data());
  }
  engine::Cool();
  [EngineApplication sharedApplication];
  if (![NSApp isKindOfClass:EngineApplication.class]) {
    return 1;
  }
  std::string name = NSProcessInfo.processInfo.arguments[0].UTF8String;
  std::array<const char*, 2> argv = {name.c_str(), nullptr};
  return engine::Run(1, argv.data());
}

extern "C" ENGINE_EXPORT int EngineChild(int argc, const char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--link") {
      printf("%u\n", engine::LinkVersion());
      return 0;
    }
    if (std::string_view(argv[i]) == "--near") {
      printf("%u\n", engine::NearVersion());
      return 0;
    }
    if (std::string_view(argv[i]) == "--back") {
      SignInAhead();
      if (!engine::Told(60)) {
        [EngineApplication sharedApplication];
      }
      EngineHost host = {};
      if (!engine::ReadStart(host) || !engine::SetHost(&host) ||
          !engine::KeyFits()) {
        return 1;
      }
      return engine::Run(1, argv);
    }
    if (base::StartsWith(argv[i], "--type=")) {
      return engine::Run(argc, argv);
    }
  }
  return 1;
}
