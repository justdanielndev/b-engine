#include <jni.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/android/apk_assets.h"
#include "base/android/jni_android.h"
#include "base/android/jni_array.h"
#include "base/android/jni_string.h"
#include "base/android/library_loader/library_loader_hooks.h"
#include "base/android/scoped_java_ref.h"
#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/features.h"
#include "base/files/file.h"
#include "base/files/memory_mapped_file.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/ref_counted_memory.h"
#include "base/metrics/record_histogram_checker.h"
#include "base/metrics/statistics_recorder.h"
#include "base/no_destructor.h"
#include "base/posix/global_descriptors.h"
#include "base/process/current_process.h"
#include "cc/input/browser_controls_state.h"
#include "cc/input/browser_controls_offset_tag_modifications.h"
#include "cc/slim/layer.h"
#include "cc/slim/solid_color_layer.h"
#include "cc/slim/surface_layer.h"
#include "components/android_autofill/browser/android_autofill_client.h"
#include "components/android_autofill/browser/autofill_provider.h"
#include "components/cdm/common/android_cdm_registration.h"
#include "components/cdm/common/widevine_drm_delegate_android.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/webauthn/android/webauthn_client_android.h"
#include "device/fido/discoverable_credential_metadata.h"
#include "content/public/app/content_jni_onload.h"
#include "content/public/app/content_main.h"
#include "content/public/app/content_main_delegate.h"
#include "content/public/browser/android/compositor.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_main_runner.h"
#include "content/public/browser/eye_dropper.h"
#include "content/public/browser/eye_dropper_listener.h"
#include "content/public/browser/posix_file_descriptor_info.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_view_delegate.h"
#include "content/public/common/cdm_info.h"
#include "content/public/common/content_client.h"
#include "content/public/common/content_descriptors.h"
#include "content/public/common/content_switches.h"
#include "content/public/renderer/content_renderer_client.h"
#include "content/public/utility/content_utility_client.h"
#include "engine/back.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/floating.h"
#include "engine/front.h"
#include "engine/host.h"
#include "engine/pane.h"
#include "engine/renderer.h"
#include "engine/sealed.h"
#include "engine/sealed_files.h"
#include "engine/speller.h"
#include "engine/tab.h"
#include "engine/trust.h"
#include "media/base/android/media_drm_bridge_client.h"
#include "net/android/network_change_notifier_factory_android.h"
#include "net/base/network_change_notifier.h"
#include "net/base/network_anonymization_key.h"
#include "net/http/http_cache.h"
#include "net/ssl/client_cert_store.h"
#include "services/device/public/cpp/geolocation/geolocation_system_permission_manager.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/android/view_android.h"
#include "ui/android/window_android.h"
#include "ui/android/window_android_compositor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/image/image.h"

#include "engine/curves.h"
#include "engine/droid_jni/Curves_jni.h"
#include "engine/droid_jni/Engine_jni.h"

namespace engine {
namespace {

using base::android::AttachCurrentThread;
using base::android::ConvertJavaStringToUTF8;
using base::android::ConvertUTF8ToJavaString;
using base::android::JavaRef;
using base::android::ScopedJavaLocalRef;

constexpr int kPak = kContentIPCDescriptorMax + 1;

constexpr char kOff[] =
#include "engine/droid_off.inc"
    ;
constexpr char kOn[] =
    "WebContentsDiscard,KeepHostResolverJobAliveForCache,"
    "DnsTaskAllowPartialAddressResults,EarlyCookieLoadOnPreconnect,"
    "PrioritizeMainFrameNavigationNetworkResponse";

class Drm : public media::MediaDrmBridgeClient {
 public:
  media::MediaDrmBridgeDelegate* GetMediaDrmBridgeDelegate(
      const std::vector<uint8_t>& system) override {
    return system == widevine_.GetUUID() ? &widevine_ : nullptr;
  }

 private:
  cdm::WidevineDrmDelegateAndroid widevine_;
};

class Passes : public webauthn::WebAuthnClientAndroid {
 public:
  void OnWebAuthnRequestPending(
      content::RenderFrameHost*,
      std::vector<device::DiscoverableCredentialMetadata>,
      webauthn::AssertionMediationType,
      base::RepeatingCallback<void(const std::vector<uint8_t>&)>,
      base::RepeatingCallback<void(std::u16string_view, std::u16string_view)>,
      base::RepeatingClosure,
      base::RepeatingCallback<void(webauthn::NonCredentialReturnReason)>)
      override {}
  void CleanupWebAuthnRequest(content::RenderFrameHost*) override {}
  bool ShouldDisallowCredentialRequest(content::RenderFrameHost*) override {
    return false;
  }
};

class Resources : public content::ContentClient {
 public:
  void AddContentDecryptionModules(
      std::vector<content::CdmInfo>* systems,
      std::vector<media::CdmHostFilePath>*) override {
    if (systems)
      cdm::AddAndroidWidevineCdm(systems);
  }
  media::MediaDrmBridgeClient* GetMediaDrmBridgeClient() override {
    return new Drm;
  }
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

class DroidClient : public Client {
 public:
  static float& TextSize() {
    static float size = 1;
    return size;
  }
  static bool& Echo() {
    static bool echo = false;
    return echo;
  }

