#include "engine/rest_frame.h"

#include <string>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "engine/rest.mojom.h"
#include "engine/rest_inside.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_local_frame_client.h"

namespace engine {
namespace {

class Rests : public content::RenderFrameObserver, public mojom::Rest {
 public:
  explicit Rests(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Rest>(
        base::BindRepeating(&Rests::Bind, base::Unretained(this)));
  }

 private:
  void Bind(mojo::PendingAssociatedReceiver<mojom::Rest> receiver) {
    receiver_.reset();
    receiver_.Bind(std::move(receiver));
  }

  void OnDestruct() override { delete this; }

  void Write(WriteCallback callback) override {
    if (auto* client = render_frame()->GetWebFrame()->Client()) {
      client->NotifyCurrentHistoryItemChanged();
    }
    blink::RestPage(
        render_frame()->GetWebFrame(),
        base::BindOnce(
            [](WriteCallback callback, std::string page, bool spent) {
              base::MappedReadOnlyRegion place;
              if (!page.empty()) {
                place = base::ReadOnlySharedMemoryRegion::Create(page.size());
              }
              if (!place.IsValid()) {
                std::move(callback).Run(base::ReadOnlySharedMemoryRegion(),
                                        spent);
                return;
              }
              base::span<uint8_t>(place.mapping)
                  .first(page.size())
                  .copy_from(base::as_byte_span(page));
              std::move(callback).Run(std::move(place.region), spent);
            },
            std::move(callback)));
  }

  void Wait(WaitCallback callback) override {
    if (blink::CanWake()) {
      blink::WhenWoken(std::move(callback));
    } else {
      std::move(callback).Run(false);
    }
  }

  mojo::AssociatedReceiver<mojom::Rest> receiver_{this};
};

}

void AddRest(content::RenderFrame* frame) {
  if (blink::RestsOn() && frame->IsMainFrame()) {
    new Rests(frame);
  }
}

}
