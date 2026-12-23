#include "engine/badge.h"

#include <memory>
#include <string>
#include <utility>

#include "base/memory/self_deleting.h"
#include "base/strings/string_number_conversions.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

namespace engine {
namespace {

class Badge final : public content::DocumentService<blink::mojom::BadgeService> {
 public:
  Badge(content::RenderFrameHost& frame,
        mojo::PendingReceiver<blink::mojom::BadgeService> receiver,
        base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Badge() override = default;

  void SetBadge(blink::mojom::BadgeValuePtr value) override {
    Show(value->is_number() ? base::NumberToString(value->get_number()) : "0");
  }

  void ClearBadge() override { Show(std::string()); }

  void Show(std::string text) {
    content::RenderFrameHost* page = render_frame_host().GetMainFrame();
    Tab* tab = Tab::Find(
        Tab::IdOf(content::WebContents::FromRenderFrameHost(page)));
    if (tab && page->IsInPrimaryMainFrame() &&
        page->GetLastCommittedOrigin() == origin()) {
      tab->ShowBadge(std::move(text));
    }
  }
};

class NoBadge : public blink::mojom::BadgeService {
 private:
  void SetBadge(blink::mojom::BadgeValuePtr value) override {}
  void ClearBadge() override {}
};

}

void BindBadge(content::RenderFrameHost* frame,
               mojo::PendingReceiver<blink::mojom::BadgeService> receiver) {
  base::MakeSelfDeleting<Badge>(*frame, std::move(receiver));
}

void IgnoreBadge(mojo::PendingReceiver<blink::mojom::BadgeService> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<NoBadge>(),
                              std::move(receiver));
}

}