  void OverrideWebPreferences(content::WebContents* contents,
                              content::SiteInstance& site,
                              blink::web_pref::WebPreferences* prefs) override {
    Client::OverrideWebPreferences(contents, site, prefs);
    prefs->font_scale_factor = TextSize();
    prefs->password_echo_enabled_touch = Echo();
  }

  bool ShouldUseGmsCoreGeolocationProvider() override { return true; }

  void GetAdditionalMappedFilesForChildProcess(
      const base::CommandLine& line,
      int child,
      content::PosixFileDescriptorInfo* files) override {
    auto* all = base::GlobalDescriptors::GetInstance();
    files->ShareWithRegion(kPak, all->Get(kPak), all->GetRegion(kPak));
  }
};

class Main : public content::ContentMainDelegate {
 public:
  std::optional<int> BasicStartupComplete() override {
    base::StatisticsRecorder::SetRecordChecker(std::make_unique<NoStats>());
    OfferSeal();
    content::Compositor::Initialize();
    base::CommandLine* line = base::CommandLine::ForCurrentProcess();
    if (!line->HasSwitch(switches::kProcessType)) {
      const auto both = [line](const char* which, const char* ours) {
        const std::string theirs = line->GetSwitchValueASCII(which);
        line->RemoveSwitch(which);
        line->AppendSwitchASCII(
            which, theirs.empty() ? std::string(ours) : theirs + "," + ours);
      };
      both(switches::kDisableFeatures, kOff);
      both(switches::kEnableFeatures, kOn);
    }
    return std::nullopt;
  }

  void PreSandboxStartup() override {
    auto* all = base::GlobalDescriptors::GetInstance();
    int fd = all->MaybeGet(kPak);
    base::MemoryMappedFile::Region region;
    if (fd >= 0) {
      region = all->GetRegion(kPak);
    } else {
      fd = base::android::OpenApkAsset("assets/engine.pak", &region);
      CHECK_GE(fd, 0);
      all->Set(kPak, fd, region);
    }
    base::File file(fd);
    ui::ResourceBundle::InitSharedInstanceWithPakFileRegion(file.Duplicate(),
                                                            region);
    ui::ResourceBundle::GetSharedInstance().AddDataPackFromFileRegion(
        file.Duplicate(), region, ui::k100Percent);
    file.TakePlatformFile();
  }

  std::optional<int> PostEarlyInitialization(InvokedIn in) override {
    net::HttpCache::SplitCacheFeatureEnableByDefault();
    net::NetworkAnonymizationKey::PartitionByDefault();
    base::features::Init();
    return std::nullopt;
  }

  std::variant<int, content::MainFunctionParams> RunProcess(
      const std::string& type,
      content::MainFunctionParams params) override {
    if (!type.empty())
      return std::move(params);
    base::CurrentProcess::GetInstance().SetProcessType(
        base::CurrentProcessType::PROCESS_BROWSER);
    std::unique_ptr<content::BrowserMainRunner> runner =
        content::BrowserMainRunner::Create();
    const int code = runner->Initialize(std::move(params));
    CHECK_LT(code, 0);
    std::ignore = runner.release();
    return 0;
  }

 protected:
  content::ContentClient* CreateContentClient() override { return &resources_; }
  content::ContentBrowserClient* CreateContentBrowserClient() override {
    client_ = std::make_unique<DroidClient>();
    return client_.get();
  }
  content::ContentRendererClient* CreateContentRendererClient() override {
    renderer_ = MakeRenderer();
    return renderer_.get();
  }
  content::ContentUtilityClient* CreateContentUtilityClient() override {
    utility_ = MakeUtility();
    return utility_.get();
  }

