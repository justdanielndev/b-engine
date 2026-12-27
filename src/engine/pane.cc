#include "engine/pane.h"

#include <map>
#include <optional>
#include <set>
#include <utility>

#include "base/containers/flat_map.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/unguessable_token.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/fields.mojom.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr base::TimeDelta kIdle = base::Minutes(1);
constexpr size_t kMostSheet = 2 << 20;
constexpr size_t kMostValue = 10000;
constexpr double kMostShare = 0.6;
constexpr size_t kMostBoxes = 60;
constexpr int kEdge = 24;
constexpr char kEmpty[] =
    "<!doctype html><meta http-equiv=\"Content-Security-Policy\" "
    "content=\"default-src 'none'; frame-src http: https:\"><title></title>"
    "<body>";

std::map<std::string, bool, std::less<>>& Paned() {
  static base::NoDestructor<std::map<std::string, bool, std::less<>>> all;
  return *all;
}

bool Saves() {
  for (const auto& [id, save] : Paned()) {
    if (save) {
      return true;
    }
  }
  return false;
}

void Tell(content::RenderFrameHost* frame,
          base::FunctionRef<void(mojom::Copies*)> what) {
  if (frame && frame->IsRenderFrameLive()) {
    mojo::AssociatedRemote<mojom::Copies> copies;
    frame->GetRemoteAssociatedInterfaces()->GetInterface(&copies);
    if (copies) {
      what(copies.get());
    }
  }
}

class Pane;

void Hide(content::WebContents* pane, content::WebContents* page);

class Ear : public mojom::Sheet {
 public:
  Ear(Pane* pane, content::RenderFrameHost* frame, bool copy)
      : pane_(pane), frame_(frame->GetGlobalId()), copy_(copy) {}

  mojo::PendingAssociatedRemote<mojom::Sheet> Bind() {
    return receiver_.BindNewEndpointAndPassRemote();
  }

 private:
  void Drawn(const std::string& sheet) override;
  void Sent(const std::string& what) override;
  void Filled(const std::string& what) override;
  void Painted(const std::vector<gfx::Rect>& boxes) override;

  const raw_ptr<Pane> pane_;
  const content::GlobalRenderFrameHostId frame_;
  const bool copy_;
  mojo::AssociatedReceiver<mojom::Sheet> receiver_{this};
};

