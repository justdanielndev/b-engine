#ifndef ENGINE_LISTEN_H_
#define ENGINE_LISTEN_H_

#include "media/mojo/mojom/speech_recognizer.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

void BindListen(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<media::mojom::SpeechRecognizer> receiver);
void BindListenHere(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<media::mojom::OnDeviceSpeechRecognition> receiver);

}

#endif