 private:
  Resources resources_;
  std::unique_ptr<Client> client_;
  std::unique_ptr<content::ContentRendererClient> renderer_;
  std::unique_ptr<content::ContentUtilityClient> utility_;
};

EngineText T(const std::string& s) {
  return {s.data(), s.size()};
}

ScopedJavaLocalRef<jstring> J(EngineText text) {
  std::string s(View(text));
  return ConvertUTF8ToJavaString(
      AttachCurrentThread(),
      base::IsStringUTF8AllowingNoncharacters(s) ? s : std::string());
}

EngineHost MakeHost() {
  EngineHost h = {};
  h.version = ENGINE_VERSION;
  h.ready = [] { Java_Engine_onReady(AttachCurrentThread()); };
  h.changed = [](EngineTab tab, uint32_t what) {
    Java_Engine_onChanged(AttachCurrentThread(), static_cast<jlong>(tab),
                          static_cast<jint>(what));
  };
  h.opened = [](EngineTab from, EngineTab tab, const EngineOpening* how) {
    return static_cast<bool>(Java_Engine_onOpened(
        AttachCurrentThread(), static_cast<jlong>(from),
        static_cast<jlong>(tab), how ? static_cast<jint>(how->place) : 0));
  };
  h.closed = [](EngineTab tab) {
    Java_Engine_onClosed(AttachCurrentThread(), static_cast<jlong>(tab));
  };
  h.ask = [](EngineTab tab, EngineRequest request, EngineQuestion question,
             EngineText site, EngineText detail) {
    Java_Engine_onAsk(AttachCurrentThread(), static_cast<jlong>(tab),
                      static_cast<jlong>(request), static_cast<jint>(question),
                      J(site), J(detail));
  };
  h.updated = [](EngineRequest request, EngineText detail) {
    Java_Engine_onUpdated(AttachCurrentThread(), static_cast<jlong>(request),
                          J(detail));
  };
  h.menu = [](EngineTab tab, const EngineMenu* m) {
    Java_Engine_onMenu(AttachCurrentThread(), static_cast<jlong>(tab), m->x,
                       m->y, J(m->link), J(m->image), J(m->selection),
                       J(m->title), static_cast<jint>(m->kind),
                       static_cast<jint>(m->can), m->editable);
  };
  h.serve = [](EngineTab, EngineRequest request, const EngineFetch*) {
    EngineAnswer(request, false, {});
  };
  h.dropped = [](EngineRequest request) {
    Java_Engine_onDropped(AttachCurrentThread(), static_cast<jlong>(request));
  };
  h.notice = [](const EngineNotice* n) {
    JNIEnv* env = AttachCurrentThread();
    Java_Engine_onNotice(
        env, J(n->id), J(n->site), J(n->title), J(n->body),
        base::android::ToJavaByteArray(
            env,
            std::string(n->icon.bytes ? n->icon.bytes : "", n->icon.length)),
        n->silent, n->persistent);
  };
  h.unnotice = [](EngineText id) {
    Java_Engine_onUnnotice(AttachCurrentThread(), J(id));
  };
  h.download = [](const EngineDownload* d) {
    Java_Engine_onDownload(AttachCurrentThread(), static_cast<jlong>(d->id),
                           J(d->file), J(d->address), d->received, d->total,
                           static_cast<jint>(d->state), d->secret);
  };
  h.printed = [](EngineTab tab, EngineText title, EngineText pdf) {
    JNIEnv* env = AttachCurrentThread();
    Java_Engine_onPrinted(
        env, static_cast<jlong>(tab), J(title),
        base::android::ToJavaByteArray(
            env, std::string(pdf.bytes ? pdf.bytes : "", pdf.length)));
  };
  h.passkey = [](EngineRequest, EnginePasskeyState) {};
  h.sign = [](EngineTab, EngineRequest request, const EngineSign*) {
    EngineReply(request, {}, {});
  };
  h.unlock = [](EngineTab, EngineRequest request, EngineText, EngineText) {
    EngineReply(request, {}, {});
  };
  h.visited = [](EngineText, EngineText, EngineText, EngineText) {};
  h.said = [](EngineTab tab, EngineRequest script, EngineRequest page,
              EngineText site, EngineText value) {
    JNIEnv* env = AttachCurrentThread();
    Java_Engine_onSaid(env, static_cast<jlong>(tab), static_cast<jlong>(script),
                       static_cast<jlong>(page), J(site), J(value));
  };
  h.floated = [](EngineTab tab, void* view, int32_t width, int32_t height) {
    Java_Engine_onFloated(AttachCurrentThread(), static_cast<jlong>(tab),
                          view || width > 0, width, height);
  };
  h.swiped = [](EngineTab, EngineSwipe, double) { return false; };
  h.want = [](const EngineWant* w) {
    return static_cast<bool>(
        Java_Engine_onWant(AttachCurrentThread(), static_cast<jint>(w->what),
                           J(w->addon), static_cast<jlong>(w->tab), w->index));
  };
  h.addon = [](EngineText id, EngineTab tab) {
    Java_Engine_onAddon(AttachCurrentThread(), J(id), static_cast<jlong>(tab));
  };
  h.play = [](EngineTab, EngineRequest, EngineCast, EngineText) {};
  h.stage = [](EngineTab, EngineTab, EngineTab) {};
  h.place = [](EngineTab, int32_t, int32_t, int32_t, int32_t) {};
  return h;
}

class Film : public Screen {
 public:
  explicit Film(EngineTab tab)
      : tab_(tab), layer_(cc::slim::SurfaceLayer::Create()) {
    layer_->SetIsDrawable(true);
    layer_->SetStretchContentToFillBounds(true);
    layer_->SetHideLayerAndSubtree(true);
    All()[tab_] = this;
  }
  ~Film() override {
    layer_->RemoveFromParent();
    if (auto* compositor = Compositor(); compositor && sink_.is_valid())
      compositor->RemoveChildFrameSink(sink_);
    if (All()[tab_] == this)
      All().erase(tab_);
  }

  static std::map<EngineTab, Film*>& All() {
    static base::NoDestructor<std::map<EngineTab, Film*>> all;
    return *all;
  }

  void* View() override { return this; }
  gfx::Size Size() override { return layer_->bounds(); }