class Pane : public content::WebContentsUserData<Pane>,
             public content::WebContentsObserver,
             public content::WebContentsDelegate {
 public:
  ~Pane() override = default;

  void Leave() {
    started_ = touched_ = false;
    held_.clear();
    parts_.clear();
    Drop();
    ears_.clear();
  }

  void Start() {
    if (!started_ && !IsCovering(web_contents()->GetPrimaryMainFrame())) {
      started_ = true;
      page_ = web_contents()->GetPrimaryMainFrame()->GetWeakDocumentPtr();
      web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
          [this](content::RenderFrameHost* frame) { Watch(frame); });
    }
  }

  content::WebContents* front() { return pane_.get(); }

  void Drawn(content::RenderFrameHost* real, const std::string& text) {
    std::optional<base::Value> value;
    if (text.size() <= kMostSheet && real->IsActive() && !IsCovering(real)) {
      value = base::JSONReader::Read(text, base::JSON_PARSE_RFC);
    }
    if (!value || !value->is_dict()) {
      parts_.erase(real->GetFrameTreeNodeId());
      real->GetParentOrOuterDocument()
          ? Refresh(real->GetParentOrOuterDocument())
          : DropSoon();
      return;
    }
    Part& part = parts_[real->GetFrameTreeNodeId()];
    if (part.page.AsRenderFrameHostIfValid() != real) {
      part.page = real->GetWeakDocumentPtr();
      part.document = ++documents_;
    }
    part.sheet = std::move(*value).TakeDict();
    part.fields = part.sheet.FindInt("fields").value_or(0) > 0;
    part.inner.clear();
    if (const base::ListValue* frames = part.sheet.FindList("frames")) {
      for (const base::Value& each : *frames) {
        const base::DictValue* one = each.GetIfDict();
        const std::string* token = one ? one->FindString("f") : nullptr;
        const std::optional<int> number =
            one ? one->FindInt("n") : std::nullopt;
        content::RenderFrameHost* inner =
            token && number ? Named(real, *token) : nullptr;
        if (inner) {
          part.inner[*number] = inner->GetFrameTreeNodeId();
        }
      }
    }
    Refresh(real);
    if (real->GetParentOrOuterDocument()) {
      Refresh(real->GetParentOrOuterDocument());
    }
    if (!pane_ && HasFields(web_contents()->GetPrimaryMainFrame())) {
      Make();
    }
  }

  void Sent(content::RenderFrameHost* real, const std::string& what) {
    if (what.size() <= kMostSheet) {
      Tell(CopyOf(real), [&what](mojom::Copies* copies) {
        copies->Echo(what);
      });
    }
  }

  void Filled(content::RenderFrameHost* copy, const std::string& what) {
    content::RenderFrameHost* real = Bound(copy);
    std::optional<base::Value> value =
        base::JSONReader::Read(what, base::JSON_PARSE_RFC);
    const base::ListValue* pair = value ? value->GetIfList() : nullptr;
    if (!real || !pair || pair->size() != 2 || !(*pair)[0].is_int() ||
        !(*pair)[1].is_string() ||
        (*pair)[1].GetString().size() > kMostValue) {
      return;
    }
    held_.push_back({real->GetWeakDocumentPtr(), (*pair)[0].GetInt(),
                     (*pair)[1].GetString()});
    if (touched_) {
      Fill();
    }
  }

  void Painted(content::RenderFrameHost* copy,
               const std::vector<gfx::Rect>& boxes) {
    std::vector<gfx::Rect>& own = painted_[copy->GetFrameTreeNodeId()];
    own.clear();
    content::RenderWidgetHostView* view = copy->GetView();
    if (!view || !pane_) {
      return;
    }
    const gfx::Rect whole(pane_->GetSize());
    for (gfx::Rect box : boxes) {
      box.set_origin(view->TransformPointToRootCoordSpace(box.origin()));
      box.Intersect(whole);
      if (!box.IsEmpty() && own.size() < kMostBoxes) {
        own.push_back(box);
      }
    }
    Open();
  }

 private:
  friend class content::WebContentsUserData<Pane>;

  struct Part {
    content::WeakDocumentPtr page;
    int document = 0;
    base::DictValue sheet;
    bool fields = false;
    std::map<int, content::FrameTreeNodeId> inner;
  };

  struct Held {
    content::WeakDocumentPtr page;
    int field;
    std::string value;
  };

  class Copy : public content::WebContentsObserver {
   public:
    Copy(Pane* pane, content::WebContents* contents)
        : content::WebContentsObserver(contents), pane_(pane) {}

   private:
    void ReadyToCommitNavigation(content::NavigationHandle* handle) override {
      if (!handle->IsSameDocument() && !handle->IsErrorPage() &&
          handle->GetURL().SchemeIsHTTPOrHTTPS()) {
        pane_->Begin(handle->GetRenderFrameHost(), handle->GetURL());
      }
    }

    void RenderFrameDeleted(content::RenderFrameHost* frame) override {
      pane_->ears_.erase(frame->GetGlobalId());
      pane_->bound_.erase(frame->GetGlobalId());
      if (pane_->painted_.erase(frame->GetFrameTreeNodeId())) {
        pane_->Open();
      }
    }

    void DidGetUserInteraction(const blink::WebInputEvent& event) override {
      pane_->Touch(event);
    }

    void PrimaryMainFrameRenderProcessGone(
        base::TerminationStatus status) override {
      pane_->DropSoon();
    }

    const raw_ptr<Pane> pane_;
  };

  explicit Pane(content::WebContents* contents)
      : content::WebContentsUserData<Pane>(*contents),
        content::WebContentsObserver(contents) {}

  void Watch(content::RenderFrameHost* frame) {
    if (IsCovering(frame)) {
      return;
    }
    Tell(frame, [this, frame](mojom::Copies* copies) {
      auto ear = std::make_unique<Ear>(this, frame, false);
      copies->Watch(ear->Bind(), Saves());
      ears_[frame->GetGlobalId()] = std::move(ear);
    });
  }

  void Begin(content::RenderFrameHost* copy, const GURL& url) {
    content::RenderFrameHost* real = Meant(copy);
    bound_.erase(copy->GetGlobalId());
    if (!real || !real->GetLastCommittedOrigin().IsSameOriginWith(url)) {
      return;
    }
    const std::string sheet = Sheet(real);
    if (sheet.empty()) {
      return;
    }
    bound_[copy->GetGlobalId()] = real->GetWeakDocumentPtr();
    Tell(copy, [this, copy, &sheet](mojom::Copies* copies) {
      auto ear = std::make_unique<Ear>(this, copy, true);
      copies->Begin(ear->Bind(), sheet);
      ears_[copy->GetGlobalId()] = std::move(ear);
    });
  }

  static content::RenderFrameHost* Named(content::RenderFrameHost* from,
                                         const std::string& name) {
    if (name.size() < 2) {
      return nullptr;
    }
    const std::optional<base::UnguessableToken> token =
        base::UnguessableToken::DeserializeFromString(name.substr(1));
    if (!token) {
      return nullptr;
    }
    const int process = from->GetProcess()->GetDeprecatedID();
    content::RenderFrameHost* found =
        name[0] == 'L'
            ? content::RenderFrameHost::FromFrameToken(
                  content::GlobalRenderFrameHostToken(
                      process, blink::LocalFrameToken(*token)))
            : content::RenderFrameHost::FromPlaceholderToken(
                  process, blink::RemoteFrameToken(*token));
    return found && found->GetParent() == from ? found : nullptr;
  }

  content::RenderFrameHost* Real(content::FrameTreeNodeId node) {
    content::RenderFrameHost* found = nullptr;
    web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [&found, node](content::RenderFrameHost* frame) {
          if (frame->GetFrameTreeNodeId() == node && frame->IsActive()) {
            found = frame;
          }
        });
    return found;
  }

  content::RenderFrameHost* Bound(content::RenderFrameHost* copy) {
    const auto found = bound_.find(copy->GetGlobalId());
    content::RenderFrameHost* real =
        found == bound_.end() ? nullptr
                              : found->second.AsRenderFrameHostIfValid();
    return real && real->IsActive() &&
                   real->GetLastCommittedOrigin().IsSameOriginWith(
                       copy->GetLastCommittedOrigin())
               ? real
               : nullptr;
  }

  content::RenderFrameHost* Meant(content::RenderFrameHost* copy) {
    content::RenderFrameHost* above = copy->GetParent();
    if (!above) {
      return page_.AsRenderFrameHostIfValid();
    }
    content::RenderFrameHost* parent = Bound(above);
    const auto part =
        parent ? parts_.find(parent->GetFrameTreeNodeId()) : parts_.end();
    const std::string& name = copy->GetFrameName();
    int number = 0;
    if (part == parts_.end() || !name.starts_with("part") ||
        !base::StringToInt(name.substr(4), &number)) {
      return nullptr;
    }
    const auto inner = part->second.inner.find(number);
    return inner == part->second.inner.end() ? nullptr : Real(inner->second);
  }

  content::RenderFrameHost* CopyOf(content::RenderFrameHost* real) {
    content::RenderFrameHost* found = nullptr;
    if (pane_) {
      pane_->GetPrimaryMainFrame()->ForEachRenderFrameHost(
          [this, real, &found](content::RenderFrameHost* copy) {
            if (Bound(copy) == real) {
              found = copy;
            }
          });
    }
    return found;
  }

  bool HasFields(content::RenderFrameHost* real) {
    const auto part = parts_.find(real->GetFrameTreeNodeId());
    if (part == parts_.end()) {
      return false;
    }
    if (part->second.fields) {
      return true;
    }
    for (const auto& [number, node] : part->second.inner) {
      content::RenderFrameHost* inner = Real(node);
      if (inner && HasFields(inner)) {
        return true;
      }
    }
    return false;
  }

  std::string Sheet(content::RenderFrameHost* real) {
    const auto part = parts_.find(real->GetFrameTreeNodeId());
    if (part == parts_.end()) {
      return std::string();
    }
    base::DictValue sheet = part->second.sheet.Clone();
    base::ListValue frames;
    if (const base::ListValue* all = part->second.sheet.FindList("frames")) {
      for (const base::Value& each : *all) {
        const base::DictValue* given = each.GetIfDict();
        const auto inner = part->second.inner.find(
            given ? given->FindInt("n").value_or(0) : 0);
        content::RenderFrameHost* frame =
            inner == part->second.inner.end() ? nullptr : Real(inner->second);
        if (frame && HasFields(frame) && !IsCovering(frame) &&
            frame->GetLastCommittedOrigin().IsSameOriginWith(
                frame->GetLastCommittedURL()) &&
            frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
          base::DictValue one = given->Clone();
          one.Set("src", frame->GetLastCommittedURL().spec());
          one.Set("d", parts_[frame->GetFrameTreeNodeId()].document);
          one.Remove("f");
          frames.Append(std::move(one));
        }
      }
    }
    sheet.Set("frames", std::move(frames));
    sheet.Set("path", real->GetLastCommittedURL().spec());
    return base::WriteJson(sheet).value_or(std::string());
  }

  void Refresh(content::RenderFrameHost* real) {
    if (content::RenderFrameHost* copy = CopyOf(real)) {
      Fit();
      Tell(copy, [this, real](mojom::Copies* copies) {
        copies->Show(Sheet(real));
      });
    }
  }

  void Open() {
    std::vector<gfx::Rect> all;
    if (!pane_ || !view_) {
      return;
    }
    const gfx::Size whole = pane_->GetSize();
    double left = kMostShare * whole.width() * whole.height();
    for (const auto& [frame, list] : painted_) {
      for (const gfx::Rect& box : list) {
        const double area = static_cast<double>(box.width() + 2 * kEdge) *
                            (box.height() + 2 * kEdge);
        if (area <= left && all.size() < kMostBoxes) {
          left -= area;
          all.push_back(box);
        }
      }
    }
    view_->Open(all);
  }

  void Make() {
    content::RenderFrameHost* real = page_.AsRenderFrameHostIfValid();
    if (!real || web_contents()->GetVisibility() ==
                     content::Visibility::HIDDEN) {
      return;
    }
    const GURL url = real->GetLastCommittedURL();
    if (!url.SchemeIsHTTPOrHTTPS() || IsCovered(real) || IsCovering(real) ||
        !real->GetLastCommittedOrigin().IsSameOriginWith(url)) {
      return;
    }
    content::BrowserContext* context = web_contents()->GetBrowserContext();
    content::WebContents::CreateParams params(
        context,
        content::SiteInstance::CreateForFixedStoragePartition(
            context, url,
            content::StoragePartitionConfig::Create(context, "pane", "",
                                                    true)));
    pane_ = content::WebContents::Create(params);
    pane_->SetDelegate(this);
    Client::Get()->Dress(context, pane_->GetMutableRendererPrefs());
    copy_ = std::make_unique<Copy>(this, pane_.get());
    Hide(pane_.get(), web_contents());
    Addons::Attach(pane_.get());
    pane_->SetPageBaseBackgroundColor(SK_ColorTRANSPARENT);
    pane_->SetAudioMuted(true);
    view_ = PlacePane(web_contents(), pane_.get());
    Fit();
    pane_->GetController().LoadURLWithParams(
        content::NavigationController::LoadURLParams(url));
  }

  void Fit() {
    if (pane_->GetSize() != web_contents()->GetSize()) {
      pane_->Resize(gfx::Rect(web_contents()->GetSize()));
    }
    const double zoom = content::HostZoomMap::GetZoomLevel(web_contents());
    if (content::HostZoomMap::GetZoomLevel(pane_.get()) != zoom) {
      content::HostZoomMap::SetZoomLevel(pane_.get(), zoom);
    }
  }

  void Touch(const blink::WebInputEvent& event) {
    if (event.GetType() == blink::WebInputEvent::Type::kMouseDown ||
        event.GetType() == blink::WebInputEvent::Type::kTouchStart ||
        event.GetType() == blink::WebInputEvent::Type::kGestureTap) {
      touched_ = true;
      Fill();
    }
  }

  void Fill() {
    if (held_.empty()) {
      return;
    }
    for (Held& one : std::exchange(held_, {})) {
      if (content::RenderFrameHost* real = one.page.AsRenderFrameHostIfValid();
          real && real->IsActive()) {
        Tell(real, [&one](mojom::Copies* copies) {
          copies->Fill(one.field, one.value);
        });
      }
    }
    GiveBack();
  }

  void GiveBack() {
    content::RenderWidgetHostView* view =
        pane_ ? pane_->GetRenderWidgetHostView() : nullptr;
    if (view && view->HasFocus()) {
      web_contents()->Focus();
    }
  }

  void Drop() {
    GiveBack();
    std::erase_if(ears_, [this](const auto& one) {
      content::RenderFrameHost* frame =
          content::RenderFrameHost::FromID(one.first);
      return !frame || content::WebContents::FromRenderFrameHost(frame) ==
                           pane_.get();
    });
    painted_.clear();
    bound_.clear();
    copy_.reset();
    view_.reset();
    pane_.reset();
  }

  void DropSoon() {
    idle_.Start(FROM_HERE, base::TimeDelta(),
                base::BindOnce(&Pane::Drop, base::Unretained(this)));
  }

  void RenderFrameDeleted(content::RenderFrameHost* frame) override {
    ears_.erase(frame->GetGlobalId());
  }

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (!handle->HasCommitted()) {
      return;
    }
    if (handle->IsSameDocument()) {
      if (started_) {
        Refresh(handle->GetRenderFrameHost());
      }
      return;
    }
    if (handle->IsInPrimaryMainFrame()) {
      Leave();
      if (handle->IsServedFromBackForwardCache() ||
          handle->IsPrerenderedPageActivation()) {
        StartPane(handle->GetRenderFrameHost());
      }
      return;
    }
    if (started_ && handle->GetRenderFrameHost()->IsActive()) {
      parts_.erase(handle->GetFrameTreeNodeId());
      ears_.erase(handle->GetRenderFrameHost()->GetGlobalId());
      if (content::RenderFrameHost* above =
              handle->GetParentFrameOrOuterDocument()) {
        Refresh(above);
      }
    }
  }

  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override {
    DropSoon();
  }

  void DOMContentLoaded(content::RenderFrameHost* frame) override {
    if (started_ && frame->GetParent() && frame->IsActive() &&
        !ears_.contains(frame->GetGlobalId())) {
      Watch(frame);
    }
  }

  void DidGetUserInteraction(const blink::WebInputEvent& event) override {
    if (started_) {
      Touch(event);
    }
  }

  void OnVisibilityChanged(content::Visibility visibility) override {
    if (!started_) {
      return;
    }
    if (visibility == content::Visibility::HIDDEN) {
      if (pane_) {
        pane_->WasHidden();
        idle_.Start(FROM_HERE, kIdle,
                    base::BindOnce(&Pane::Drop, base::Unretained(this)));
      }
      return;
    }
    idle_.Stop();
    if (pane_) {
      pane_->WasShown();
    } else if (HasFields(web_contents()->GetPrimaryMainFrame())) {
      Make();
    }
  }

  void PrimaryMainFrameWasResized(bool width_changed) override {
    if (pane_) {
      Fit();
    }
  }

  void WebContentsDestroyed() override {
    held_.clear();
    copy_.reset();
    view_.reset();
    pane_.reset();
  }

  void CanDownload(const GURL& url,
                   const std::string& method,
                   base::OnceCallback<void(bool)> done) override {
    std::move(done).Run(false);
  }

  bool HandleKeyboardEvent(
      content::WebContents* source,
      const input::NativeWebKeyboardEvent& event) override {
    return PassKey(Tab::IdOf(&GetWebContents()), pane_.get(), event);
  }

  bool IsWebContentsCreationOverridden(
      content::RenderFrameHost* opener,
      content::SiteInstance* source_site_instance,
      content::mojom::WindowContainerType window_container_type,
      const GURL& opener_url,
      const std::string& frame_name,
      const GURL& target_url) override {
    return true;
  }

  bool HandleContextMenu(content::RenderFrameHost& frame,
                         const content::ContextMenuParams& params) override {
    return true;
  }

  bool started_ = false;
  bool touched_ = false;
  content::WeakDocumentPtr page_;
  std::map<content::FrameTreeNodeId, Part> parts_;
  std::map<content::GlobalRenderFrameHostId, std::unique_ptr<Ear>> ears_;
  std::map<content::FrameTreeNodeId, std::vector<gfx::Rect>> painted_;
  std::map<content::GlobalRenderFrameHostId, content::WeakDocumentPtr> bound_;
  int documents_ = 0;
  std::vector<Held> held_;
  std::unique_ptr<content::WebContents> pane_;
  std::unique_ptr<Copy> copy_;
  std::unique_ptr<PaneView> view_;
  base::OneShotTimer idle_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Pane);

