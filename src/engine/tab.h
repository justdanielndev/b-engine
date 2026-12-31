#ifndef ENGINE_TAB_H_
#define ENGINE_TAB_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "content/public/browser/commit_deferring_condition.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/javascript_dialog_manager.h"
#include "content/public/browser/preloading.h"
#include "content/public/browser/preloading_trigger_type.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "engine/ahead.h"
#include "engine/roads.h"
#include "engine/engine.h"
#include "engine/fields.mojom.h"
#include "engine/media.h"
#include "engine/seen.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/size.h"

namespace engine {

enum class Rested;
class Visited;

class Picking;

class Tab : public content::WebContentsDelegate,
            public content::WebContentsObserver,
            public content::JavaScriptDialogManager {
 public:
  static EngineTab Open(content::BrowserContext* context);
  static EngineTab Reopen(const content::StoragePartitionConfig& space,
                          content::BrowserContext* context,
                          std::string_view saved);
  static bool Uses(content::BrowserContext* context);
  static bool Used();
  static EngineTab OpenIn(const content::StoragePartitionConfig& space,
                          content::BrowserContext* context);
  static EngineTab Adopt(std::unique_ptr<content::WebContents> contents);
  static Tab* Find(EngineTab id);
  static EngineTab IdOf(content::WebContents* contents);
  static void Listen(content::GlobalRenderFrameHostId frame,
                     mojo::PendingAssociatedReceiver<mojom::Arrivals> receiver);
  static void Asked(content::NavigationHandle* handle);
  static std::vector<EngineTab> Ids();
  static void Answered(content::WebContents* contents, bool yes);
  bool Pesters(content::NavigationHandle* handle) const;
  static void Close(EngineTab id);
  static void CloseAll();
  static void LeaveAll(base::OnceClosure done);
  static void EndAll(base::OnceClosure done);
  static void CloseAndTell(EngineTab id);
  static void ForEach(
      base::RepeatingCallback<void(content::WebContents*)> callback);

  Tab(EngineTab id, std::unique_ptr<content::WebContents> contents);
  Tab(const Tab&) = delete;
  Tab& operator=(const Tab&) = delete;
  ~Tab() override;

  bool Load(std::string_view address);
  void CatchUp();
  void Expect(std::string_view address, bool load);
  void Do(EngineAction action);
  uint32_t State();
  std::string Read(EngineChange what);
  void Search(std::string_view text, bool forward, bool again);
  void StopSearch();
  void Lock(bool on);
  void Afresh(bool barred);
  bool Pesters();
  void Wish() { pestered_ = 0; }
  bool Pick(bool on);
  void PopupBlocked(const GURL& target) {
    popup_ = target;
    Changed(EnginePopup);
  }
  void ShowBadge(std::string text);
  void Copied(std::string text) {
    copied_ = std::move(text);
    Changed(EngineCopied);
  }
  void Waiting(EngineRequest request) { waiting_ = request; }
  bool Restore(std::string_view text);
  void MenuDo(EngineMenuAction action);
  void Picture(int width, void* context, EngineImageDone done);
  void Shot(void* context, EngineShotDone done);
  bool KeepShot(base::OnceClosure resume);
  bool TakeShot(base::OnceClosure resume,
                base::TimeDelta longest,
                const GURL& shows = GURL());
  void AskAgain(content::WeakDocumentPtr page);
  void Turn(content::WeakDocumentPtr page);
  void Drawn();
  std::optional<base::TimeDelta> Took();
  void Resume();
  void MovesInPlace();
  void Image(const GURL& url, int size, void* context, EngineImageDone done);
  bool SavePage(const base::FilePath& file);
  bool Hidden() const;
  void Guard(const GURL& url);
  void Changed(uint32_t changes);
  void LookForKept(SeenCallback done);
  std::unique_ptr<blink::URLLoaderThrottle> KeptOnly() const;
  void Unsaved(base::OnceCallback<void(bool)> done);
  void Thaw();
  bool locked() const { return locked_; }

 private:
  std::string copied_;
  GURL popup_;

  bool Busy();
  void Unload(Rested how);
  void ShowKept(int step, Seen how, base::Time when);
  void DropShot();
  Visited* Visits();
  std::string History();
  std::string Certificate();
  std::string Protocol();

  content::PreloadingEligibility IsPrerender2Supported(
      content::WebContents& contents,
      content::PreloadingTriggerType type) override;
  content::WebContents* OpenURLFromTab(
      content::WebContents* source,
      const content::OpenURLParams& params,
      base::OnceCallback<void(content::NavigationHandle&)> callback) override;
  content::WebContents* AddNewContents(
      content::WebContents* source,
      std::unique_ptr<content::WebContents> contents,
      const GURL& url,
      WindowOpenDisposition disposition,
      const blink::mojom::WindowFeatures& features,
      bool clicked,
      bool* blocked) override;
  void ResizeDueToAutoResize(content::WebContents* source,
                             const gfx::Size& size) override;
  void NavigationStateChanged(content::WebContents* source,
                              content::InvalidateTypes changes) override;
  void VisibleSecurityStateChanged(content::WebContents* source) override;
  void LoadingStateChanged(content::WebContents* source, bool show) override;
  void CloseContents(content::WebContents* source) override;
  void BeforeUnloadFired(content::WebContents* source,
                         bool proceed,
                         bool* proceed_to_fire_unload) override;
  void ActivateContents(content::WebContents* source) override;
  void RendererUnresponsive(content::WebContents* source,
                            content::RenderWidgetHost* widget,
                            base::RepeatingClosure wait) override;
  void RendererResponsive(content::WebContents* source,
                          content::RenderWidgetHost* widget) override;
  bool ShowRepostFormWarningDialog(content::WebContents* source) override;
  bool ShouldAllowRendererInitiatedCrossProcessNavigation(
      bool outermost) override;
  void RegisterProtocolHandler(content::RenderFrameHost* frame,
                               const std::string& protocol,
                               const GURL& url,
                               bool clicked) override;
  std::unique_ptr<content::EyeDropper> OpenEyeDropper(
      content::RenderFrameHost* frame,
      content::EyeDropperListener* listener) override;
  bool IsBackForwardCacheSupported(content::WebContents& contents) override;
  content::PictureInPictureResult EnterPictureInPicture(
      content::WebContents* contents) override;
  void ExitPictureInPicture() override;
  void UpdateTargetURL(content::WebContents* source, const GURL& url) override;
  bool HandleContextMenu(content::RenderFrameHost& frame,
                         const content::ContextMenuParams& params) override;
  content::JavaScriptDialogManager* GetJavaScriptDialogManager(
      content::WebContents* source) override;
  void EnumerateDirectory(content::WebContents* contents,
                          scoped_refptr<content::FileSelectListener> listener,
                          const base::FilePath& path) override;
  void RunFileChooser(content::RenderFrameHost* frame,
                      scoped_refptr<content::FileSelectListener> listener,
                      const blink::mojom::FileChooserParams& params) override;
  void EnterFullscreenModeForTab(
      content::RenderFrameHost* frame,
      const blink::mojom::FullscreenOptions& options) override;
  void ExitFullscreenModeForTab(content::WebContents* contents) override;
  bool IsFullscreenForTabOrPending(
      const content::WebContents* contents) override;
  bool HandleKeyboardEvent(
      content::WebContents* source,
      const input::NativeWebKeyboardEvent& event) override;
  void PrintCrossProcessSubframe(
      content::WebContents* contents,
      const gfx::Rect& rect,
      int cookie,
      content::RenderFrameHost* frame) const override;
  void RequestPointerLock(content::WebContents* contents,
                          bool clicked,
                          bool last_unlocked_by_target) override;
  void RequestMediaAccessPermission(
      content::WebContents* contents,
      const content::MediaStreamRequest& request,
      content::MediaResponseCallback callback) override;
  bool CheckMediaAccessPermission(content::RenderFrameHost* frame,
                                  const url::Origin& origin,
                                  blink::mojom::MediaStreamType type) override;

  void DidReceiveFindReply(int request,
                           int count,
                           const gfx::Rect& selection,
                           int current,
                           bool final_update) override;
  void DidStartNavigation(content::NavigationHandle* handle) override;
  void ReadyToCommitNavigation(content::NavigationHandle* handle) override;
  void DidFinishNavigation(content::NavigationHandle* handle) override;
  void DidGetUserInteraction(const blink::WebInputEvent& event) override;
  void ResourceLoadComplete(
      content::RenderFrameHost* frame,
      const content::GlobalRequestID& request,
      const GURL& url,
      const blink::mojom::ResourceLoadInfo& info) override;
  bool Fresh() const;
  void LetGo();
  void ChangedInPlace(content::NavigationHandle* handle);
  void CoverPlace(base::TimeDelta longest);
  void DidFinishLoad(content::RenderFrameHost* frame,
                     const GURL& url) override;
  void DidFirstVisuallyNonEmptyPaint() override;
  void OnCookiesAccessed(content::NavigationHandle* handle,
                         const content::CookieAccessDetails& details) override;
  void OnCookiesAccessed(content::RenderFrameHost* frame,
                         const content::CookieAccessDetails& details) override;
  void MediaSessionCreated(content::MediaSession* session) override;
  void LoadProgressChanged(double progress) override;
  void OnCapabilityTypesChanged(content::WebContentsCapabilityType type,
                                bool used) override;
  void MediaPictureInPictureChanged(bool on) override;
  void NavigationEntryCommitted(
      const content::LoadCommittedDetails& details) override;
  void NavigationListPruned(const content::PrunedDetails& details) override;
  void NavigationEntriesDeleted() override;
  void DOMContentLoaded(content::RenderFrameHost* frame) override;
  void RunScripts(content::RenderFrameHost* frame, bool again);
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override;
  void OnAudioStateChanged(bool audible) override;
  void DidUpdateAudioMutingState(bool muted) override;
  void DidChangeThemeColor() override;
  void DidUpdateFaviconURL(
      content::RenderFrameHost* frame,
      const std::vector<blink::mojom::FaviconURLPtr>& candidates,
      blink::mojom::FaviconUpdateReason reason) override;

  void RunJavaScriptDialog(content::WebContents* contents,
                           content::RenderFrameHost* frame,
                           content::JavaScriptDialogType type,
                           const std::u16string& message,
                           const std::u16string& text,
                           DialogClosedCallback callback,
                           bool* suppressed) override;
  void RunBeforeUnloadDialog(content::WebContents* contents,
                             content::RenderFrameHost* frame,
                             bool reload,
                             DialogClosedCallback callback) override;
  void CancelDialogs(content::WebContents* contents, bool reset) override;

  const EngineTab id_;
  std::unique_ptr<content::WebContents> contents_;
  Ahead ahead_{contents_.get()};
  Road road_{contents_.get()};
  GURL hover_;
  bool fullscreen_ = false;
  bool leaving_ = false;
  bool left_ = false;
  bool frozen_ = false;
  bool leave_next_ = false;
  std::vector<base::OnceCallback<void(bool)>> unsaved_;
  base::TimeTicks unsaved_at_;
  bool locked_ = false;
  bool reopens_ = false;
  int64_t dropped_ = 0;
  int problem_ = 0;
  int status_ = 0;
  base::TimeTicks asked_at_;
  GURL asked_for_;
  bool unanswered_ = false;
  bool repeated_ = false;
  bool insists_ = false;
  base::TimeTicks touched_at_;
  base::TimeTicks opened_for_;
  std::string shield_;
  std::string motion_;
  std::string wanted_;
  GURL taking_;
  std::optional<base::TimeDelta> awaits_;
  std::vector<base::OnceClosure> waits_;
  bool covers_ = false;
  base::OneShotTimer covered_;
  base::OneShotTimer settles_;
  base::OneShotTimer turns_;
  bool old_ = false;
  bool words_ = false;
  int rescues_ = 0;
  base::TimeTicks arrived_at_;
  base::TimeTicks pressed_at_;
  base::TimeTicks pestered_at_;
  int pestered_ = 0;
  SkBitmap shot_;
  GURL shot_of_;
  base::TimeTicks shot_at_;
  base::OneShotTimer shot_over_;
  std::string badge_;
  EngineRequest waiting_ = 0;
  bool stuck_ = false;
  std::unique_ptr<Media> media_;
  std::unique_ptr<Picking> picking_;
  int keeping_ = 0;
  Seen seen_ = Seen::kNot;
  base::Time seen_at_;
  std::optional<base::Time> kept_;
  content::WeakDocumentPtr menu_frame_;
  gfx::Point menu_at_;
  GURL menu_image_;
  gfx::Size size_;
  int search_ = 0;
  int matches_ = 0;
  int match_ = 0;
  base::WeakPtrFactory<Tab> weak_{this};
};

bool KeepsShots();
std::unique_ptr<content::CommitDeferringCondition> MakeShooter(
    content::NavigationHandle& handle);

void DropScripts();

}

#endif