  void Show(const viz::SurfaceId& surface) override {
    Tab* tab = Tab::Find(tab_);
    ui::ViewAndroid* page =
        tab ? tab->web_contents()->GetNativeView() : nullptr;
    if (!page || !page->GetLayer())
      return;
    if (auto* compositor = Compositor();
        compositor && sink_ != surface.frame_sink_id()) {
      compositor->AddChildFrameSink(surface.frame_sink_id());
      if (sink_.is_valid())
        compositor->RemoveChildFrameSink(sink_);
      sink_ = surface.frame_sink_id();
    }
    layer_->SetSurfaceId(surface, cc::DeadlinePolicy::UseDefaultDeadline());
    if (!layer_->parent())
      page->GetLayer()->AddChild(layer_);
  }

  void Fit(const gfx::Size& size) {
    layer_->SetBounds(size);
    layer_->SetHideLayerAndSubtree(size.IsEmpty());
  }

 private:
  ui::WindowAndroidCompositor* Compositor() {
    Tab* tab = Tab::Find(tab_);
    ui::ViewAndroid* page =
        tab ? tab->web_contents()->GetNativeView() : nullptr;
    ui::WindowAndroid* window = page ? page->GetWindowAndroid() : nullptr;
    return window ? window->GetCompositor() : nullptr;
  }

