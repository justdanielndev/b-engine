#include "engine/renderer.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/task/bind_post_task.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/renderer/loadtimes_bindings.h"
#include "components/network_hints/renderer/web_prescient_networking_impl.h"
#include "components/printing/renderer/print_render_frame_helper.h"
#include "components/mirroring/service/mirroring_service.h"
#include "components/services/print_compositor/print_compositor_impl.h"
#include "components/spellcheck/renderer/spellcheck.h"
#include "components/spellcheck/renderer/spellcheck_provider.h"
#include "components/visitedlink/renderer/visitedlink_reader.h"
#include "components/viz/common/frame_timing_details.h"
#include "content/public/common/isolated_world_ids.h"
#include "content/public/renderer/chrome_object_extensions_utils.h"
#include "content/public/renderer/content_renderer_client.h"
#include "content/public/common/page_visibility_state.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/utility/content_utility_client.h"
#include "content/public/utility/utility_thread.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "engine/addons_page.h"
#include "engine/copies.h"
#include "engine/drawn.h"
#include "engine/fresh.mojom.h"
#include "engine/peek.h"
#include "engine/rest_frame.h"
#include "engine/rest_inside.h"
#include "engine/fields.mojom.h"
#include "engine/pick_page.h"
#include "engine/ways_page.h"
#include "engine/hidden.h"
#include "engine/hidden.mojom.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "gin/converter.h"
#include "gin/dictionary.h"
#include "media/base/eme_constants.h"
#include "media/base/key_system_info.h"
#include "media/mojo/mojom/media_player.mojom.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/service_factory.h"
#include "net/base/load_flags.h"
#include "net/base/net_errors.h"
#include "net/http/http_util.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/service_manager/public/cpp/local_interface_provider.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/url_loader_throttle_provider.h"
#include "third_party/blink/public/platform/web_font_description.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_autofill_client.h"
#include "third_party/blink/public/web/web_css_origin.h"
#include "third_party/blink/public/web/web_custom_element.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_document_loader.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_form_control_element.h"
#include "third_party/blink/public/web/web_frame_widget.h"
#include "third_party/blink/public/web/web_hit_test_result.h"
#include "third_party/blink/public/web/web_input_element.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_local_frame_observer.h"
#include "third_party/blink/public/web/web_performance_metrics_for_reporting.h"
#include "third_party/blink/public/web/web_script_source.h"
#include "third_party/blink/public/web/web_node.h"
#include "third_party/blink/public/web/web_option_element.h"
#include "third_party/blink/public/web/web_still.h"
#include "third_party/blink/public/web/web_view.h"
#include "third_party/blink/public/web/web_view_observer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace blink {
extern void (*g_wanted_keys)(const WebString&);
}

#if BUILDFLAG(IS_MAC)
#include <CoreText/CoreText.h>

#include "base/apple/scoped_cftyperef.h"
#endif

namespace engine {
namespace {

#if BUILDFLAG(IS_MAC)
void WarmFonts() {
  for (CFStringRef name :
       {CFSTR("Times"), CFSTR("Helvetica"), CFSTR("Arial")}) {
    base::apple::ScopedCFTypeRef<CTFontRef> font(
        CTFontCreateWithName(name, 16, nullptr));
    const UniChar letter = 'a';
    CGGlyph glyph = 0;
    CTFontGetGlyphsForCharacters(font.get(), &letter, &glyph, 1);
    base::apple::ScopedCFTypeRef<CFStringRef> family(
        CTFontCopyFamilyName(font.get()));
  }
  base::apple::ScopedCFTypeRef<CTFontRef> own(
      CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13, nullptr));
}
#endif

constexpr size_t kMostTold = 1000;

class PrintDelegate : public printing::PrintRenderFrameHelper::Delegate {
 public:
  blink::WebElement GetPdfElement(blink::WebLocalFrame* frame) override {
    return blink::WebElement();
  }
  bool IsPrintPreviewEnabled() override { return false; }
  bool ShouldGenerateTaggedPDF() override { return false; }
  bool OverridePrint(blink::WebLocalFrame* frame) override { return false; }
};

bool Works() {
  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate) {
    return false;
  }
  const v8::HandleScope scope(isolate);
  const v8::Local<v8::Context> context = v8::Context::New(isolate);
  const v8::Context::Scope inside(context);
  const v8::MicrotasksScope tasks(context,
                                  v8::MicrotasksScope::kDoNotRunMicrotasks);
  const v8::TryCatch caught(isolate);
  v8::Local<v8::String> text;
  v8::Local<v8::Script> script;
  v8::Local<v8::Value> answer;
  return v8::String::NewFromUtf8(
             isolate,
             "let s=0;const f=i=>({v:i%7}).v;for(let i=0;i<30000;i++)s+=f(i);"
             "s===89995&&/(a+)b/.exec('xaab')[1]==='aa'")
             .ToLocal(&text) &&
         v8::Script::Compile(context, text).ToLocal(&script) &&
         script->Run(context).ToLocal(&answer) && answer->IsTrue();
}

