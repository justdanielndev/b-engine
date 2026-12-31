#include "engine/fields.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/web_contents.h"
#include "engine/addons.h"
#include "engine/host.h"
#include "engine/pane.h"
#include "engine/tab.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr size_t kMostChoices = 500;
constexpr size_t kLongest = 4096;

class Offers final : public content::DocumentService<mojom::Fields> {
 public:
  Offers(content::RenderFrameHost& frame,
         mojo::PendingReceiver<mojom::Fields> receiver,
         base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Offers() override { Forget(request_); }

  void Offer(const gfx::Rect& box,
             std::vector<mojom::ChoicePtr> choices,
             OfferCallback callback) override {
    const EngineTab tab = Tab::IdOf(
        content::WebContents::FromRenderFrameHost(&render_frame_host()));
    content::RenderWidgetHostView* view = render_frame_host().GetView();
    const gfx::Rect seen =
        view ? gfx::IntersectRects(box, gfx::Rect(view->GetViewBounds().size()))
             : gfx::Rect();
    if (!tab || seen.IsEmpty() || choices.empty() ||
        !render_frame_host().IsActive() ||
        content::WebContents::FromRenderFrameHost(&render_frame_host())
                ->GetVisibility() != content::Visibility::VISIBLE) {
      Withdraw();
      std::move(callback).Run(std::nullopt);
      return;
    }
    const gfx::Point at =
        view->TransformPointToRootCoordSpace(seen.origin());
    std::vector<std::string> detail = {
        base::NumberToString(at.x()), base::NumberToString(at.y()),
        base::NumberToString(seen.width()),
        base::NumberToString(seen.height())};
    for (const auto& one : choices) {
      if (detail.size() > 2 * kMostChoices) {
        break;
      }
      if (one->value.size() > kLongest || one->label.size() > kLongest) {
        continue;
      }
      detail.push_back(one->value);
      detail.push_back(one->label);
    }
    if (detail.size() == 4) {
      Withdraw();
      std::move(callback).Run(std::nullopt);
      return;
    }
    if (callback_) {
      std::move(callback_).Run(std::nullopt);
    }
    callback_ = std::move(callback);
    if (request_) {
      Update(request_, Joined(detail));
      return;
    }
    request_ = Ask(tab, EngineAskChoice, origin().Serialize(), Joined(detail),
                   base::BindOnce(&Offers::Answered, weak_.GetWeakPtr()));
  }

  void Woke() override {
    StartPane(render_frame_host().GetOutermostMainFrame());
    for (content::RenderFrameHost* above =
             render_frame_host().GetParentOrOuterDocument();
         above; above = above->GetParentOrOuterDocument()) {
      Addons::Wake(above);
    }
  }

  void Withdraw() override {
    Forget(std::exchange(request_, 0));
    if (callback_) {
      std::move(callback_).Run(std::nullopt);
    }
  }

  void Answered(bool yes, const std::string& text) {
    request_ = 0;
    if (callback_) {
      std::move(callback_).Run(yes ? std::optional<std::string>(text)
                                   : std::nullopt);
    }
  }

  EngineRequest request_ = 0;
  OfferCallback callback_;
  base::WeakPtrFactory<Offers> weak_{this};
};

}

void BindFields(content::RenderFrameHost* frame,
                mojo::PendingReceiver<mojom::Fields> receiver) {
  base::MakeSelfDeleting<Offers>(*frame, std::move(receiver));
}

}