  const EngineTab tab_;
  const scoped_refptr<cc::slim::SurfaceLayer> layer_;
  viz::FrameSinkId sink_;
};

class NoIdentities : public net::ClientCertStore {
 public:
  void GetClientCerts(scoped_refptr<const net::SSLCertRequestInfo> wanted,
                      ClientCertListCallback done) override {
    std::move(done).Run({});
  }
};

class NoPane : public PaneView {
 public:
  void Open(const std::vector<gfx::Rect>& boxes) override {}
};

}

void RunRaw(const std::string&) {}
void DeliverRaw(const std::string&) {}
std::string PackImage(void*) {
  return "";
}
void* UnpackImage(const std::string&) {
  return nullptr;
}
void* ImageFrom(int, int, base::span<const uint8_t>) {
  return nullptr;
}
void DropImage(void*) {}
void* Floating(EngineTab) {
  return nullptr;
}
void* FrontView(EngineTab) {
  return nullptr;
}
bool FocusHere(EngineTab) {
  return false;
}
void DropPlace(EngineTab) {}
std::vector<EngineTab> DropPlaces() {
  return {};
}
void TakeNative(uint32_t, Reader&) {}
void BeginFront() {}
void AttachView(EngineTab, uint64_t, int, int) {}
void PlaceView(EngineTab, int, int) {}
void DetachViews() {}
base::FilePath BackProgram() {
  return base::FilePath();
}
base::FilePath ProgramIn(const base::FilePath&) {
  return base::FilePath();
}
bool Trusted(int) {
  return false;
}
bool TrustedAt(const base::FilePath&) {
  return false;
}
void PrepareFront() {}

std::unique_ptr<device::GeolocationSystemPermissionManager> MakeLocation() {
  return nullptr;
}
std::unique_ptr<net::ClientCertStore> MakeIdentities() {
  return std::make_unique<NoIdentities>();
}
void SizeScreen(EngineTab tab, int width, int height) {
  if (auto film = Film::All().find(tab); film != Film::All().end())
    film->second->Fit(gfx::Size(width, height));
}
std::unique_ptr<Screen> MakeScreen(EngineTab tab, const gfx::Size&) {
  return std::make_unique<Film>(tab);
}
bool ChipPlaysAv1() {
  return false;
}
void GiveSnap(void* context,
              EngineSnapDone done,
              const SkBitmap&,
              const std::string& about) {
  done(context, nullptr, Text(about));
}
void GiveShot(void* context, EngineShotDone done, const SkBitmap&) {
  done(context, nullptr);
}
std::unique_ptr<content::EyeDropper> MakeDropper(content::EyeDropperListener*) {
  return nullptr;
}
std::unique_ptr<content::WebContentsViewDelegate> MakeViewDelegate(
    content::WebContents*) {
  return nullptr;
}
Paper GetPaper() {
  return {595, 842, 36, 36, 36, 36};
}
bool PassKey(EngineTab,
             content::WebContents*,
             const input::NativeWebKeyboardEvent&) {
  return false;
}
void ShowView(content::WebContents*) {}
void DropView(content::WebContents*) {}
std::unique_ptr<PaneView> PlacePane(content::WebContents*,
                                    content::WebContents*) {
  return std::make_unique<NoPane>();
}
void* NativeView(EngineTab) {
  return nullptr;
}
void SetSpelling(bool) {}
void BindSpeller(mojo::PendingReceiver<spellcheck::mojom::SpellCheckHost>) {}

static jboolean JNI_Engine_Prepare(JNIEnv* env,
                                   const JavaRef<jstring>& folder,
                                   const JavaRef<jstring>& languages,
                                   const JavaRef<jbyteArray>& key) {
  std::vector<uint8_t> bytes;
  base::android::JavaByteArrayToByteVector(env, key, &bytes);
  const std::string at = ConvertJavaStringToUTF8(env, folder),
                    says = ConvertJavaStringToUTF8(env, languages),
                    seal(bytes.begin(), bytes.end());
  webauthn::WebAuthnClientAndroid::SetClient(std::make_unique<Passes>());

  net::NetworkChangeNotifier::SetFactory(
      new net::NetworkChangeNotifierFactoryAndroid());
  EngineHost host = MakeHost();
  host.folder = T(at);
  host.languages = T(says);
  host.key = T(seal);
  return SetHost(&host) && KeyFits();
}

static jlong JNI_Engine_Open(JNIEnv* env, jboolean secret) {
  return static_cast<jlong>(EngineOpen(secret));
}
static std::map<jlong, scoped_refptr<cc::slim::SolidColorLayer>>& Strips() {
  static base::NoDestructor<
      std::map<jlong, scoped_refptr<cc::slim::SolidColorLayer>>>
      strips;
  return *strips;
}
static void JNI_Engine_Close(JNIEnv* env, jlong tab) {
  Strips().erase(tab);
  EngineClose(static_cast<EngineTab>(tab));
}
static jboolean JNI_Engine_Load(JNIEnv* env,
                                jlong tab,
                                const JavaRef<jstring>& address) {
  const std::string to = ConvertJavaStringToUTF8(env, address);
  return EngineLoad(static_cast<EngineTab>(tab), T(to));
}
static void JNI_Engine_Set(JNIEnv* env, jint setting, jboolean on) {
  EngineSet(static_cast<EngineSetting>(setting), on);
}
static void JNI_Engine_AllowCookies(JNIEnv* env,
                                    const JavaRef<jstring>& site,
                                    jboolean allow) {
  const std::string to = ConvertJavaStringToUTF8(env, site);
  EngineAllowCookies(T(to), allow);
}
static void JNI_Engine_AllowPopups(JNIEnv* env,
                                   const JavaRef<jstring>& site,
                                   jboolean allow) {
  const std::string to = ConvertJavaStringToUTF8(env, site);
  EngineAllowPopups(T(to), allow);
}
static jboolean JNI_Engine_Danger(JNIEnv* env,
                                  const JavaRef<jbyteArray>& marks) {
  std::string all;
  base::android::JavaByteArrayToString(env, marks, &all);
  return EngineDanger(T(all));
}
static void JNI_Engine_Revoked(JNIEnv* env, const JavaRef<jbyteArray>& list) {
  std::string all;
  base::android::JavaByteArrayToString(env, list, &all);
  EngineRevoked(T(all));
}

static jboolean JNI_Engine_Restore(JNIEnv* env,
                                   jlong tab,
                                   const JavaRef<jstring>& history) {
  const std::string all = ConvertJavaStringToUTF8(env, history);
  return EngineRestore(static_cast<EngineTab>(tab), T(all));
}
static void JNI_Engine_Act(JNIEnv* env, jlong tab, jint action) {
  EngineDo(static_cast<EngineTab>(tab), static_cast<EngineAction>(action));
}
static jint JNI_Engine_State(JNIEnv* env, jlong tab) {
  return static_cast<jint>(EngineGet(static_cast<EngineTab>(tab)));
}
static ScopedJavaLocalRef<jstring> JNI_Engine_Read(JNIEnv* env,
                                                   jlong tab,
                                                   jint what) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  return ConvertUTF8ToJavaString(
      env, one ? one->Read(static_cast<EngineChange>(what)) : std::string());
}
static void JNI_Engine_Answer(JNIEnv* env,
                              jlong request,
                              jboolean yes,
                              const JavaRef<jstring>& text) {
  const std::string words = ConvertJavaStringToUTF8(env, text);
  EngineAnswer(static_cast<EngineRequest>(request), yes, T(words));
}

static void JNI_Engine_Autofill(JNIEnv* env, jlong tab) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  if (!one)
    return;
  auto* provider =
      autofill::AutofillProvider::FromWebContents(one->web_contents());
  if (!provider ||
      autofill::ContentAutofillClient::FromWebContents(one->web_contents()))
    return;
  android_autofill::AndroidAutofillClient::CreateForWebContents(
      one->web_contents());
  provider->MaybeInitKeyboardSuppressor();
}
static jboolean JNI_Engine_Kin(JNIEnv* env, const JavaRef<jstring>& ranges) {
  const std::string text = base::android::ConvertJavaStringToUTF8(env, ranges);
  return EngineKin({text.data(), text.size()});
}
static jboolean JNI_Engine_AskOthers(JNIEnv* env,
                                     const JavaRef<jstring>& servers) {
  const std::string text = base::android::ConvertJavaStringToUTF8(env, servers);
  return EngineAskOthers({text.data(), text.size()});
}
static jboolean JNI_Engine_Resolver(JNIEnv* env,
                                    const JavaRef<jstring>& servers) {
  const std::string text = base::android::ConvertJavaStringToUTF8(env, servers);
  return EngineResolver({text.data(), text.size()});
}
static jboolean JNI_Engine_IsSite(JNIEnv* env, const JavaRef<jstring>& host) {
  const std::string text = base::android::ConvertJavaStringToUTF8(env, host);
  return EngineIsSite({text.data(), text.size()});
}
static void JNI_Engine_Go(JNIEnv* env, jlong tab, jint steps) {
  EngineGo(static_cast<EngineTab>(tab), steps);
}
static void JNI_Engine_Zoom(JNIEnv* env, jlong tab, jdouble percent) {
  EngineZoom(static_cast<EngineTab>(tab), percent);
}
static void JNI_Engine_Find(JNIEnv* env,
                            jlong tab,
                            const JavaRef<jstring>& text,
                            jboolean forward,
                            jboolean again) {
  const std::string words = ConvertJavaStringToUTF8(env, text);
  EngineFind(static_cast<EngineTab>(tab), T(words), forward, again);
}
static void JNI_Engine_FloatSize(JNIEnv* env,
                                 jlong tab,
                                 jint width,
                                 jint height) {
  SizeScreen(static_cast<EngineTab>(tab), width, height);
}
static std::vector<uint8_t> Raw(JNIEnv* env, const JavaRef<jbyteArray>& from) {
  std::vector<uint8_t> to;
  if (from) {
    base::android::JavaByteArrayToByteVector(env, from, &to);
  }
  return to;
}
static ScopedJavaLocalRef<jbyteArray> JNI_Curves_SignPublic(
    JNIEnv* env,
    const JavaRef<jbyteArray>& seed) {
  return base::android::ToJavaByteArray(env, SignPublic(Raw(env, seed)));
}
static ScopedJavaLocalRef<jbyteArray> JNI_Curves_Sign(
    JNIEnv* env,
    const JavaRef<jbyteArray>& seed,
    const JavaRef<jbyteArray>& data) {
  return base::android::ToJavaByteArray(env,
                                        Sign(Raw(env, seed), Raw(env, data)));
}
static jboolean JNI_Curves_Signed(JNIEnv* env,
                                  const JavaRef<jbyteArray>& key,
                                  const JavaRef<jbyteArray>& mark,
                                  const JavaRef<jbyteArray>& data) {
  return Signed(Raw(env, key), Raw(env, mark), Raw(env, data));
}
static ScopedJavaLocalRef<jbyteArray> JNI_Curves_BoxPublic(
    JNIEnv* env,
    const JavaRef<jbyteArray>& seed) {
  return base::android::ToJavaByteArray(env, BoxPublic(Raw(env, seed)));
}
static ScopedJavaLocalRef<jbyteArray> JNI_Curves_Wrap(
    JNIEnv* env,
    const JavaRef<jbyteArray>& key) {
  return base::android::ToJavaByteArray(env, Wrap(Raw(env, key)));
}
static ScopedJavaLocalRef<jbyteArray> JNI_Curves_Unwrap(
    JNIEnv* env,
    const JavaRef<jbyteArray>& seed,
    const JavaRef<jbyteArray>& start) {
  return base::android::ToJavaByteArray(
      env, Unwrap(Raw(env, seed), Raw(env, start)));
}
static void JNI_Engine_Keyboard(JNIEnv* env,
                                jlong tab,
                                jint width,
                                jint height,
                                jint covered) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  if (!one)
    return;
  one->KeyboardOver(covered);
  one->web_contents()->GetNativeView()->NotifyVirtualKeyboardOverlayRect(
      covered > 0 ? gfx::Rect(0, height - covered, width, covered)
                  : gfx::Rect());
}

