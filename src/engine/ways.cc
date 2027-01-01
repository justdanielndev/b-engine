#include "engine/ways.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>
#include <utility>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "engine/addons.h"
#include "engine/host.h"
#include "engine/ways.mojom.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/script_injection_tracker.h"
#include "extensions/common/extension.h"

namespace engine {
namespace {

constexpr size_t kMostWays = 8;
constexpr size_t kLongestPasskey = 2048;
constexpr char kNone[] = "none";
constexpr char kHas[] = "has";
constexpr char kOpens[] = "opens";

class Offered : public content::DocumentUserData<Offered> {
 public:
  std::vector<std::string> ids[2];
  std::string picked;
  std::string skipped;
  std::string last;
  EngineRequest question = 0;
  bool busy = false;
  bool looking = false;
  std::map<std::string, std::string> states;
  base::RepeatingClosure moved;

  ~Offered() override {
    All().erase(this);
    Let(std::string());
  }

  static std::set<Offered*>& All() {
    static base::NoDestructor<std::set<Offered*>> all;
    return *all;
  }

  content::BrowserContext* context() {
    return render_frame_host().GetBrowserContext();
  }

  void Move(const std::string& id, const std::string& state) {
    if (looking && states[id] != kNone && states[id] != state) {
      states[id] = state;
      if (moved) {
        moved.Run();
      }
    }
  }

  void Hold(const std::string& id, base::OnceCallback<void(bool)> go) {
    held_.emplace_back(id, std::move(go));
    Move(id, kOpens);
  }

  void Let(const std::string& id) {
    looking = false;
    states.clear();
    for (auto& [one, go] : std::exchange(held_, {})) {
      std::move(go).Run(!id.empty() && one == id);
    }
  }

 private:
  friend class content::DocumentUserData<Offered>;
  explicit Offered(content::RenderFrameHost* frame)
      : content::DocumentUserData<Offered>(frame) {
    All().insert(this);
  }

  std::vector<std::pair<std::string, base::OnceCallback<void(bool)>>> held_;

  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(Offered);

class Ways final : public content::DocumentService<mojom::Ways> {
 public:
  Ways(content::RenderFrameHost& frame,
       mojo::PendingReceiver<mojom::Ways> receiver,
       base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Ways() override = default;

  Offered* All() {
    return Offered::GetOrCreateForCurrentDocument(&render_frame_host());
  }

  void Here(const std::vector<std::string>& make,
            const std::vector<std::string>& use) override {
    if (make.size() <= kMostWays && use.size() <= kMostWays) {
      All()->ids[0] = use;
      All()->ids[1] = make;
    }
  }

  void Picked(PickedCallback callback) override {
    std::move(callback).Run(std::exchange(All()->picked, std::string()));
  }

  void Look() override { All()->looking = true; }

  void Told(const std::string& id, bool has) override {
    Offered* all = All();
    if (std::ranges::contains(all->ids[0], id)) {
      all->Move(id, has ? kHas : kNone);
    }
  }

  void Drop() override { All()->Let(std::string()); }

  void Over(bool silent,
            const std::string& passkey,
            OverCallback callback) override {
    Offered* all = All();
    if (all->busy && !passkey.empty() && passkey.size() <= kLongestPasskey) {
      TellUsed(all->question, all->last, passkey);
    }
    if (silent) {
      all->skipped = all->last;
    }
    all->busy = false;
    std::move(callback).Run();
  }
};

}

void BindWays(content::RenderFrameHost* frame,
              mojo::PendingReceiver<mojom::Ways> receiver) {
  if (Addons::Serves(frame->GetBrowserContext())) {
    base::MakeSelfDeleting<Ways>(*frame, std::move(receiver));
  }
}

std::vector<Way> WaysOf(content::RenderFrameHost* frame, bool make) {
  std::vector<Way> ways;
  Offered* all = Offered::GetForCurrentDocument(frame);
  if (!all || all->busy || !Addons::Serves(frame->GetBrowserContext())) {
    return ways;
  }
  const std::string skipped = std::exchange(all->skipped, std::string());
  const auto ran = extensions::ScriptInjectionTracker::
      GetExtensionsThatRanContentScriptsInProcess(*frame->GetProcess());
  for (const std::string& id : all->ids[make ? 1 : 0]) {
    const extensions::Extension* addon =
        extensions::ExtensionRegistry::Get(frame->GetBrowserContext())
            ->enabled_extensions()
            .GetByID(id);
    const auto state = all->states.find(id);
    const std::string now =
        make || state == all->states.end() ? std::string() : state->second;
    if (addon && id != skipped && ran.contains(id) && now != kNone) {
      ways.push_back({id, addon->name(), now});
    }
  }
  return ways;
}

bool PickWay(content::RenderFrameHost* frame,
             const std::string& id,
             EngineRequest question) {
  Offered* all = frame ? Offered::GetForCurrentDocument(frame) : nullptr;
  if (!all || all->busy) {
    return false;
  }
  if (const auto state = all->states.find(id);
      state != all->states.end() && state->second == kNone) {
    return false;
  }
  all->question = question;
  all->picked = id;
  all->last = id;
  all->busy = true;
  all->Let(id);
  return true;
}

void WatchWays(content::RenderFrameHost* frame, base::RepeatingClosure moved) {
  Offered::GetOrCreateForCurrentDocument(frame)->moved = std::move(moved);
}

bool HoldWay(content::BrowserContext* context,
             const std::string& id,
             base::OnceCallback<void(bool)> go) {
  for (Offered* all : Offered::All()) {
    const auto state = all->states.find(id);
    if (all->looking && all->context() == context &&
        std::ranges::contains(all->ids[0], id) &&
        (state == all->states.end() || state->second != kNone)) {
      all->Hold(id, std::move(go));
      return true;
    }
  }
  return false;
}

void TellUsed(EngineRequest question,
              const std::string& way,
              const std::string& passkey) {
  const std::string detail =
      base::StrCat({"used", std::string_view("\0", 1), way,
                    std::string_view("\0", 1), passkey});
  Host().updated(question, Text(detail));
}

}
