#include "engine/models.h"

#include <type_traits>
#include <utility>
#include <vector>

#include "base/files/file.h"
#include "base/no_destructor.h"
#include "components/language_detection/content/common/language_detection.mojom.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/on_device_model/public/mojom/download_observer.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_decision_model.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_language_model.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_manager.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_proofreader.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_rewriter.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_semantic_embedder.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_summarizer.mojom.h"
#include "third_party/blink/public/mojom/ai/ai_writer.mojom.h"
#include "third_party/blink/public/mojom/on_device_translation/translation_manager.mojom.h"

namespace engine {
namespace {

using Watcher = mojo::PendingRemote<on_device_model::mojom::DownloadObserver>;

constexpr auto kNone =
    blink::mojom::ModelAvailabilityCheckResult::kUnavailableModelNotEligible;

template <typename Client>
void Refuse(mojo::PendingRemote<Client> client) {
  constexpr auto kError =
      blink::mojom::AIManagerCreateClientError::kUnableToCreateSession;
  mojo::Remote<Client> remote(std::move(client));
  if constexpr (std::is_same_v<
                    Client,
                    blink::mojom::AIManagerCreateSemanticEmbedderClient>) {
    remote->OnError(kError);
  } else {
    remote->OnError(kError, nullptr);
  }
}

class Models : public blink::mojom::AIManager {
 public:
  void Add(mojo::PendingReceiver<blink::mojom::AIManager> receiver) {
    all_.Add(this, std::move(receiver));
  }

 private:
  void CanCreateLanguageModel(blink::mojom::AILanguageModelCreateOptionsPtr options,
                    CanCreateLanguageModelCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateLanguageModel(
      mojo::PendingRemote<blink::mojom::AIManagerCreateLanguageModelClient> client,
      blink::mojom::AILanguageModelCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateSummarizer(blink::mojom::AISummarizerCreateOptionsPtr options,
                    CanCreateSummarizerCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateSummarizer(
      mojo::PendingRemote<blink::mojom::AIManagerCreateSummarizerClient> client,
      blink::mojom::AISummarizerCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateWriter(blink::mojom::AIWriterCreateOptionsPtr options,
                    CanCreateWriterCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateWriter(
      mojo::PendingRemote<blink::mojom::AIManagerCreateWriterClient> client,
      blink::mojom::AIWriterCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateRewriter(blink::mojom::AIRewriterCreateOptionsPtr options,
                    CanCreateRewriterCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateRewriter(
      mojo::PendingRemote<blink::mojom::AIManagerCreateRewriterClient> client,
      blink::mojom::AIRewriterCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateProofreader(blink::mojom::AIProofreaderCreateOptionsPtr options,
                    CanCreateProofreaderCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateProofreader(
      mojo::PendingRemote<blink::mojom::AIManagerCreateProofreaderClient> client,
      blink::mojom::AIProofreaderCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateSemanticEmbedder(blink::mojom::AISemanticEmbedderCreateOptionsPtr options,
                    CanCreateSemanticEmbedderCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateSemanticEmbedder(
      mojo::PendingRemote<blink::mojom::AIManagerCreateSemanticEmbedderClient> client,
      blink::mojom::AISemanticEmbedderCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void CanCreateDecisionModel(blink::mojom::AIDecisionModelCreateOptionsPtr options,
                    CanCreateDecisionModelCallback callback) override {
    std::move(callback).Run(kNone);
  }

  void CreateDecisionModel(
      mojo::PendingRemote<blink::mojom::AIManagerCreateDecisionModelClient> client,
      blink::mojom::AIDecisionModelCreateOptionsPtr options,
      Watcher watcher) override {
    Refuse(std::move(client));
  }

  void GetLanguageModelParams(
      GetLanguageModelParamsCallback callback) override {
    std::move(callback).Run(nullptr);
  }

  void GetSupportedEmbeddingSpaces(
      GetSupportedEmbeddingSpacesCallback callback) override {
    std::move(callback).Run({});
  }

  mojo::ReceiverSet<blink::mojom::AIManager> all_;
};

class Translator : public blink::mojom::TranslationManager {
 public:
  void Add(mojo::PendingReceiver<blink::mojom::TranslationManager> receiver) {
    all_.Add(this, std::move(receiver));
  }

 private:
  void CreateTranslator(
      mojo::PendingRemote<
          blink::mojom::TranslationManagerCreateTranslatorClient> client,
      blink::mojom::TranslatorCreateOptionsPtr options) override {
    mojo::Remote<blink::mojom::TranslationManagerCreateTranslatorClient>(
        std::move(client))
        ->OnResult(blink::mojom::CreateTranslatorResult::NewError(
                       blink::mojom::CreateTranslatorError::kUnsupportedDevice),
                   nullptr, nullptr, std::nullopt);
  }

  void TranslationAvailable(blink::mojom::TranslatorLanguageCodePtr from,
                            blink::mojom::TranslatorLanguageCodePtr to,
                            TranslationAvailableCallback callback) override {
    std::move(callback).Run(
        blink::mojom::CanCreateTranslatorResult::kNoUnsupportedDevice);
  }

  mojo::ReceiverSet<blink::mojom::TranslationManager> all_;
};

class Languages
    : public language_detection::mojom::ContentLanguageDetectionDriver {
 public:
  using Driver = language_detection::mojom::ContentLanguageDetectionDriver;

  void Add(mojo::PendingReceiver<Driver> receiver) {
    all_.Add(this, std::move(receiver));
  }

 private:
  void GetLanguageDetectionModel(
      GetLanguageDetectionModelCallback callback) override {
    std::move(callback).Run(base::File());
  }

  void GetLanguageDetectionModelStatus(
      GetLanguageDetectionModelStatusCallback callback) override {
    std::move(callback).Run(
        language_detection::mojom::LanguageDetectionModelStatus::kNotAvailable);
  }

  mojo::ReceiverSet<Driver> all_;
};

}

void LackModels(mojo::PendingReceiver<blink::mojom::AIManager> receiver) {
  static base::NoDestructor<Models> models;
  models->Add(std::move(receiver));
}

void LackTranslator(
    mojo::PendingReceiver<blink::mojom::TranslationManager> receiver) {
  static base::NoDestructor<Translator> translator;
  translator->Add(std::move(receiver));
}

void LackLanguages(
    mojo::PendingReceiver<
        language_detection::mojom::ContentLanguageDetectionDriver> receiver) {
  static base::NoDestructor<Languages> languages;
  languages->Add(std::move(receiver));
}

}