static void JNI_Engine_Bar(JNIEnv* env,
                           jlong tab,
                           jint height,
                           jboolean shrinks) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  if (!one)
    return;
  one->BarOver(height, shrinks);
  one->web_contents()->GetNativeView()->OnControlsResizeViewChanged(shrinks);
}

static void JNI_Engine_Hang(JNIEnv* env,
                            jlong tab,
                            jint from,
                            jint width,
                            jint height,
                            jint colour) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  cc::slim::Layer* layer =
      one ? one->web_contents()->GetNativeView()->GetLayer() : nullptr;
  if (!layer)
    return;
  layer->SetPosition(gfx::PointF(0, from));
  scoped_refptr<cc::slim::SolidColorLayer>& strip = Strips()[tab];
  if (!strip) {
    strip = cc::slim::SolidColorLayer::Create();
    strip->SetIsDrawable(true);
  }
  if (strip->parent() != layer)
    layer->AddChild(strip);
  strip->SetBounds(gfx::Size(width, height));
  strip->SetPosition(gfx::PointF(0, -height));
  strip->SetBackgroundColor(SkColor4f::FromColor(static_cast<SkColor>(colour)));
}
static void JNI_Engine_BarState(JNIEnv* env,
                                jlong tab,
                                jboolean may,
                                jboolean shown,
                                jboolean glides) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  if (!one)
    return;
  const cc::BrowserControlsState now = shown
                                           ? cc::BrowserControlsState::kShown
                                           : cc::BrowserControlsState::kHidden;
  one->web_contents()->UpdateBrowserControlsState(
      may ? cc::BrowserControlsState::kBoth : now, now, glides, std::nullopt);
}