void Ear::Drawn(const std::string& sheet) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
  if (frame && !copy_) {
    pane_->Drawn(frame, sheet);
  }
}

void Ear::Sent(const std::string& what) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
  if (frame && !copy_ && Saves()) {
    pane_->Sent(frame, what);
  }
}

void Ear::Filled(const std::string& what) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
  if (frame && copy_) {
    pane_->Filled(frame, what);
  }
}

void Ear::Painted(const std::vector<gfx::Rect>& boxes) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
  if (frame && copy_) {
    pane_->Painted(frame, boxes);
  }
}

class Behind : public content::WebContentsUserData<Behind> {
 public:
  content::WebContents* page() { return page_.get(); }

 private:
  friend class content::WebContentsUserData<Behind>;

  Behind(content::WebContents* pane, content::WebContents* page)
      : content::WebContentsUserData<Behind>(*pane),
        page_(page->GetWeakPtr()) {}

  const base::WeakPtr<content::WebContents> page_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Behind);

void Hide(content::WebContents* pane, content::WebContents* page) {
  Behind::CreateForWebContents(pane, page);
}

class Done : public network::mojom::URLLoader {
 private:
  void FollowRedirect(network::HttpRequestHeadersUpdateParams params,
                      const std::optional<GURL>& url) override {}
  void SetPriority(net::RequestPriority priority, int32_t value) override {}
};