class DrawingsHere : public mojom::Drawings {
 public:
  explicit DrawingsHere(scoped_refptr<base::SingleThreadTaskRunner> main)
      : main_(std::move(main)) {}

  void Count(CountCallback callback) override {
    std::move(callback).Run(Drawing::All(), Worker::All());
  }

  void Release() override {
    main_->PostTask(FROM_HERE, base::BindOnce([]() {
                      if (auto* isolate = v8::Isolate::TryGetCurrent()) {
                        isolate->LowMemoryNotification();
                      }
                      for (LetGo let_go : {g_canvases_let_go.load(),
                                           g_films_let_go.load()}) {
                        if (let_go) {
                          let_go();
                        }
                      }
                    }));
  }

  void Prove(ProveCallback callback) override {
    main_->PostTaskAndReplyWithResult(FROM_HERE, base::BindOnce(&Works),
                                      std::move(callback));
  }

 private:
  const scoped_refptr<base::SingleThreadTaskRunner> main_;
};

class Hidden : public media::KeySystemInfo {
 public:
  std::string GetBaseKeySystemName() const override { return kHiddenKeys; }
  bool IsSupportedInitDataType(media::EmeInitDataType type) const override {
    return type != media::EmeInitDataType::UNKNOWN;
  }
  media::EmeConfig::Rule GetEncryptionSchemeConfigRule(
      media::EncryptionScheme scheme) const override {
    return media::EmeConfig::SupportedRule();
  }
  media::SupportedCodecs GetSupportedCodecs() const override {
    return media::EME_CODEC_MP4_VIDEO_ALL | media::EME_CODEC_WEBM_VIDEO_ALL;
  }
  media::EmeConfig::Rule GetRobustnessConfigRule(
      const std::string& name,
      media::EmeMediaType type,
      const std::string& wanted,
      const bool* hardware) const override {
    return wanted.empty() ? media::EmeConfig::SupportedRule()
                          : media::EmeConfig::UnsupportedRule();
  }
  media::EmeConfig::Rule GetPersistentLicenseSessionSupport() const override {
    return media::EmeConfig::UnsupportedRule();
  }
  media::EmeFeatureSupport GetPersistentStateSupport() const override {
    return media::EmeFeatureSupport::NOT_SUPPORTED;
  }
  media::EmeFeatureSupport GetDistinctiveIdentifierSupport() const override {
    return media::EmeFeatureSupport::NOT_SUPPORTED;
  }
};

class Known : public content::RenderFrameObserver {
 public:
  explicit Known(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame) {}

 private:
  void OnDestruct() override { delete this; }

  void DidCreateScriptContext(v8::Local<v8::Context> context,
                              int32_t world) override {
    if (world != content::ISOLATED_WORLD_ID_GLOBAL) {
      return;
    }
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    v8::HandleScope handles(isolate);
    v8::Context::Scope scope(context);
    LoadTimesBindings::Install(context);
    gin::Dictionary installs = gin::Dictionary::CreateEmpty(isolate);
    installs.Set("DISABLED", std::string("disabled"));
    installs.Set("INSTALLED", std::string("installed"));
    installs.Set("NOT_INSTALLED", std::string("not_installed"));
    gin::Dictionary runs = gin::Dictionary::CreateEmpty(isolate);
    runs.Set("CANNOT_RUN", std::string("cannot_run"));
    runs.Set("READY_TO_RUN", std::string("ready_to_run"));
    runs.Set("RUNNING", std::string("running"));
    gin::Dictionary app(
        isolate, content::GetOrCreateObject(
                     isolate, context,
                     content::GetOrCreateChromeObject(isolate, context),
                     "app"));
    app.Set("isInstalled", false);
    app.Set("InstallState", installs);
    app.Set("RunningState", runs);
    Add(context, app, "getDetails",
        [](const v8::FunctionCallbackInfo<v8::Value>& info) {
          info.GetReturnValue().SetNull();
        });
    Add(context, app, "getIsInstalled",
        [](const v8::FunctionCallbackInfo<v8::Value>& info) {
          info.GetReturnValue().Set(false);
        });
    Add(context, app, "installState",
        [](const v8::FunctionCallbackInfo<v8::Value>& info) {
          v8::Isolate* isolate = info.GetIsolate();
          v8::Local<v8::Context> context = isolate->GetCurrentContext();
          if (info.Length() && info[0]->IsFunction()) {
            v8::Local<v8::Value> state =
                gin::StringToV8(isolate, "not_installed");
            std::ignore = info[0].As<v8::Function>()->Call(
                context, v8::Undefined(isolate), 1, &state);
          }
        });
    Add(context, app, "runningState",
        [](const v8::FunctionCallbackInfo<v8::Value>& info) {
          info.GetReturnValue().Set(
              gin::StringToV8(info.GetIsolate(), "cannot_run"));
        });
  }

