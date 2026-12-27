#ifndef ENGINE_MODELS_H_
#define ENGINE_MODELS_H_

#include "components/language_detection/content/common/language_detection.mojom-forward.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/mojom/ai/ai_manager.mojom-forward.h"
#include "third_party/blink/public/mojom/on_device_translation/translation_manager.mojom-forward.h"

namespace engine {

void LackModels(mojo::PendingReceiver<blink::mojom::AIManager> receiver);
void LackTranslator(
    mojo::PendingReceiver<blink::mojom::TranslationManager> receiver);
void LackLanguages(
    mojo::PendingReceiver<
        language_detection::mojom::ContentLanguageDetectionDriver> receiver);

}

#endif