void Answer(const network::ResourceRequest& request,
            mojo::PendingReceiver<network::mojom::URLLoader> loader,
            mojo::PendingRemote<network::mojom::URLLoaderClient> to) {
  mojo::Remote<network::mojom::URLLoaderClient> client(std::move(to));
  mojo::MakeSelfOwnedReceiver(std::make_unique<Done>(), std::move(loader));
  const std::string_view body = kEmpty;
  mojo::ScopedDataPipeProducerHandle producer;
  mojo::ScopedDataPipeConsumerHandle consumer;
  if (mojo::CreateDataPipe(body.size(), producer, consumer) !=
          MOJO_RESULT_OK ||
      producer->WriteAllData(base::as_byte_span(body)) != MOJO_RESULT_OK) {
    client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_INSUFFICIENT_RESOURCES));
    return;
  }
  auto head = network::mojom::URLResponseHead::New();
  head->headers = base::MakeRefCounted<net::HttpResponseHeaders>(
      net::HttpUtil::AssembleRawHeaders(
          "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
          "Cache-Control: no-store\r\n\r\n"));
  head->mime_type = "text/html";
  head->charset = "utf-8";
  client->OnReceiveResponse(std::move(head), std::move(consumer),
                            std::nullopt);
  client->OnComplete(network::URLLoaderCompletionStatus(net::OK));
}