  static void Add(v8::Local<v8::Context> context,
                  gin::Dictionary& to,
                  const std::string& name,
                  v8::FunctionCallback call) {
    v8::Local<v8::Function> made;
    if (v8::Function::New(context, call, v8::Local<v8::Value>(), 0,
                          v8::ConstructorBehavior::kThrow)
            .ToLocal(&made)) {
      made->SetName(gin::StringToV8(v8::Isolate::GetCurrent(), name));
      to.Set(name, made);
    }
  }
};

constexpr int kFreeWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 4;
constexpr base::TimeDelta kLook = base::Milliseconds(16);
constexpr base::TimeDelta kLongestHold = base::Milliseconds(160);
constexpr int kLooks = 28;
constexpr base::TimeDelta kCalm = base::Seconds(1);
constexpr base::TimeDelta kLongestWatch = base::Milliseconds(2500);

constexpr char kWatch[] = R"js((() => {
  const all = globalThis, much = 60;
  const count = list => {
    for (const one of list) {
      if (one.type == 'characterData' && one.target.length > 20) {
        all.newWords += one.target.length;
      }
      for (const node of one.addedNodes) {
        if (all.newWords >= much) return;
        all.newWords += (node.textContent || '').length;
      }
    }
  };
  const stop = () => {
    all.newEye?.disconnect();
    all.newEye = null;
  };
  const start = () => {
    stop();
    all.newWords = 0;
    all.newEye = new MutationObserver(count);
    all.newEye.observe(document,
                       {childList: true, characterData: true, subtree: true});
  };
  if (WHAT) {
    stop();
    if (WHAT == 1) start();
    return 0;
  }
  if (document.activeViewTransition) return 1;
  if (!all.newEye) start();
  count(all.newEye.takeRecords());
  if (all.newWords < much) return 0;
  stop();
  return 2;
})())js";

