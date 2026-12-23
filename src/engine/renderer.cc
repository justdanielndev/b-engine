#include "engine/renderer.h"

#include <string>
#include <utility>

#include "components/printing/renderer/print_render_frame_helper.h"
#include "components/services/print_compositor/print_compositor_impl.h"
#include "components/spellcheck/renderer/spellcheck.h"
#include "components/spellcheck/renderer/spellcheck_provider.h"
#include "components/visitedlink/renderer/visitedlink_reader.h"
#include "content/public/renderer/content_renderer_client.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/utility/content_utility_client.h"
#include "content/public/utility/utility_thread.h"
#include "content/public/renderer/render_frame_observer.h"
#include "engine/fields.mojom.h"
#include "engine/hidden.h"
#include "media/base/eme_constants.h"
#include "media/base/key_system_info.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/service_factory.h"
#include "services/service_manager/public/cpp/local_interface_provider.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_autofill_client.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_form_control_element.h"
#include "third_party/blink/public/web/web_frame_widget.h"
#include "third_party/blink/public/web/web_input_element.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_option_element.h"

namespace engine {
namespace {

class PrintDelegate : public printing::PrintRenderFrameHelper::Delegate {
 public:
  blink::WebElement GetPdfElement(blink::WebLocalFrame* frame) override {
    return blink::WebElement();
  }
  bool IsPrintPreviewEnabled() override { return false; }
  bool ShouldGenerateTaggedPDF() override { return false; }
  bool OverridePrint(blink::WebLocalFrame* frame) override { return false; }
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

class Suggestions : public content::RenderFrameObserver,
                    public blink::WebAutofillClient {
 public:
  explicit Suggestions(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame) {
    frame->GetWebFrame()->SetAutofillClient(this);
  }

 private:
  void OnDestruct() override { delete this; }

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
  base::WeakPtrFactory<Suggestions> weak_{this};
};

class Renderer : public content::ContentRendererClient,
                 public service_manager::LocalInterfaceProvider {
 public:
  void RenderThreadStarted() override {
    spelling_ = std::make_unique<SpellCheck>(this);
  }

  void RenderFrameCreated(content::RenderFrame* frame) override {
    new SpellCheckProvider(frame, spelling_.get());
    new Suggestions(frame);
    new printing::PrintRenderFrameHelper(frame,
                                         std::make_unique<PrintDelegate>());
  }

  void ExposeInterfacesToBrowser(mojo::BinderMap* binders) override {
    binders->Add<visitedlink::mojom::VisitedLinkNotificationSink>(
        visited_.GetBindCallback(),
        base::SingleThreadTaskRunner::GetCurrentDefault());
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
