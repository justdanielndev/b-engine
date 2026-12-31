#include "engine/pick_host.h"

#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/pick.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr size_t kLongest = 16 << 20;
constexpr size_t kLongestOther = 1 << 16;
constexpr size_t kLongestTip = 4096;

class PicksHere;

struct TipNow {
  raw_ptr<PicksHere> from;
  std::string text;
};

std::map<EngineTab, TipNow>& Tips() {
  static base::NoDestructor<std::map<EngineTab, TipNow>> tips;
  return *tips;
}

gfx::Rect Seen(content::RenderFrameHost& frame, gfx::Rect box) {
  content::RenderWidgetHostView* view = frame.GetView();
  box.Intersect(view ? gfx::Rect(view->GetViewBounds().size()) : gfx::Rect());
  return box;
}

std::string Placed(content::RenderFrameHost& frame, const gfx::Rect& box) {
  content::RenderWidgetHostView* view = frame.GetView();
  const gfx::Point at =
      view ? view->TransformPointToRootCoordSpace(box.origin()) : box.origin();
  return Joined({base::NumberToString(at.x()), base::NumberToString(at.y()),
                 base::NumberToString(box.width()),
                 base::NumberToString(box.height())});
}

EngineQuestion QuestionOf(uint32_t kind) {
  return kind == kPickList    ? EngineAskList
         : kind == kPickColor ? EngineAskColor
                              : EngineAskDate;
}

class PicksHere final : public content::DocumentService<mojom::Picks>,
                        public mojom::Picking {
 public:
  PicksHere(content::RenderFrameHost& frame,
            mojo::PendingReceiver<mojom::Picks> receiver,
            base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key),
        tab_(Tab::IdOf(content::WebContents::FromRenderFrameHost(&frame))) {
    All().insert(this);
  }

  static void Leave(EngineTab tab, bool tips) {
    std::vector<base::WeakPtr<PicksHere>> all;
    for (PicksHere* one : All()) {
      if (one->tab_ == tab) {
        all.push_back(one->weak_.GetWeakPtr());
      }
    }
    for (const base::WeakPtr<PicksHere>& one : all) {
      if (one) {
        one->Left();
      }
      if (one && tips) {
        one->DropTip();
      }
    }
  }

 private:
  ~PicksHere() override {
    All().erase(this);
    Forget(request_);
    DropTip();
  }

  void DropTip() {
    if (const auto now = Tips().find(tab_);
        now != Tips().end() && now->second.from == this) {
      Tips().erase(now);
      TellTip();
    }
  }

  void Open(uint32_t kind,
            const gfx::Rect& box,
            const std::string& detail,
            mojo::PendingReceiver<mojom::Picking> picking,
            mojo::PendingRemote<mojom::Picked> picked) override {
    const base::WeakPtr<PicksHere> self = weak_.GetWeakPtr();
    Leave(tab_, false);
    if (!self) {
      return;
    }
    box_ = Seen(render_frame_host(), box);
    if (kind > kPickDate || !tab_ || detail.empty() || box_.IsEmpty() ||
        detail.size() > (kind == kPickList ? kLongest : kLongestOther) ||
        !IsShown()) {
      return;
    }
    picked_.Bind(std::move(picked));
    picking_.Bind(std::move(picking));
    picking_.set_disconnect_handler(
        base::BindOnce(&PicksHere::Left, weak_.GetWeakPtr()));
    const EngineRequest request =
        Ask(tab_, QuestionOf(kind), origin().Serialize(), With(box_, detail),
            base::BindOnce(&PicksHere::Answered, self));
    if (!self) {
      return;
    }
    request_ = request;
    if (kind != kPickList) {
      Heed(request_,
           base::BindRepeating(&PicksHere::Tried, weak_.GetWeakPtr()));
    }
  }

  void Change(const gfx::Rect& box, const std::string& detail) override {
    if (request_ && !detail.empty() && detail.size() <= kLongest) {
      if (const gfx::Rect now = Seen(render_frame_host(), box);
          !now.IsEmpty()) {
        box_ = now;
      }
      Update(request_, With(box_, detail));
    }
  }

  void Tip(const gfx::Rect& box,
           const std::string& text,
           bool from_right) override {
    if (!tab_ || !IsShown()) {
      return;
    }
    const auto now = Tips().find(tab_);
    if (text.empty()) {
      if (now == Tips().end() || now->second.from != this) {
        return;
      }
      Tips().erase(now);
    } else {
      std::string start = text;
      if (start.size() > kLongestTip) {
        base::TruncateUTF8ToByteSize(text, kLongestTip, &start);
      }
      Tips().insert_or_assign(
          tab_, TipNow{this, With(Seen(render_frame_host(), box),
                                  Joined({from_right ? "rtl" : "ltr",
                                               std::move(start)}))});
    }
    TellTip();
  }

  static std::set<PicksHere*>& All() {
    static base::NoDestructor<std::set<PicksHere*>> all;
    return *all;
  }

  void TellTip() {
    if (Tab* tab = Tab::Find(tab_)) {
      tab->Changed(EngineTip);
    }
  }

  std::string With(const gfx::Rect& box, const std::string& detail) {
    return base::StrCat(
        {Placed(render_frame_host(), box), std::string_view("\0", 1), detail});
  }

  void Tried(const std::string& text) {
    if (picked_) {
      picked_->Said(true, false, text);
    }
  }

  void Answered(bool yes, const std::string& text) {
    request_ = 0;
    if (picked_) {
      picked_->Said(yes, true, text);
    }
    picking_.reset();
  }

  void Left() {
    picking_.reset();
    picked_.reset();
    Forget(std::exchange(request_, 0));
  }

  bool IsShown() {
    return render_frame_host().IsActive() &&
           content::WebContents::FromRenderFrameHost(&render_frame_host())
                   ->GetVisibility() == content::Visibility::VISIBLE;
  }

  const EngineTab tab_;
  EngineRequest request_ = 0;
  gfx::Rect box_;
  mojo::Receiver<mojom::Picking> picking_{this};
  mojo::Remote<mojom::Picked> picked_;
  base::WeakPtrFactory<PicksHere> weak_{this};
};

}

void BindPicks(content::RenderFrameHost* frame,
               mojo::PendingReceiver<mojom::Picks> receiver) {
  base::MakeSelfDeleting<PicksHere>(*frame, std::move(receiver));
}

void LeavePicks(content::WebContents* contents) {
  PicksHere::Leave(Tab::IdOf(contents), true);
}

std::string TipOf(content::WebContents* contents) {
  const auto now = Tips().find(Tab::IdOf(contents));
  return now == Tips().end() ? std::string() : now->second.text;
}

}