static void JNI_Engine_Write(JNIEnv* env) {
  content::BrowserContext* profile =
      Client::Get() ? Client::Get()->profile(false) : nullptr;
  if (!profile)
    return;
  profile->ForEachLoadedStoragePartition([](content::StoragePartition* one) {
    one->GetCookieManagerForBrowserProcess()->FlushCookieStore(
        base::DoNothing());
    one->Flush();
  });
}
static void JNI_Engine_Look(JNIEnv* env, jfloat text, jboolean echo) {
  DroidClient::TextSize() = text;
  DroidClient::Echo() = echo;
}
static jlong JNI_Engine_Inspect(JNIEnv* env, jlong tab, jint x, jint y) {
  return static_cast<jlong>(EngineInspect(static_cast<EngineTab>(tab), x, y));
}

static void Carried(void* number, EngineText text) {
  JNIEnv* env = AttachCurrentThread();
  Java_Engine_onCarried(
      env, static_cast<jlong>(reinterpret_cast<intptr_t>(number)),
      base::android::ToJavaByteArray(
          env, std::string(text.bytes ? text.bytes : "", text.length)));
}

template <typename Ask>
static ScopedJavaLocalRef<jstring> Words(JNIEnv* env, Ask ask) {
  std::string all(ask(nullptr, 0), 0);
  if (!all.empty())
    all.resize(std::min(all.size(), ask(all.data(), all.size())));
  return ConvertUTF8ToJavaString(env, all);
}
static void JNI_Engine_AddAddon(JNIEnv* env,
                                const JavaRef<jstring>& folder,
                                jlong number) {
  const std::string from = ConvertJavaStringToUTF8(env, folder);
  EngineAddAddon(
      T(from), reinterpret_cast<void*>(static_cast<intptr_t>(number)),
      [](void* context, EngineText id, EngineText problem) {
        const std::string both =
            std::string(id.bytes ? id.bytes : "", id.length) +
            std::string(1, 0) +
            std::string(problem.bytes ? problem.bytes : "", problem.length);
        Carried(context, T(both));
      });
}
static jboolean JNI_Engine_DropAddon(JNIEnv* env, const JavaRef<jstring>& id) {
  const std::string which = ConvertJavaStringToUTF8(env, id);
  return EngineDropAddon(T(which));
}
static ScopedJavaLocalRef<jstring> JNI_Engine_Addons(JNIEnv* env) {
  return Words(env,
               [](char* out, size_t room) { return EngineAddons(out, room); });
}
static ScopedJavaLocalRef<jstring>
JNI_Engine_ReadAddon(JNIEnv* env, const JavaRef<jstring>& id, jlong tab) {
  const std::string which = ConvertJavaStringToUTF8(env, id);
  return Words(env, [&](char* out, size_t room) {
    return EngineReadAddon(T(which), static_cast<EngineTab>(tab), out, room);
  });
}
static void JNI_Engine_AddonIcon(JNIEnv* env,
                                 const JavaRef<jstring>& id,
                                 jlong tab,
                                 jint size,
                                 jlong number) {
  const std::string which = ConvertJavaStringToUTF8(env, id);
  EngineAddonIcon(T(which), static_cast<EngineTab>(tab), size,
                  reinterpret_cast<void*>(static_cast<intptr_t>(number)),
                  &Carried);
}
static jboolean JNI_Engine_PressAddon(JNIEnv* env,
                                      const JavaRef<jstring>& id,
                                      jlong tab) {
  const std::string which = ConvertJavaStringToUTF8(env, id);
  return EnginePressAddon(T(which), static_cast<EngineTab>(tab));
}