class Keeper : public content::NavigationThrottle {
 public:
  explicit Keeper(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override {
    content::NavigationHandle* handle = navigation_handle();
    content::RenderFrameHost* frame =
        handle->GetWebContents()->UnsafeFindFrameByFrameTreeNodeId(
            handle->GetFrameTreeNodeId());
    const bool ours =
        handle->IsInPrimaryMainFrame()
            ? !handle->IsRendererInitiated()
            : !handle->GetURL().SchemeIsHTTPOrHTTPS() ||
                  (frame && frame->GetFrameName().starts_with("part"));
    return ours ? PROCEED : CANCEL_AND_IGNORE;
  }

  const char* GetNameForLogging() override { return "Pane"; }
};

class Answers : public content::URLLoaderRequestInterceptor {
 private:
  void MaybeCreateLoader(const network::ResourceRequest& request,
                         content::BrowserContext* context,
                         LoaderCallback done) override {
    std::move(done).Run(request.url.SchemeIsHTTPOrHTTPS()
                            ? base::BindOnce(&Answer)
                            : RequestHandler());
  }
};

}

bool SetPaned(const std::string& id, bool on, bool save) {
  if (!on) {
    Paned().erase(id);
    return true;
  }
  if (!Paned().empty() && !Paned().contains(id)) {
    return false;
  }
  Paned().insert_or_assign(id, save);
  return true;
}

