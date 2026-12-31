#include "engine/listen.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "media/mojo/mojom/speech_recognition_error.mojom.h"
#include "media/mojo/mojom/speech_recognition_result.mojom.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "services/network/public/mojom/permissions_policy/permissions_policy_feature.mojom.h"

namespace engine {
namespace {

using media::mojom::SpeechAudioErrorDetails;
using media::mojom::SpeechRecognitionError;
using media::mojom::SpeechRecognitionErrorCode;

constexpr size_t kLongestLanguage = 100;
constexpr size_t kMost = 16;

class Listening;

std::vector<std::unique_ptr<Listening>>& All() {
  static base::NoDestructor<std::vector<std::unique_ptr<Listening>>> all;
  return *all;
}

class Listening : public media::mojom::SpeechRecognitionSession {
 public:
  explicit Listening(
      media::mojom::StartSpeechRecognitionRequestParamsPtr params)
      : once_(!params->continuous),
        receiver_(this, std::move(params->session_receiver)),
        client_(std::move(params->client)) {}

  EngineRequest request() const { return request_; }

  void Begin(EngineTab tab, const std::string& site, const std::string& detail) {
    receiver_.set_disconnect_handler(
        base::BindOnce(&Listening::Abort, base::Unretained(this)));
    base::WeakPtr<Listening> self = weak_.GetWeakPtr();
    const EngineRequest request =
        Ask(tab, EngineAskListen, site, detail,
            base::BindOnce(&Listening::Answered, self));
    if (self) {
      request_ = request;
    }
  }

  void Hear(std::string_view text, bool final) {
    if (!started_) {
      started_ = true;
      client_->Started();
      client_->AudioStarted();
      client_->SoundStarted();
    }
    if (text.empty()) {
      return;
    }
    auto result = media::mojom::WebSpeechRecognitionResult::New();
    result->is_provisional = !final;
    result->hypotheses.push_back(media::mojom::SpeechRecognitionHypothesis::New(
        base::UTF8ToUTF16(text), final ? 1.0 : 0.5));
    std::vector<media::mojom::WebSpeechRecognitionResultPtr> results;
    results.push_back(std::move(result));
    client_->ResultRetrieved(std::move(results));
    if (final && once_) {
      Update(request_, "stop");
    }
  }

  void Finish(bool well, std::string_view why) {
    if (started_) {
      client_->SoundEnded();
      client_->AudioEnded();
    }
    if (!well) {
      client_->ErrorOccurred(SpeechRecognitionError::New(
          why == "language"  ? SpeechRecognitionErrorCode::kLanguageNotSupported
          : why == "nothing" ? SpeechRecognitionErrorCode::kNoSpeech
          : why == "broken"  ? SpeechRecognitionErrorCode::kAudioCapture
                             : SpeechRecognitionErrorCode::kNotAllowed,
          SpeechAudioErrorDetails::kNone));
    }
    client_->Ended();
  }

 private:
  void Answered(bool yes, const std::string& why) {
    Finish(yes, why);
    Remove();
  }

  void Abort() override {
    client_->Ended();
    Forget(request_);
    Remove();
  }

  void Remove() {
    std::erase_if(All(), [&](const auto& one) { return one.get() == this; });
  }

  void StopCapture() override { Update(request_, "stop"); }

  void UpdateRecognitionContext(
      const media::SpeechRecognitionRecognitionContext& context) override {}

  const bool once_;
  bool started_ = false;
  EngineRequest request_ = 0;
  mojo::Receiver<media::mojom::SpeechRecognitionSession> receiver_;
  mojo::Remote<media::mojom::SpeechRecognitionSessionClient> client_;
  base::WeakPtrFactory<Listening> weak_{this};
};

class Recognizer final
    : public content::DocumentService<media::mojom::SpeechRecognizer> {
 public:
  Recognizer(content::RenderFrameHost& frame,
             mojo::PendingReceiver<media::mojom::SpeechRecognizer> receiver,
             base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Recognizer() override = default;

  void Start(media::mojom::StartSpeechRecognitionRequestParamsPtr params)
      override {
    const EngineTab tab = Tab::IdOf(
        content::WebContents::FromRenderFrameHost(&render_frame_host()));
    const std::string detail =
        Joined({params->language, params->continuous ? "continuous" : "once",
                params->interim_results ? "live" : "final"});
    const bool allowed =
        tab && !params->audio_forwarder && !origin().opaque() &&
        params->language.size() <= kLongestLanguage && All().size() < kMost &&
        render_frame_host().IsActive() &&
        render_frame_host().IsFeatureEnabled(
            network::mojom::PermissionsPolicyFeature::kMicrophone);
    auto session = std::make_unique<Listening>(std::move(params));
    if (!allowed) {
      session->Finish(false, std::string());
      return;
    }
    Listening* raw = session.get();
    All().push_back(std::move(session));
    raw->Begin(tab, origin().Serialize(), detail);
  }
};

class Here : public media::mojom::OnDeviceSpeechRecognition {
 private:
  void Available(const std::vector<std::string>& languages,
                 media::mojom::SpeechRecognitionQuality quality,
                 AvailableCallback callback) override {
    std::move(callback).Run(media::mojom::AvailabilityStatus::kUnavailable);
  }

  void Install(const std::vector<std::string>& languages,
               media::mojom::SpeechRecognitionQuality quality,
               InstallCallback callback) override {
    std::move(callback).Run(false);
  }
};

}

void BindListen(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<media::mojom::SpeechRecognizer> receiver) {
  base::MakeSelfDeleting<Recognizer>(*frame, std::move(receiver));
}

void BindListenHere(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<media::mojom::OnDeviceSpeechRecognition> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<Here>(), std::move(receiver));
}

}

void EngineHear(EngineRequest request, EngineText text, bool final) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  for (const auto& one : engine::All()) {
    if (one->request() == request) {
      one->Hear(engine::View(text), final);
      return;
    }
  }
}