class InPlace : public content::RenderFrameObserver,
                public content::RenderFrameObserverTracker<InPlace>,
                public blink::WebLocalFrameObserver {
 public:
  explicit InPlace(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<InPlace>(frame),
        blink::WebLocalFrameObserver(frame->GetWebFrame()) {}

  void Start() { next_ = true; }

  void Press() {
    if (on_) {
      Ask(kPressed);
      over_.Start(FROM_HERE, kLongestWatch,
                  base::BindOnce(&InPlace::Over, base::Unretained(this)));
    }
  }

  void Hold() {
    if (blink::WebFrameWidget* widget =
            render_frame()->GetWebFrame()->FrameWidget()) {
      last_ = base::TimeTicks::Now();
      if (widget->Hold(kLongestHold)) {
        held_at_ = last_;
      }
    }
  }

  void LetGo() {
    blink::WebFrameWidget* widget =
        render_frame()->GetWebFrame()->FrameWidget();
    if (widget && base::TimeTicks::Now() - std::exchange(held_at_, {}) <
                      kLongestHold) {
      widget->Hold(base::TimeDelta());
    }
  }

 private:
  void OnDestruct() override { delete this; }
  void OnFrameDetached() override {
    again_.Stop();
    over_.Stop();
  }

  void DidCreateNewDocument() override {
    on_ = std::exchange(next_, false);
  }

  void DidCommitProvisionalLoad(ui::PageTransition transition) override {
    at_ = render_frame()->GetWebFrame()->GetDocument().Url();
  }

  void DidFinishSameDocumentNavigation() override {
    if (!on_) {
      return;
    }
    blink::WebLocalFrame* web = render_frame()->GetWebFrame();
    const GURL now = web->GetDocument().Url();
    const GURL before = std::exchange(at_, now);
    if (web->GetDocumentLoader()->ReplacesCurrentHistoryItem() ||
        now.EqualsIgnoringRef(before)) {
      return;
    }
    weak_.InvalidateWeakPtrs();
    left_ = kLooks;
    if (!Look() && web->HasTransientUserActivation() &&
        base::TimeTicks::Now() - last_ > kCalm) {
      Hold();
    }
  }

  void DidSetPageLifecycleState(blink::BFCacheStateChange change) override {
    if (change == blink::BFCacheStateChange::kStoredToBFCache) {
      again_.Stop();
      over_.Stop();
      weak_.InvalidateWeakPtrs();
    }
  }

  void DidObserveSoftNavigation(
      blink::SoftNavigationMetricsForReporting metrics) override {
    Tell();
  }

  void Tell() {
    blink::WebFrameWidget* widget =
        render_frame()->GetWebFrame()->FrameWidget();
    if (on_ && widget) {
      widget->NotifyPresentationTime(
          base::BindOnce(&InPlace::Shown, weak_.GetWeakPtr()));
      widget->Show();
    }
  }

  void Shown(const viz::FrameTimingDetails& details) {
    if (render_frame()) {
      Browser().Drawn();
    }
  }

  mojom::Arrivals& Browser() {
    if (!browser_) {
      render_frame()->GetRemoteAssociatedInterfaces()->GetInterface(&browser_);
    }
    return *browser_.get();
  }

  enum What { kAsk, kPressed, kOver };

  int Ask(What what) {
    blink::WebLocalFrame* web = render_frame()->GetWebFrame();
    std::string script(kWatch);
    base::ReplaceSubstringsAfterOffset(&script, 0, "WHAT",
                                       base::NumberToString(what));
    v8::HandleScope scope(web->GetAgentGroupScheduler()->Isolate());
    v8::Local<v8::Value> said = web->ExecuteScriptInIsolatedWorldAndReturnValue(
        kFreeWorld, blink::WebScriptSource(blink::WebString::FromUtf8(script)),
        blink::BackForwardCacheAware::kAllow);
    return !said.IsEmpty() && said->IsInt32() ? said.As<v8::Int32>()->Value()
                                              : 0;
  }

  bool Look() {
    const int said = Ask(kAsk);
    over_.Start(FROM_HERE, kLongestWatch,
                base::BindOnce(&InPlace::Over, base::Unretained(this)));
    if (said == 1) {
      again_.Stop();
      Browser().MovesItself();
      return true;
    }
    if (said == 2) {
      again_.Stop();
      Tell();
    } else if (--left_ > 0) {
      again_.Start(FROM_HERE, kLook,
                   base::BindOnce(&InPlace::LookAgain, base::Unretained(this)));
    }
    return false;
  }

  void LookAgain() { Look(); }

  void Over() { Ask(kOver); }

  bool next_ = false;
  bool on_ = false;
  GURL at_;
  base::TimeTicks held_at_;
  base::TimeTicks last_;
  int left_ = 0;
  base::OneShotTimer again_;
  base::OneShotTimer over_;
  mojo::AssociatedRemote<mojom::Arrivals> browser_;
  base::WeakPtrFactory<InPlace> weak_{this};
};

constexpr base::TimeDelta kSoon = base::Milliseconds(200);

class Suggestions : public content::RenderFrameObserver,
                    public blink::WebAutofillClient {
 public:
  explicit Suggestions(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame) {
    frame->GetWebFrame()->SetAutofillClient(this);
  }

 private:
  void OnDestruct() override { delete this; }

  void DidDispatchDOMContentLoadedEvent() override { Look(); }
  void DidHandleOnloadEvents() override { Look(); }

  void DidChangeFormRelatedElementDynamically(
      blink::WebFormRelatedChangeType change,
      std::optional<blink::mojom::FormControlType> type,
      base::FunctionRef<blink::WebElement()> element) override {
    if (!looking_.IsRunning()) {
      looking_.Start(FROM_HERE, kSoon,
                     base::BindOnce(&Suggestions::Look, base::Unretained(this)));
    }
  }

  void DidReceiveLeftMouseDownOrGestureTapInNode(
      const blink::WebNode& node) override {
    NotePress(render_frame(), node);
    if (InPlace* place = InPlace::Get(render_frame())) {
      place->Press();
    }
    if (!node.IsNull() && node.IsElementNode() &&
        node.To<blink::WebElement>().IsEditable()) {
      AddonRenderer::Stir(render_frame(), true);
    }
  }

  void ContentEditableDidChange(const blink::WebElement& element) override {
    NoteEdit(render_frame(), element);
  }

  void Look() { AddonRenderer::Stir(render_frame(), false); }

  void OpenTextDataListChooser(const blink::WebInputElement& input) override {
    Offer(input);
  }

  void DataListOptionsChanged(const blink::WebInputElement& input) override {
    if (input_ == input) {
      Offer(input);
    }
  }

  void TextFieldValueChanged(
      const blink::WebFormControlElement& element) override {
    blink::WebInputElement input = element.DynamicTo<blink::WebInputElement>();
    if (!input.IsNull() && !filling_ &&
        (input_ == input || !input.GetAttribute("list").IsEmpty())) {
      Offer(input);
    }
  }

  void TextFieldDidEndEditing(const blink::WebInputElement& input) override {
    Close();
  }

  void Offer(const blink::WebInputElement& input) {
    blink::WebFrameWidget* widget =
        render_frame()->GetWebFrame()->LocalRoot()->FrameWidget();
    std::vector<mojom::ChoicePtr> choices;
    for (const blink::WebOptionElement& one :
         input.FilteredDataListOptions()) {
      choices.push_back(
          mojom::Choice::New(one.Value().Utf8(), one.Label().Utf8()));
    }
    if (choices.empty() || !widget) {
      Close();
      return;
    }
    if (!fields_) {
      render_frame()->GetBrowserInterfaceBroker().GetInterface(
          fields_.BindNewPipeAndPassReceiver());
    }
    input_ = input;
    fields_->Offer(widget->BlinkSpaceToEnclosedDIPs(input.BoundsInWidget()),
                   std::move(choices),
                   base::BindOnce(&Suggestions::Fill, weak_.GetWeakPtr()));
  }

  void Fill(const std::optional<std::string>& value) {
    if (value && !input_.IsNull()) {
      filling_ = true;
      input_.SetValue(blink::WebString::FromUtf8(*value), true);
      filling_ = false;
      input_.Reset();
    }
  }

  void Close() {
    if (!input_.IsNull()) {
      input_.Reset();
      fields_->Withdraw();
    }
  }

  bool filling_ = false;
  blink::WebInputElement input_;
  mojo::Remote<mojom::Fields> fields_;
  base::OneShotTimer looking_;
  base::WeakPtrFactory<Suggestions> weak_{this};
};

void Wants(const blink::WebString& name) {
  static base::NoDestructor<std::set<blink::DocumentToken>> told;
  const std::string wanted = name.Utf8();
  blink::WebLocalFrame* page = blink::WebLocalFrame::FrameForCurrentContext();
  if (!page || wanted == "org.w3.clearkey" || wanted == kHiddenKeys) {
    return;
  }
  if (told->size() > kMostTold) {
    told->clear();
  }
  content::RenderFrame* frame = content::RenderFrame::FromWebFrame(page);
  if (frame && told->insert(page->GetDocument().Token()).second) {
    mojo::Remote<mojom::Refusals> refusals;
    frame->GetBrowserInterfaceBroker().GetInterface(
        refusals.BindNewPipeAndPassReceiver());
    refusals->Refused();
  }
}

std::atomic<int>& Early() {
  static std::atomic<int> count = 0;
  return count;
}

class Quiet : public blink::URLLoaderThrottle {
 public:
  explicit Quiet(const blink::LocalFrameToken& frame)
      : frame_(frame),
        main_(base::SingleThreadTaskRunner::GetMainThreadDefault()) {}

  void WillStartRequest(network::ResourceRequest* request,
                        bool* defer) override {
    if (request->load_flags & net::LOAD_IGNORE_LIMITS) {
      delegate_->CancelWithError(net::ERR_ABORTED, "early");
      return;
    }
    *defer = true;
    main_->PostTask(
        FROM_HERE,
        base::BindOnce(&Quiet::Wait, frame_,
                       base::BindPostTaskToCurrentDefault(base::BindOnce(
                           &Quiet::Go, weak_.GetWeakPtr()))));
  }

  void DetachFromCurrentSequence() override {}

  const char* NameForLoggingWillStartRequest() override { return "Quiet"; }

 private:
  static void Wait(const blink::LocalFrameToken& token, base::OnceClosure go) {
    blink::WebLocalFrame* frame = blink::WebLocalFrame::FromFrameToken(token);
    if (frame && frame->GetDocument().IsPrerendering()) {
      frame->GetDocument().AddPostPrerenderingActivationStep(std::move(go));
    } else {
      std::move(go).Run();
    }
  }

  void Go() { delegate_->Resume(); }

  const blink::LocalFrameToken frame_;
  const scoped_refptr<base::SingleThreadTaskRunner> main_;
  base::WeakPtrFactory<Quiet> weak_{this};
};

class Quiets : public blink::URLLoaderThrottleProvider {
 public:
  std::unique_ptr<blink::URLLoaderThrottleProvider> Clone() override {
    return std::make_unique<Quiets>();
  }

  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> CreateThrottles(
      base::optional_ref<const blink::LocalFrameToken> frame,
      const network::ResourceRequest& request) override {
    std::vector<std::unique_ptr<blink::URLLoaderThrottle>> all;
    if (Early() && frame.has_value() &&
        !net::HttpUtil::IsMethodSafe(request.method)) {
      all.push_back(std::make_unique<Quiet>(*frame));
    }
    return all;
  }

  void SetOnline(bool online) override {}
};

std::string Escaped(std::string_view name) {
  std::string out;
  for (size_t at = 0; at < name.size(); ++at) {
    const char one = name[at];
    const bool plain = base::IsAsciiAlpha(one) || one == '_' ||
                       static_cast<unsigned char>(one) >= 0x80 ||
                       (at && (base::IsAsciiDigit(one) || one == '-'));
    if (plain) {
      out += one;
    } else {
      out += base::StringPrintf("\\%x ", static_cast<unsigned char>(one));
    }
  }
  return out;
}


constexpr char kFreeStyle[] =
    ":not(input,textarea,button,[role=button],[contenteditable])"
    "{user-select:text!important;-webkit-user-select:text!important}";

constexpr char kFree[] = R"js((() => {
const editor = e => {
  const t = e.composedPath()[0];
  return t && (t.isContentEditable || t.localName == 'input' ||
               t.localName == 'textarea');
};
const hush = e => {
  if (e.isTrusted && (e.type == 'paste' || !editor(e))) {
    e.stopImmediatePropagation();
  }
};
for (const type of ['contextmenu', 'selectstart', 'copy', 'cut', 'paste',
                    'beforecopy', 'beforecut', 'beforepaste', 'dragstart']) {
  addEventListener(type, hush, true);
}
addEventListener('keydown', e => {
  if ((e.metaKey || e.ctrlKey) && /^[acvxpsu]$/i.test(e.key)) hush(e);
}, true);
addEventListener('mousedown', e => {
  if (e.button == 2) hush(e);
}, true);
})())js";