bool IsPanePartition(const base::FilePath& path) {
  return path ==
         base::FilePath("Storage").Append("ext").Append("pane").Append("def");
}

bool IsPaned(std::string_view id) {
  return Paned().contains(id);
}

bool AnyPaned() {
  return !Paned().empty();
}

bool IsPane(content::WebContents* contents) {
  return contents && Behind::FromWebContents(contents);
}

content::WebContents* BehindPane(content::WebContents* contents) {
  Behind* behind = contents ? Behind::FromWebContents(contents) : nullptr;
  return behind ? behind->page() : contents;
}

content::WebContents* ForAddon(content::WebContents* contents,
                               std::string_view id) {
  if (!contents || !IsPaned(id)) {
    return contents;
  }
  Pane* pane = Pane::FromWebContents(BehindPane(contents));
  return pane ? pane->front() : nullptr;
}

void StartPane(content::RenderFrameHost* frame) {
  content::WebContents* contents =
      content::WebContents::FromRenderFrameHost(frame);
  if (AnyPaned() && contents && !IsPane(contents) && frame->IsActive() &&
      Addons::Serves(contents->GetBrowserContext())) {
    Pane::CreateForWebContents(contents);
    Pane::FromWebContents(contents)->Start();
  }
}

void KeepPane(content::NavigationThrottleRegistry& registry) {
  if (IsPane(registry.GetNavigationHandle().GetWebContents())) {
    registry.AddThrottle(std::make_unique<Keeper>(registry));
  }
}

void LeavePane(content::WebContents* contents) {
  if (Pane* pane = Pane::FromWebContents(contents)) {
    pane->Leave();
  }
}

std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerPane(
    content::FrameTreeNodeId frame) {
  return IsPane(content::WebContents::FromFrameTreeNodeId(frame))
             ? std::make_unique<Answers>()
             : nullptr;
}

}