static void JNI_Engine_Arrange(JNIEnv* env,
                               jint id,
                               const JavaRef<jlongArray>& tabs,
                               jlong front,
                               jboolean focused,
                               jint width,
                               jint height) {
  std::vector<int64_t> all;
  base::android::JavaLongArrayToInt64Vector(env, tabs, &all);
  std::vector<EngineTab> there;
  for (const int64_t one : all) {
    if (Tab::Find(static_cast<EngineTab>(one)))
      there.push_back(static_cast<EngineTab>(one));
  }
  if (there.empty())
    return EngineDropWindow(id);
  const EngineWindow window = {id,
                               false,
                               static_cast<bool>(focused),
                               EngineWindowLarge,
                               0,
                               0,
                               width,
                               height,
                               there.data(),
                               there.size(),
                               0,
                               static_cast<EngineTab>(front)};
  EngineArrange(&window);
}
static jlong JNI_Engine_AddonOptions(JNIEnv* env, const JavaRef<jstring>& id) {
  const std::string which = ConvertJavaStringToUTF8(env, id);
  return static_cast<jlong>(EngineOpenAddonOptions(T(which)));
}
static jlong JNI_Engine_AddScript(JNIEnv* env,
                                  const JavaRef<jstring>& code,
                                  jboolean frames,
                                  jboolean secret) {
  const std::string words = ConvertJavaStringToUTF8(env, code);
  return static_cast<jlong>(EngineAddScript(T(words), frames, secret));
}
static void JNI_Engine_RemoveScript(JNIEnv* env, jlong script) {
  EngineRemoveScript(static_cast<EngineRequest>(script));
}
static void JNI_Engine_Say(JNIEnv* env,
                           jlong page,
                           const JavaRef<jstring>& code) {
  const std::string words = ConvertJavaStringToUTF8(env, code);
  EngineSay(static_cast<EngineRequest>(page), T(words));
}
static void JNI_Engine_Pack(JNIEnv* env, jlong tab, jlong number) {
  EnginePack(static_cast<EngineTab>(tab),
             reinterpret_cast<void*>(static_cast<intptr_t>(number)), &Carried);
}
static void JNI_Engine_Unpack(JNIEnv* env,
                              jlong tab,
                              const JavaRef<jbyteArray>& parcel,
                              jlong number) {
  const std::vector<uint8_t> raw = Raw(env, parcel);
  EngineUnpack(
      static_cast<EngineTab>(tab),
      EngineText{reinterpret_cast<const char*>(raw.data()), raw.size()},
      reinterpret_cast<void*>(static_cast<intptr_t>(number)), &Carried);
}
static void JNI_Engine_Image(JNIEnv* env,
                             jlong tab,
                             const JavaRef<jstring>& address,
                             jint size,
                             jlong number) {
  const std::string from = ConvertJavaStringToUTF8(env, address);
  EngineImage(static_cast<EngineTab>(tab), T(from), size,
              reinterpret_cast<void*>(static_cast<intptr_t>(number)), &Carried);
}
static void JNI_Engine_Print(JNIEnv* env, jlong tab) {
  EnginePrint(static_cast<EngineTab>(tab));
}
static void JNI_Engine_Seek(JNIEnv* env, jlong tab, jdouble seconds) {
  EngineSeek(static_cast<EngineTab>(tab), seconds);
}
static void JNI_Engine_FindStop(JNIEnv* env, jlong tab) {
  EngineFindStop(static_cast<EngineTab>(tab));
}
static void JNI_Engine_Save(JNIEnv* env,
                            jlong tab,
                            const JavaRef<jstring>& address) {
  const std::string from = ConvertJavaStringToUTF8(env, address);
  EngineSave(static_cast<EngineTab>(tab), T(from));
}
static void JNI_Engine_Download(JNIEnv* env, jlong download, jint action) {
  EngineDownloadDo(static_cast<EngineRequest>(download),
                   static_cast<EngineDownloadAction>(action));
}
static void JNI_Engine_Noticed(JNIEnv* env,
                               const JavaRef<jstring>& id,
                               const JavaRef<jstring>& site,
                               jboolean persistent,
                               jboolean clicked) {
  const std::string which = ConvertJavaStringToUTF8(env, id),
                    whose = ConvertJavaStringToUTF8(env, site);
  EngineNoticed(T(which), T(whose), persistent, clicked);
}
static void JNI_Engine_Clear(JNIEnv* env,
                             const JavaRef<jstring>& site,
                             jboolean data,
                             jboolean cache,
                             jdouble seconds) {
  const std::string whose = ConvertJavaStringToUTF8(env, site);
  EngineClear(T(whose), data, cache, seconds);
}
static void JNI_Engine_MenuAct(JNIEnv* env, jlong tab, jint action) {
  EngineMenuDo(static_cast<EngineTab>(tab),
               static_cast<EngineMenuAction>(action));
}
static ScopedJavaLocalRef<jobject> JNI_Engine_Page(JNIEnv* env, jlong tab) {
  Tab* one = Tab::Find(static_cast<EngineTab>(tab));
  return one ? one->web_contents()->GetJavaWebContents()
             : ScopedJavaLocalRef<jobject>();
}

bool Begin() {
  if (!content::android::OnJNIOnLoadInit())
    return false;
  content::SetContentMainDelegate(new Main);
  return true;
}

}

void EngineKey(EngineText,
               EngineText,
               EngineText,
               EngineText,
               void* context,
               EngineKeyDone done) {
  done(context, {}, {}, {});
}
void EnginePasskeys(void* context,
                    void (*done)(void* context, EngineText passkeys)) {
  done(context, {});
}
void EngineForgetPasskey(EngineText) {}
void EngineGivePasskey(const EnginePasskey*,
                       void* context,
                       void (*done)(void* context, EngineText problem)) {
  constexpr char kNo[] = "refused";
  done(context, EngineText{kNo, sizeof(kNo) - 1});
}

bool NativeInitializationHook(base::android::LibraryProcessType) {
  return engine::Begin();
}

JNI_EXPORT jint JNI_OnLoad(JavaVM* vm, void*) {
  base::android::InitVM(vm);
  base::android::SetNativeInitializationHook(NativeInitializationHook);
  return JNI_VERSION_1_4;
}

DEFINE_JNI(Curves)
DEFINE_JNI(Engine)
