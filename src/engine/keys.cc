#include "engine/keys.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "url/url_constants.h"

namespace engine {
namespace {

constexpr size_t kMostAsked = 32;
constexpr size_t kLongestId = 512;

class Keys : public content::DocumentService<mojom::Keys> {
 public:
  Keys(content::RenderFrameHost& frame,
       mojo::PendingReceiver<mojom::Keys> receiver,
       base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Keys() override {
    for (EngineRequest request : std::exchange(asked_, {})) {
      Forget(request);
    }
  }

  void Get(const std::vector<uint8_t>& id, GetCallback callback) override {
    const EngineTab tab = Tab::IdOf(
        content::WebContents::FromRenderFrameHost(&render_frame_host()));
    if (!tab || asked_.size() >= kMostAsked || id.size() > kLongestId ||
        origin().scheme() != url::kHttpsScheme) {
      std::move(callback).Run({});
      return;
    }
    auto request = std::make_unique<EngineRequest>(0);
    EngineRequest* number = request.get();
    *number = Expect(
        tab, base::BindOnce(
                 [](base::WeakPtr<Keys> self,
                    std::unique_ptr<EngineRequest> request,
                    GetCallback callback, std::vector<uint8_t> key,
                    std::vector<uint8_t>) {
                   if (self) {
                     self->asked_.erase(*request);
                     std::move(callback).Run(key);
                   }
                 },
                 weak_.GetWeakPtr(), std::move(request),
                 std::move(callback)));
    asked_.insert(*number);
    const std::string site = origin().Serialize();
    Host().unlock(tab, *number, Text(site), Text(base::as_string_view(id)));
  }

  std::set<EngineRequest> asked_;
  base::WeakPtrFactory<Keys> weak_{this};
};

class Lacking : public content::DocumentUserData<Lacking> {
 public:
  ~Lacking() override = default;

 private:
  friend class content::DocumentUserData<Lacking>;

  explicit Lacking(content::RenderFrameHost* frame)
      : content::DocumentUserData<Lacking>(frame) {}

  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(Lacking);

class Refusals : public content::DocumentService<mojom::Refusals> {
 public:
  Refusals(content::RenderFrameHost& frame,
           mojo::PendingReceiver<mojom::Refusals> receiver,
           base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Refusals() override = default;

  void Refused() override {
    Tab* tab = Tab::Find(Tab::IdOf(
        content::WebContents::FromRenderFrameHost(&render_frame_host())));
    content::RenderFrameHost* page =
        render_frame_host().GetOutermostMainFrame();
    if (tab && render_frame_host().IsActive() && !LacksKeys(page)) {
      Lacking::CreateForCurrentDocument(page);
      tab->Changed(EngineMedia);
    }
  }
};

}

void GiveKeys(content::RenderFrameHost* frame,
              mojo::PendingReceiver<mojom::Keys> receiver) {
  base::MakeSelfDeleting<Keys>(*frame, std::move(receiver));
}

bool LacksKeys(content::RenderFrameHost* page) {
  return Lacking::GetForCurrentDocument(page);
}

void BindRefusals(content::RenderFrameHost* frame,
                  mojo::PendingReceiver<mojom::Refusals> receiver) {
  base::MakeSelfDeleting<Refusals>(*frame, std::move(receiver));
}

}