class Edits : public content::RenderFrameObserver,
              public content::RenderFrameObserverTracker<Edits>,
              public mojom::Edits {
 public:
  explicit Edits(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<Edits>(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Edits>(
        base::BindRepeating(&Edits::Bind, base::Unretained(this)));
  }

  ~Edits() override { Leave(); }

  void Start() {
    if (free_) {
      render_frame()->GetWebFrame()->ExecuteScriptInIsolatedWorld(
          kFreeWorld, blink::WebScriptSource(blink::WebString::FromUtf8(kFree)),
          blink::BackForwardCacheAware::kAllow);
    }
  }

 private:
  void Bind(mojo::PendingAssociatedReceiver<mojom::Edits> receiver) {
    receivers_.Add(this, std::move(receiver));
  }

  void OnDestruct() override { delete this; }

  void Leave() {
    if (std::exchange(early_, false)) {
      --Early();
    }
  }

  void DidCreateNewDocument() override {
    style_ = std::exchange(next_, std::string());
    free_ = std::exchange(next_free_, false);
    key_.reset();
    Leave();
    blink::WebDocument page = render_frame()->GetWebFrame()->GetDocument();
    if (page.IsPrerendering()) {
      early_ = true;
      ++Early();
      page.AddPostPrerenderingActivationStep(
          base::BindOnce(&Edits::Leave, weak_.GetWeakPtr()));
    }
  }

  void DidCreateDocumentElement() override {
    if (!style_.empty()) {
      Put();
    }
    if (free_) {
      blink::WebLocalFrame* web = render_frame()->GetWebFrame();
      web->GetDocument().InsertStyleSheet(
          blink::WebString::FromUtf8(kFreeStyle), nullptr,
          blink::WebCssOrigin::kUser);
    }
  }

  void Allow(bool free, bool fonts, bool site) override {
    next_free_ = free;
#if BUILDFLAG(IS_MAC)
    if (site) {
      blink::ShowOwnFonts(fonts);
    }
#endif
  }

  void Holds() override {
    if (InPlace* place = InPlace::Get(render_frame())) {
      place->Start();
    }
  }

  void Still(bool on) override {
    blink::HoldStill(render_frame()->GetWebFrame(), on);
  }

  void Hold(bool on) override {
    InPlace* place = InPlace::Get(render_frame());
    if (place && on) {
      place->Hold();
    } else if (place) {
      place->LetGo();
    }
  }

  void Put() {
    blink::WebDocument page = render_frame()->GetWebFrame()->GetDocument();
    if (key_) {
      page.RemoveInsertedStyleSheet(*key_, blink::WebCssOrigin::kUser);
      key_.reset();
    }
    if (!style_.empty()) {
      key_ = page.InsertStyleSheet(blink::WebString::FromUtf8(style_), nullptr,
                                   blink::WebCssOrigin::kUser);
    }
  }

  void Wear(const std::string& style, bool now) override {
    if (!now) {
      next_ = style;
    } else if (style != style_) {
      style_ = style;
      Put();
    }
  }

  void At(const gfx::PointF& point, AtCallback done) override {
    blink::WebFrameWidget* widget =
        render_frame()->GetWebFrame()->LocalRoot()->FrameWidget();
    blink::WebElement one =
        widget ? widget->HitTestResultAt(widget->DIPsToBlinkSpace(point))
                     .GetElement()
               : blink::WebElement();
    while (!one.IsNull() && !one.OwnerShadowHost().IsNull()) {
      one = one.OwnerShadowHost();
    }
    if (one.IsNull()) {
      std::move(done).Run(std::string());
      return;
    }
    base::DictValue found = Described(one, widget);
    const std::string alike = Alike(one);
    found.Set("alike", alike);
    found.Set("count", static_cast<int>(
                           one.GetDocument()
                               .QuerySelectorAll(blink::WebString::FromUtf8(alike))
                               .size()));
    found.Set("words", one.TextContentAbridged(80).Utf8());
    base::ListValue larger;
    for (blink::WebNode up = one.ParentNode();
         !up.IsNull() && up.IsElementNode() && larger.size() < 8;
         up = up.ParentNode()) {
      const blink::WebElement parent = up.To<blink::WebElement>();
      if (parent.HasHTMLTagName("body") || parent.HasHTMLTagName("html")) {
        break;
      }
      larger.Append(Described(parent, widget));
    }
    found.Set("larger", std::move(larger));
    std::move(done).Run(base::WriteJson(found).value_or(std::string()));
  }

  static base::DictValue Described(const blink::WebElement& one,
                                   blink::WebFrameWidget* widget) {
    const gfx::Rect box =
        widget->BlinkSpaceToEnclosedDIPs(one.BoundsInWidget());
    return base::DictValue()
        .Set("tag", base::ToLowerASCII(one.TagName().Utf8()))
        .Set("only", Only(one))
        .Set("x", static_cast<double>(box.x()))
        .Set("y", static_cast<double>(box.y()))
        .Set("width", box.width())
        .Set("height", box.height());
  }

  static bool IsOnly(const blink::WebElement& one, const std::string& how) {
    const std::vector<blink::WebElement> all =
        one.GetDocument().QuerySelectorAll(blink::WebString::FromUtf8(how));
    return all.size() == 1 && all[0] == one;
  }

  static std::string Alike(const blink::WebElement& one) {
    std::string how = Escaped(base::ToLowerASCII(one.TagName().Utf8()));
    for (const std::string& name : base::SplitString(
             one.GetAttribute("class").Utf8(), base::kWhitespaceASCII,
             base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      how += "." + Escaped(name);
    }
    return how;
  }

  static std::string Only(const blink::WebElement& one) {
    std::string path;
    for (blink::WebNode at = one; !at.IsNull() && at.IsElementNode();
         at = at.ParentNode()) {
      const blink::WebElement each = at.To<blink::WebElement>();
      const std::string id = each.GetIdAttribute().Utf8();
      if (!id.empty() && std::ranges::none_of(id, base::IsAsciiDigit<char>)) {
        const std::string how = "#" + Escaped(id) + path;
        if (IsOnly(one, how)) {
          return how;
        }
      }
      if (path.empty() && IsOnly(one, Alike(each))) {
        return Alike(each);
      }
      int nth = 1;
      for (blink::WebNode before = at.PreviousSibling(); !before.IsNull();
           before = before.PreviousSibling()) {
        nth += before.IsElementNode() &&
               before.To<blink::WebElement>().TagName() == each.TagName();
      }
      path = " > " + Escaped(base::ToLowerASCII(each.TagName().Utf8())) +
             base::StringPrintf(":nth-of-type(%d)", nth) + path;
    }
    return path.empty() ? std::string() : path.substr(3);
  }

  std::string style_;
  std::string next_;
  bool free_ = false;
  bool next_free_ = false;
  std::optional<blink::WebStyleSheetKey> key_;
  bool early_ = false;
  mojo::AssociatedReceiverSet<mojom::Edits> receivers_;
  base::WeakPtrFactory<Edits> weak_{this};
};

class Unseen : public blink::WebViewObserver {
 public:
  Unseen(content::RenderFrame* frame,
         blink::WebView* view,
         base::OnceClosure load)
      : blink::WebViewObserver(view), load_(std::move(load)) {
    frame->GetBrowserInterfaceBroker().GetInterface(
        heard_.BindNewPipeAndPassReceiver());
    heard_->GetHasPlayedBefore(
        base::BindOnce(&Unseen::Heard, weak_.GetWeakPtr()));
  }

  void OnPageVisibilityChanged(
      content::PageVisibilityState state) override {
    if (state == content::PageVisibilityState::kVisible) {
      Load();
    }
  }

  void OnDestruct() override { delete this; }

 private:
  void Heard(bool before) {
    if (before) {
      Load();
    }
  }

  void Load() {
    base::OnceClosure load = std::move(load_);
    delete this;
    std::move(load).Run();
  }

  mojo::Remote<media::mojom::MediaPlayerObserverClient> heard_;
  base::OnceClosure load_;
  base::WeakPtrFactory<Unseen> weak_{this};
};

class Renderer : public AddonRenderer,
                 public service_manager::LocalInterfaceProvider {
 public:
  void RenderThreadStarted() override {
#if BUILDFLAG(IS_MAC)
    base::ThreadPool::PostTask(FROM_HERE, {base::TaskPriority::USER_VISIBLE},
                               base::BindOnce(&WarmFonts));
#endif
    spelling_ = std::make_unique<SpellCheck>(this);
    StartAddons();
    blink::WebCustomElement::AddEmbedderCustomElementName(
        blink::WebString::FromAscii("controlledframe"));
    blink::g_wanted_keys = &Wants;
    StartPicks();
    StartWays();
    if (blink::RestsOn()) {
      blink::StartRests();
    }
  }

  void RunScriptsAtDocumentStart(content::RenderFrame* frame) override {
    if (Edits* edits = Edits::Get(frame)) {
      edits->Start();
    }
    AddonRenderer::RunScriptsAtDocumentStart(frame);
  }

  void RunScriptsAtDocumentEnd(content::RenderFrame* frame) override {
    DrawCopies(frame);
    AddonRenderer::RunScriptsAtDocumentEnd(frame);
  }

  bool DeferMediaLoad(content::RenderFrame* frame,
                      bool played,
                      base::OnceClosure load) override {
    blink::WebLocalFrame* web = frame->GetWebFrame();
    if (played ||
        web->View()->GetVisibilityState() ==
            content::PageVisibilityState::kVisible ||
        web->GetDocument().HasDocumentPictureInPictureWindow()) {
      std::move(load).Run();
      return false;
    }
    new Unseen(frame, web->View(), std::move(load));
    return true;
  }

  void RenderFrameCreated(content::RenderFrame* frame) override {
    AddFrame(frame);
    new SpellCheckProvider(frame, spelling_.get());
    new Suggestions(frame);
    new Known(frame);
    new Edits(frame);
    if (frame->IsMainFrame()) {
      new InPlace(frame);
    }
    AddCopies(frame);
    AddPeek(frame);
    AddRest(frame);
    new printing::PrintRenderFrameHelper(frame,
                                         std::make_unique<PrintDelegate>());
  }

  std::unique_ptr<blink::URLLoaderThrottleProvider>
  CreateURLLoaderThrottleProvider(
      blink::URLLoaderThrottleProviderType type) override {
    return std::make_unique<Quiets>();
  }

  std::unique_ptr<blink::WebPrescientNetworking> CreatePrescientNetworking(
      content::RenderFrame* frame) override {
    return std::make_unique<network_hints::WebPrescientNetworkingImpl>(frame);
  }

  void ExposeInterfacesToBrowser(mojo::BinderMap* binders) override {
    binders->Add<visitedlink::mojom::VisitedLinkNotificationSink>(
        visited_.GetBindCallback(),
        base::SingleThreadTaskRunner::GetCurrentDefault());
    binders->Add<mojom::Drawings>(
        base::BindRepeating(
            [](scoped_refptr<base::SingleThreadTaskRunner> main,
               mojo::PendingReceiver<mojom::Drawings> receiver) {
              mojo::MakeSelfOwnedReceiver(
                  std::make_unique<DrawingsHere>(std::move(main)),
                  std::move(receiver));
            },
            base::SingleThreadTaskRunner::GetCurrentDefault()),
        base::ThreadPool::CreateSequencedTaskRunner({}));
  }

  uint64_t VisitedLinkHash(std::string_view url) override {
    return visited_.ComputeURLFingerprint(url);
  }

  uint64_t PartitionedVisitedLinkFingerprint(
      std::string_view url,
      const net::SchemefulSite& site,
      const url::Origin& frame) override {
    return visited_.ComputePartitionedFingerprint(url, site, frame);
  }

  bool IsLinkVisited(uint64_t link) override {
    return visited_.IsVisited(link);
  }

  void AddOrUpdateVisitedLinkSalt(const url::Origin& origin,
                                  uint64_t salt) override {
    visited_.AddOrUpdateSalt(origin, salt);
  }

  std::unique_ptr<media::KeySystemSupportRegistration> GetSupportedKeySystems(
      content::RenderFrame* frame,
      media::GetSupportedKeySystemsCB callback) override {
    media::KeySystemInfos systems;
    systems.push_back(std::make_unique<Hidden>());
    callback.Run(std::move(systems), {});
    return nullptr;
  }

  void GetInterface(const std::string& name,
                    mojo::ScopedMessagePipeHandle handle) override {}

 private:
  std::unique_ptr<SpellCheck> spelling_;
  visitedlink::VisitedLinkReader visited_;
};

auto RunCompositor(
    mojo::PendingReceiver<printing::mojom::PrintCompositor> receiver) {
  return std::make_unique<printing::PrintCompositorImpl>(
      std::move(receiver), true,
      content::UtilityThread::Get()->GetIOTaskRunner());
}

class Utility : public content::ContentUtilityClient {
 public:
  void RegisterMainThreadServices(mojo::ServiceFactory& services) override {
    services.Add(+[](mojo::PendingReceiver<mirroring::mojom::MirroringService>
                         receiver) {
      return std::make_unique<mirroring::MirroringService>(
          std::move(receiver),
          content::UtilityThread::Get()->GetIOTaskRunner());
    });
    services.Add(RunCompositor);
  }
};

}

std::unique_ptr<content::ContentRendererClient> MakeRenderer() {
  return std::make_unique<Renderer>();
}

std::unique_ptr<content::ContentUtilityClient> MakeUtility() {
  return std::make_unique<Utility>();
}

}
