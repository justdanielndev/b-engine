#include "engine/pick_host.h"
#include "engine/rest.h"
#include "engine/tab.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_enumerator.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/ref_counted.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/stringprintf.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "build/build_config.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/printing/browser/print_composite_client.h"
#include "components/shared_highlighting/core/common/shared_highlighting_metrics.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/cookie_access_details.h"
#include "content/public/browser/dom_storage_context.h"
#include "content/public/browser/document_picture_in_picture_window_controller.h"
#include "content/public/browser/eye_dropper.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/invalidate_type.h"
#include "content/public/browser/media_session.h"
#include "content/public/browser/media_stream_request.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_details.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_entry_restore_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/permission_controller.h"
#include "content/public/browser/picture_in_picture_window_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/restore_type.h"
#include "content/public/browser/save_page_type.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/ssl_status.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/session_storage_namespace_handle.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/video_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/isolated_world_ids.h"
#include "content/public/common/mhtml_generation_params.h"
#include "content/public/common/result_codes.h"
#include "content/public/common/stop_find_action.h"
#include "engine/back.h"
#include "engine/capture.h"
#include "engine/addons.h"
#include "engine/client.h"
#include "engine/edits.h"
#include "engine/glass.h"
#include "engine/front.h"
#include "engine/held.h"
#include "engine/host.h"
#include "engine/keys.h"
#include "engine/mate.h"
#include "engine/own.h"
#include "engine/route.h"
#include "engine/secure.h"
#include "engine/media.h"
#include "engine/mirror.h"
#include "engine/print.h"
#include "engine/profile.h"
#include "engine/shield.h"
#include "engine/snap.h"
#include "engine/speller.h"
#include "engine/tools.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/unique_associated_receiver_set.h"
#include "net/base/net_errors.h"
#include "net/base/url_util.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/x509_certificate.h"
#include "net/cert/x509_util.h"
#include "net/http/http_response_headers.h"
#include "net/ssl/ssl_cipher_suite_names.h"
#include "net/ssl/ssl_connection_status_flags.h"
#include "services/network/public/cpp/is_potentially_trustworthy.h"
#include "services/service_manager/public/cpp/interface_provider.h"
#include "third_party/blink/public/common/context_menu_data/context_menu_data.h"
#include "third_party/blink/public/common/context_menu_data/edit_flags.h"
#include "third_party/blink/public/common/input/web_keyboard_event.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"
#include "third_party/blink/public/common/manifest/manifest.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "third_party/blink/public/common/page_state/page_state.h"
#include "third_party/blink/public/common/page_state/page_state_serialization.h"
#include "third_party/blink/public/common/peerconnection/webrtc_ip_handling_policy.h"
#include "third_party/blink/public/common/renderer_preferences/renderer_preferences.h"
#include "third_party/blink/public/mojom/choosers/file_chooser.mojom.h"
#include "third_party/blink/public/mojom/context_menu/context_menu.mojom.h"
#include "third_party/blink/public/mojom/favicon/favicon_url.mojom.h"
#include "third_party/blink/public/mojom/frame/find_in_page.mojom.h"
#include "third_party/blink/public/mojom/frame/media_player_action.mojom.h"
#include "third_party/blink/public/mojom/input/pointer_lock_result.mojom.h"
#include "third_party/blink/public/mojom/link_to_text/link_to_text.mojom.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"
#include "third_party/blink/public/mojom/peerconnection/webrtc_ip_handling_policy.mojom.h"
#include "third_party/blink/public/mojom/window_features/window_features.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "url/url_constants.h"

namespace engine {
namespace {

std::map<EngineTab, std::unique_ptr<Tab>>& Tabs() {
  static base::NoDestructor<std::map<EngineTab, std::unique_ptr<Tab>>> tabs;
  return *tabs;
}

bool IsWeb(const GURL& url) {
  return url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.IsAboutBlank());
}

std::string SiteOf(content::RenderFrameHost* frame) {
  return frame->GetLastCommittedOrigin().Serialize();
}

constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 1;
constexpr size_t kMostPlaces = 512;
constexpr uint64_t kTabs = uint64_t{1} << 30;
constexpr size_t kMostPages = 50;
constexpr int32_t kTimes = 3;
constexpr base::TimeDelta kMeant = base::Seconds(10);
constexpr base::TimeDelta kPatience = base::Milliseconds(450);
constexpr base::TimeDelta kLongestShot = base::Milliseconds(60);
constexpr base::TimeDelta kLongestPlaceShot = base::Milliseconds(100);
constexpr base::TimeDelta kSettle = base::Milliseconds(50);
constexpr base::TimeDelta kFreshShot = base::Milliseconds(500);
constexpr base::TimeDelta kLongestKept = base::Seconds(2);
constexpr base::TimeDelta kLongestPlace = base::Milliseconds(500);
constexpr base::TimeDelta kLongestBack = base::Milliseconds(160);
constexpr base::TimeDelta kSettled = base::Milliseconds(1100);
constexpr int kMostUnasked = 3;
constexpr int kMostWished = 50;
constexpr base::TimeDelta kWished = base::Seconds(10);

bool Refused(int error) {
  constexpr int kBroken[] = {net::ERR_FAILED,
                             net::ERR_CONNECTION_CLOSED,
                             net::ERR_CONNECTION_RESET,
                             net::ERR_EMPTY_RESPONSE,
                             net::ERR_CONTENT_LENGTH_MISMATCH,
                             net::ERR_INCOMPLETE_CHUNKED_ENCODING,
                             net::ERR_CONTENT_DECODING_FAILED,
                             net::ERR_HTTP2_PROTOCOL_ERROR,
                             net::ERR_QUIC_PROTOCOL_ERROR,
                             net::ERR_HTTP_RESPONSE_CODE_FAILURE,
                             net::ERR_CACHE_READ_FAILURE};
  return std::ranges::contains(kBroken, error);
}

bool Presses(const blink::WebKeyboardEvent& event) {
  return event.windows_key_code == ui::VKEY_RETURN ||
         event.windows_key_code == ui::VKEY_SPACE;
}

bool HoldsWords(const blink::PageState& state) {
  blink::ExplodedPageState page;
  if (!state.IsValid() ||
      !blink::DecodePageState(state.ToEncodedData(), &page)) {
    return false;
  }
  const auto& all = page.top.document_state;
  size_t at = 1;
  auto number = [&]() -> size_t {
    unsigned value = 0;
    if (at < all.size() && all[at]) {
      base::StringToUint(*all[at], &value);
    }
    ++at;
    return value;
  };
  while (at < all.size()) {
    ++at;
    for (size_t left = number(); left > 0 && at < all.size(); --left) {
      at += 2;
      if (number() > 0) {
        return true;
      }
    }
  }
  return false;
}

class Arrivals : public mojom::Arrivals {
 public:
  explicit Arrivals(content::GlobalRenderFrameHostId frame) : frame_(frame) {}

  void Drawn() override {
    if (Tab* tab = Here()) {
      tab->Drawn();
    }
  }

  void MovesItself() override {
    if (Tab* tab = Here()) {
      tab->MovesInPlace();
    }
  }

 private:
  Tab* Here() {
    auto* frame = content::RenderFrameHost::FromID(frame_);
    return frame && frame->IsInPrimaryMainFrame()
               ? Tab::Find(Tab::IdOf(
                     content::WebContents::FromRenderFrameHost(frame)))
               : nullptr;
  }

  const content::GlobalRenderFrameHostId frame_;
};

mojo::UniqueAssociatedReceiverSet<mojom::Arrivals>& Heard() {
  static base::NoDestructor<mojo::UniqueAssociatedReceiverSet<mojom::Arrivals>>
      heard;
  return *heard;
}

class Shooter : public content::CommitDeferringCondition {
 public:
  explicit Shooter(content::NavigationHandle& handle)
      : content::CommitDeferringCondition(handle) {}

  Result WillCommitNavigation(base::OnceClosure resume) override {
    content::NavigationHandle& handle = GetNavigationHandle();
    if (!handle.IsInPrimaryMainFrame() || handle.IsSameDocument() ||
        handle.GetReloadType() != content::ReloadType::NONE) {
      return Result::kProceed;
    }
    Tab* tab = Tab::Find(Tab::IdOf(handle.GetWebContents()));
    return tab && tab->KeepShot(std::move(resume)) ? Result::kDefer
                                                   : Result::kProceed;
  }

  const char* TraceEventName() const override { return "Shooter"; }
};

std::string Moving(std::string_view wanted) {
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      wanted, " ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (parts.empty() || parts[0].size() > 24 ||
      !std::ranges::all_of(parts[0], [](char c) {
        return base::IsAsciiLower(c) || c == '-';
      })) {
    return std::string();
  }
  int time = 0;
  return parts.size() > 1 && base::StringToInt(parts[1], &time) && time > 0
             ? base::StrCat({parts[0], " ",
                             base::NumberToString(std::min(time, 1000))})
             : std::string(parts[0]);
}

bool Drops(const content::CookieAccessDetails& details) {
  return details.type == content::CookieAccessDetails::Type::kChange &&
         std::ranges::any_of(details.cookie_access_result_list,
                             [](const net::CookieWithAccessResult& one) {
                               return one.cookie.IsExpired(base::Time::Now());
                             });
}

struct Script {
  std::u16string code;
  bool frames;
  bool secret;
};

std::map<EngineRequest, Script>& Scripts() {
  static base::NoDestructor<std::map<EngineRequest, Script>> scripts;
  return *scripts;
}

struct Place {
  content::WeakDocumentPtr frame;
  EngineRequest script;
};

std::map<EngineRequest, Place>& Places() {
  static base::NoDestructor<std::map<EngineRequest, Place>> places;
  return *places;
}

class Had : public content::DocumentUserData<Had> {
 public:
  ~Had() override = default;

  bool Add(EngineRequest script) { return scripts_.insert(script).second; }
  bool Begin() { return !std::exchange(begun_, true); }

 private:
  friend class content::DocumentUserData<Had>;
  explicit Had(content::RenderFrameHost* frame)
      : content::DocumentUserData<Had>(frame) {}

  std::set<EngineRequest> scripts_;
  bool begun_ = false;

  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(Had);

void Said(EngineRequest page, base::Value value) {
  auto found = Places().find(page);
  content::RenderFrameHost* frame =
      found == Places().end()
          ? nullptr
          : found->second.frame.AsRenderFrameHostIfValid();
  const EngineTab tab =
      frame ? Tab::IdOf(content::WebContents::FromRenderFrameHost(frame)) : 0;
  if (!tab || value.is_none()) {
    if (found != Places().end()) {
      Places().erase(found);
    }
    return;
  }
  const std::string text = base::WriteJson(value).value_or(std::string());
  Host().said(tab, found->second.script, page, Text(SiteOf(frame)),
              Text(text));
}

void EndProcess(content::ChildProcessId id,
                base::WeakPtr<content::WebContents> contents) {
  content::RenderProcessHost* process = content::RenderProcessHost::FromID(id);
  if (process && contents && contents->WasDiscarded() &&
      !contents->IsLoading()) {
    process->FastShutdownIfPossible(1, true, false, false, false, true);
  }
}

std::vector<blink::mojom::FileChooserFileInfoPtr> FilesIn(
    const base::FilePath& folder) {
  std::vector<blink::mojom::FileChooserFileInfoPtr> files;
  base::FileEnumerator list(folder, true, base::FileEnumerator::FILES);
  for (base::FilePath path = list.Next(); !path.empty(); path = list.Next()) {
    files.push_back(blink::mojom::FileChooserFileInfo::NewNativeFile(
        blink::mojom::NativeFileInfo::New(path, std::u16string(),
                                          std::vector<std::u16string>())));
  }
  return files;
}

void GiveFolder(scoped_refptr<content::FileSelectListener> listener,
                const base::FilePath& folder) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()}, base::BindOnce(&FilesIn, folder),
      base::BindOnce(
          [](scoped_refptr<content::FileSelectListener> listener,
             const base::FilePath& folder,
             std::vector<blink::mojom::FileChooserFileInfoPtr> files) {
            listener->FileSelected(
                std::move(files), folder,
                blink::mojom::FileChooserParams::Mode::kUploadFolder);
          },
          std::move(listener), folder));
}

blink::PageState StateOf(const GURL& url, const std::string* text) {
  std::string encoded;
  blink::ExplodedPageState state;
  if (text && base::Base64Decode(*text, &encoded) &&
      blink::DecodePageState(encoded, &state) &&
      GURL(state.top.url_string.value_or(std::u16string())) == url) {
    return blink::PageState::CreateFromEncodedData(std::move(encoded));
  }
  return blink::PageState::CreateFromURL(url);
}

EngineOpening HowTo(WindowOpenDisposition disposition,
                    const blink::mojom::WindowFeatures& features,
                    bool clicked) {
  EnginePlace place = EngineInFront;
  switch (disposition) {
    case WindowOpenDisposition::kNewBackgroundTab:
      place = EngineBehind;
      break;
    case WindowOpenDisposition::kNewWindow:
      place = EngineInWindow;
      break;
    case WindowOpenDisposition::kNewPopup:
      place = EngineInPopup;
      break;
    case WindowOpenDisposition::kNewPictureInPicture:
      place = EngineInFloat;
      break;
    default:
      break;
  }
  return {place,
          clicked,
          features.has_x ? features.bounds.x() : 0,
          features.has_y ? features.bounds.y() : 0,
          features.has_width ? features.bounds.width() : 0,
          features.has_height ? features.bounds.height() : 0};
}

EngineMenuKind KindOf(blink::mojom::ContextMenuDataMediaType type) {
  using Type = blink::mojom::ContextMenuDataMediaType;
  switch (type) {
    case Type::kNone:
      return EngineOnPage;
    case Type::kImage:
      return EngineOnImage;
    case Type::kVideo:
      return EngineOnVideo;
    case Type::kAudio:
      return EngineOnAudio;
    case Type::kCanvas:
      return EngineOnCanvas;
    case Type::kFile:
    case Type::kPlugin:
      return EngineOnFile;
  }
}

uint32_t CanOf(const content::ContextMenuParams& params) {
  using Data = blink::ContextMenuData;
  using Edit = blink::ContextMenuDataEditFlags;
  uint32_t can = 0;
  auto set = [&](int from, int flag, EngineMenuCan bit) {
    can |= from & flag ? bit : 0;
  };
  set(params.edit_flags, Edit::kCanUndo, EngineCanUndo);
  set(params.edit_flags, Edit::kCanRedo, EngineCanRedo);
  set(params.edit_flags, Edit::kCanCut, EngineCanCut);
  set(params.edit_flags, Edit::kCanCopy, EngineCanCopy);
  set(params.edit_flags, Edit::kCanPaste, EngineCanPaste);
  set(params.edit_flags, Edit::kCanDelete, EngineCanDelete);
  set(params.edit_flags, Edit::kCanSelectAll, EngineCanSelectAll);
  if (can & EngineCanPaste) {
    set(params.edit_flags, Edit::kCanEditRichly, EngineCanPastePlain);
  }
  set(params.media_flags, Data::kMediaCanLoop, EngineCanLoop);
  set(params.media_flags, Data::kMediaCanToggleControls,
      EngineCanShowControls);
  set(params.media_flags, Data::kMediaCanPictureInPicture, EngineCanFloat);
  set(params.media_flags, Data::kMediaLoop, EngineLoops);
  set(params.media_flags, Data::kMediaControls, EngineShowsControls);
  set(params.media_flags, Data::kMediaPictureInPicture, EngineFloats);
  return can;
}

void Told(std::vector<base::OnceCallback<void(bool)>> all, bool yes) {
  for (base::OnceCallback<void(bool)>& one : all) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(one), yes));
  }
}

std::vector<uint8_t> Encoded(const SkBitmap& bitmap) {
  SkBitmap plain;
  if (!plain.tryAllocPixels(SkImageInfo::MakeN32(
          bitmap.width(), bitmap.height(), bitmap.alphaType(),
          SkColorSpace::MakeSRGB())) ||
      !bitmap.readPixels(plain.pixmap())) {
    return {};
  }
  return gfx::PNGCodec::FastEncodeBGRASkBitmap(plain, false)
      .value_or(std::vector<uint8_t>());
}

void GiveImage(void* context, EngineImageDone done, const SkBitmap& bitmap) {
  if (bitmap.drawsNothing()) {
    done(context, {});
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&Encoded, bitmap),
      base::BindOnce(
          [](void* context, EngineImageDone done, std::vector<uint8_t> png) {
            done(context, Text(base::as_string_view(png)));
          },
          base::Unretained(context), base::Unretained(done)));
}

void Delete(std::unique_ptr<Tab> tab) {
  auto runner = base::SingleThreadTaskRunner::GetCurrentDefault();
  runner->DeleteSoon(FROM_HERE, std::move(tab));
  runner->PostTask(FROM_HERE,
                   base::BindOnce([] { Client::Get()->EndPrivate(); }));
}

std::map<EngineTab, std::unique_ptr<Tab>>& Leaving() {
  static base::NoDestructor<std::map<EngineTab, std::unique_ptr<Tab>>> leaving;
  return *leaving;
}

base::OnceClosure& AllLeft() {
  static base::NoDestructor<base::OnceClosure> all_left;
  return *all_left;
}

void Left(EngineTab id) {
  auto node = Leaving().extract(id);
  if (!node.empty()) {
    Delete(std::move(node.mapped()));
  }
  if (Leaving().empty() && AllLeft()) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, std::move(AllLeft()));
  }
}

}

EngineTab Tab::Open(content::BrowserContext* context) {
  content::WebContents::CreateParams params(context);
  params.initially_hidden = true;
  return Adopt(content::WebContents::Create(params));
}

bool Tab::Uses(content::BrowserContext* context) {
  const auto uses = [&](const auto& one) {
    return one.second->contents_->GetBrowserContext() == context;
  };
  return std::ranges::any_of(Tabs(), uses) ||
         std::ranges::any_of(Leaving(), uses);
}

EngineTab Tab::OpenIn(const content::StoragePartitionConfig& space,
                      content::BrowserContext* context) {
  if (space.is_default()) {
    return Open(context);
  }
  content::WebContents::CreateParams params(
      context, content::SiteInstance::CreateForFixedStoragePartition(
                   context, GURL("https://space.invalid/"), space));
  params.initially_hidden = true;
  return Adopt(content::WebContents::Create(params));
}

EngineTab Tab::Reopen(const content::StoragePartitionConfig& space,
                      content::BrowserContext* context,
                      std::string_view saved) {
  const std::optional<base::DictValue> read =
      base::JSONReader::ReadDict(saved, base::JSON_PARSE_RFC);
  if (!read) {
    return 0;
  }
  content::SessionStorageNamespaceHandleMap memories;
  const std::string* memory = read->FindString("memory");
  if (memory && IsMemory(*memory)) {
    memories[space] = context->GetStoragePartition(space)
                          ->GetDOMStorageContext()
                          ->RecreateSessionStorage(*memory);
  }
  content::WebContents::CreateParams params(context);
  if (!space.is_default()) {
    params.site_instance = content::SiteInstance::CreateForFixedStoragePartition(
        context, GURL("https://space.invalid/"), space);
  }
  params.initially_hidden = true;
  const EngineTab id = Adopt(
      content::WebContents::CreateWithSessionStorage(params, memories));
  if (!Find(id)->Restore(saved)) {
    Close(id);
    return 0;
  }
  return id;
}

bool g_used = false;

bool Tab::Used() {
  return g_used;
}

EngineTab Tab::Adopt(std::unique_ptr<content::WebContents> contents) {
  if (!std::exchange(g_used, true)) {
    Routes::Get().Lift();
  }
  static EngineTab next = 1 + base::RandGenerator(kTabs);
  EngineTab id = next++;
  ShowView(contents.get());
  Tabs().emplace(id, std::make_unique<Tab>(id, std::move(contents)));
  return id;
}

Tab* Tab::Find(EngineTab id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto it = Tabs().find(id);
  return it == Tabs().end() ? nullptr : it->second.get();
}

EngineTab Tab::IdOf(content::WebContents* contents) {
  for (const auto& [id, tab] : Tabs()) {
    if (contents && tab->contents_.get() == contents) {
      return id;
    }
  }
  return 0;
}

void Tab::Close(EngineTab id) {
  auto node = Tabs().extract(id);
  if (node.empty()) {
    return;
  }
  ForgetQuestions(id);
  ForgetTyped(id);
  std::unique_ptr<Tab> tab = std::move(node.mapped());
  content::WebContents* contents = tab->contents_.get();
  Addons::Closed(contents, id);
  if (tab->left_ || !contents->NeedToFireBeforeUnloadOrUnloadEvents()) {
    Delete(std::move(tab));
    return;
  }
  tab->leaving_ = true;
  DropView(contents);
  Leaving().emplace(id, std::move(tab));
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&Left, id), base::Seconds(1));
  contents->ClosePage();
}

void Tab::CloseAll() {
  Leaving().clear();
  while (!Tabs().empty()) {
    EngineTab id = Tabs().begin()->first;
    ForgetQuestions(id);
    Tabs().erase(id);
  }
}

void Tab::LeaveAll(base::OnceClosure done) {
  std::vector<content::WebContents*> all;
  for (const auto& [id, tab] : Tabs()) {
    all.push_back(tab->contents_.get());
  }
  WriteRests(std::move(all), base::BindOnce(&Tab::EndAll, std::move(done)));
}

void Tab::EndAll(base::OnceClosure done) {
  std::vector<EngineTab> ids;
  for (const auto& [id, tab] : Tabs()) {
    ids.push_back(id);
  }
  for (EngineTab id : ids) {
    Close(id);
  }
  if (Leaving().empty()) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, std::move(done));
  } else {
    AllLeft() = std::move(done);
  }
}

void Tab::CloseAndTell(EngineTab id) {
  if (Tabs().contains(id)) {
    Close(id);
    Host().closed(id);
  }
}

void Tab::ForEach(
    base::RepeatingCallback<void(content::WebContents*)> callback) {
  for (const auto& [id, tab] : Tabs()) {
    callback.Run(tab->contents_.get());
  }
}

void LinkTo(content::RenderFrameHost* frame,
            base::OnceCallback<void(const std::string&)> done) {
  using Receiver = blink::mojom::TextFragmentReceiver;
  auto made = base::BindOnce(
      [](GURL url, base::OnceCallback<void(const std::string&)> done,
         const std::string& words) {
        if (words.empty()) {
          std::move(done).Run(url.spec());
          return;
        }
        GURL::Replacements replace;
        const std::string ref = url.GetRef() + ":~:text=" + words;
        replace.SetRefStr(ref);
        std::move(done).Run(url.ReplaceComponents(replace).spec());
      },
      frame->GetLastCommittedURL(), std::move(done));
  mojo::Remote<Receiver> maker;
  frame->GetRemoteInterfaces()->GetInterface(maker.BindNewPipeAndPassReceiver());
  Receiver* asked = maker.get();
  asked->RequestSelectorForSelection(
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](mojo::Remote<Receiver> maker,
                 base::OnceCallback<void(const std::string&)> made,
                 const std::string& words,
                 shared_highlighting::LinkGenerationError,
                 shared_highlighting::LinkGenerationReadyStatus) {
                if (!words.empty() || !maker.is_bound() ||
                    !maker.is_connected()) {
                  std::move(made).Run(words);
                  return;
                }
                Receiver* asked = maker.get();
                asked->RequestSelectorForViewportCenter(
                    mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                        base::BindOnce(
                            [](mojo::Remote<Receiver> maker,
                               base::OnceCallback<void(const std::string&)>
                                   made,
                               const std::string& words,
                               shared_highlighting::LinkGenerationError,
                               shared_highlighting::LinkGenerationReadyStatus) {
                              std::move(made).Run(words);
                            },
                            std::move(maker), std::move(made)),
                        std::string(),
                        shared_highlighting::LinkGenerationError::kUnknown,
                        shared_highlighting::LinkGenerationReadyStatus::
                            kRequestedAfterReady));
              },
              std::move(maker), std::move(made)),
          std::string(), shared_highlighting::LinkGenerationError::kUnknown,
          shared_highlighting::LinkGenerationReadyStatus::
              kRequestedAfterReady));
}

Tab::Tab(EngineTab id, std::unique_ptr<content::WebContents> contents)
    : content::WebContentsObserver(contents.get()),
      id_(id),
      contents_(std::move(contents)) {
  contents_->SetDelegate(this);
  Addons::Attach(contents_.get());
  WatchArrivals(contents_.get());
  Printer::Attach(contents_.get());
  if (content::MediaSession* session =
          content::MediaSession::GetIfExists(contents_.get())) {
    MediaSessionCreated(session);
  }
  Client::Get()->Apply(contents_.get());
  Guard(GURL());
}

Tab::~Tab() {
  Told(std::exchange(unsaved_, {}), true);
  Observe(nullptr);
  contents_->SetDelegate(nullptr);
}

std::unique_ptr<content::CommitDeferringCondition> MakeShooter(
    content::NavigationHandle& handle) {
  return std::make_unique<Shooter>(handle);
}

bool Tab::Load(std::string_view address) {
  GURL url(address);
  if (!IsWeb(url)) {
    return false;
  }
  content::NavigationController::LoadURLParams params(url);
  params.transition_type = ui::PAGE_TRANSITION_TYPED;
  Thaw();
  contents_->GetController().LoadURLWithParams(params);
  return true;
}

void Tab::Expect(std::string_view address, bool load) {
  ahead_.Expect(GURL(address), load && !locked_);
}

content::PreloadingEligibility Tab::IsPrerender2Supported(
    content::WebContents& contents,
    content::PreloadingTriggerType type) {
  return AheadAllowed() && !locked_
             ? content::PreloadingEligibility::kEligible
             : content::PreloadingEligibility::kPreloadingDisabled;
}

void Tab::Do(EngineAction action) {
  content::NavigationController& history = contents_->GetController();
  if (action == EngineBack || action == EngineForward ||
      action == EngineReload || action == EnginePlay ||
      action == EngineNext || action == EnginePrevious) {
    Thaw();
  }
  switch (action) {
    case EngineBack:
      if (history.CanGoBack()) {
        history.GoBack();
      }
      return;
    case EngineForward:
      if (history.CanGoForward()) {
        history.GoForward();
      }
      return;
    case EngineReload:
      history.Reload(content::ReloadType::NORMAL, true);
      return;
    case EngineKept:
      LookForKept(base::BindOnce(&Tab::ShowKept, weak_.GetWeakPtr(),
                                 history.GetLastCommittedEntryIndex()));
      return;
    case EngineStop:
      contents_->Stop();
      return;
    case EngineShow:
      frozen_ = false;
      contents_->WasShown();
      if (contents_->WasDiscarded()) {
        history.SetNeedsReload();
        history.LoadIfNecessary();
      }
      return;
    case EngineHide:
      contents_->WasHidden();
      return;
    case EngineFreeze:
      if (!Busy() && unsaved_.empty() && !Holds(contents_.get())) {
        frozen_ = true;
        contents_->SetPageFrozen(true);
      }
      return;
    case EngineUnload:
      if (!Busy() && !contents_->WasDiscarded()) {
        Thaw();
        WriteRest(contents_.get(),
                  base::BindOnce(&Tab::Unload, weak_.GetWeakPtr()));
      }
      return;
    case EngineMute:
      contents_->SetAudioMuted(true);
      return;
    case EngineUnmute:
      contents_->SetAudioMuted(false);
      return;
    case EngineExitFullscreen:
      if (fullscreen_) {
        contents_->ExitFullscreen(false);
      }
      return;
    case EngineFocus:
#if BUILDFLAG(IS_MAC)
      if (!contents_->GetRenderWidgetHostView()) {
        HoldFocus(IdOf(contents_.get()));
        return;
      }
#endif
      contents_->Focus();
      return;
    case EngineCopy:
      contents_->Copy();
      return;
    case EngineCut:
      contents_->Cut();
      return;
    case EnginePaste:
      contents_->Paste();
      return;
    case EngineSelectAll:
      contents_->SelectAll();
      return;
    case EngineLeave:
      if (!unsaved_.empty()) {
        leave_next_ = true;
        return;
      }
      if (contents_->NeedToFireBeforeUnloadOrUnloadEvents()) {
        contents_->DispatchBeforeUnload(false);
      } else {
        CloseAndTell(id_);
      }
      return;
    case EngineUndo:
      contents_->Undo();
      return;
    case EngineRedo:
      contents_->Redo();
      return;
    case EngineDelete:
      contents_->Delete();
      return;
    case EnginePastePlain:
      contents_->PasteAndMatchStyle();
      return;
    case EngineViewSource:
      if (!locked_) {
        contents_->GetPrimaryMainFrame()->ViewSource();
      }
      return;
    case EngineKill:
      contents_->GetPrimaryMainFrame()->GetProcess()->Shutdown(
          content::RESULT_CODE_HUNG);
      return;
    case EngineStopCapture:
      StopCapture(id_);
      return;
    case EnginePlay:
    case EnginePause:
    case EngineNext:
    case EnginePrevious:
    case EnginePopOut:
    case EnginePopIn:
      Media::Do(contents_.get(), action);
      return;
  }
}

void Tab::LookForKept(SeenCallback done) {
  if (problem_ && !contents_->GetController().GetPendingEntry()) {
    LookForSeen(contents_.get(), std::move(done));
  } else {
    std::move(done).Run(Seen::kNot, base::Time());
  }
}

void Tab::ShowKept(int step, Seen how, base::Time when) {
  content::NavigationController& history = contents_->GetController();
  content::NavigationEntry* entry = history.GetLastCommittedEntry();
  if (!problem_ || !entry || entry->GetHasPostData() ||
      history.GetPendingEntry() ||
      history.GetLastCommittedEntryIndex() != step) {
    return;
  }
  auto context = content::NavigationEntryRestoreContext::Create();
  entry->SetPageState(blink::PageState::CreateFromURL(entry->GetURL()),
                      context.get());
  keeping_ = entry->GetUniqueID();
  seen_ = how;
  seen_at_ = when;
  history.SetNeedsReload();
  history.LoadIfNecessary();
}

std::unique_ptr<blink::URLLoaderThrottle> Tab::KeptOnly() const {
  const content::NavigationEntry* entry =
      contents_->GetController().GetPendingEntry();
  return keeping_ && seen_ != Seen::kNot && entry &&
                 entry->GetUniqueID() == keeping_
             ? OnlySeen(seen_)
             : nullptr;
}

void Tab::Unload(Rested how) {
  if (contents_->WasDiscarded() || how == Rested::kGone ||
      (how == Rested::kNot && Busy())) {
    return;
  }
  Tools::Unstage(contents_.get());
  if (how == Rested::kOver) {
    EndRest(contents_.get());
  } else {
    contents_->Discard(base::BindOnce(
        &EndProcess, contents_->GetPrimaryMainFrame()->GetProcess()->GetID(),
        contents_->GetWeakPtr()));
  }
  if (contents_->GetVisibility() == content::Visibility::VISIBLE) {
    contents_->GetController().SetNeedsReload();
    contents_->GetController().LoadIfNecessary();
  }
}

bool Tab::Busy() {
  return contents_->GetVisibility() == content::Visibility::VISIBLE ||
         contents_->IsBeingCaptured() || Capturing(id_) ||
         contents_->HasPictureInPictureVideo();
}

std::string Dated(base::Time when) {
  return base::NumberToString(when.InMillisecondsSinceUnixEpoch() / 1000);
}

uint32_t Tab::State() {
  content::NavigationController& history = contents_->GetController();
  uint32_t state = 0;
  auto set = [&](bool on, EngineState bit) { state |= on ? bit : 0; };
  set(contents_->IsLoading(), EngineIsLoading);
  set(history.CanGoBack(), EngineCanGoBack);
  set(history.CanGoForward(), EngineCanGoForward);
  set(contents_->IsCurrentlyAudible(), EngineIsAudible);
  set(contents_->IsAudioMuted(), EngineIsMuted);
  set(fullscreen_, EngineIsFullscreen);
  set(contents_->IsCrashed() && !Resting(contents_.get()), EngineIsCrashed);
  set(contents_->GetBrowserContext()->IsOffTheRecord(), EngineIsPrivate);
  set(contents_->WasDiscarded() || history.NeedsReload(), EngineIsUnloaded);
  set(stuck_, EngineIsStuck);
  set(contents_->IsBeingCaptured(), EngineIsShared);
  set(frozen_, EngineIsFrozen);
  set(Glass::Is(contents_.get()), EngineIsGlass);
  set(contents_->NeedToFireBeforeUnload(), EngineGuards);
  set(contents_->HasPictureInPictureVideo(), EngineIsFloating);
  set(Mate::Of(contents_.get()), EngineIsJoined);
  set(reopens_, EngineCanReopen);
  set(kept_.has_value(), EngineIsKept);
  set(contents_->GetLastCommittedURL().SchemeIs(kAddonScheme), EngineIsAddon);
  set(LacksKeys(contents_->GetPrimaryMainFrame()), EngineLacksKeys);
  set(Routes::Get().Shows(contents_.get()), EngineIsRouted);
  state |= Capturing(id_);
  if (content::NavigationEntry* entry = history.GetVisibleEntry()) {
    const content::SSLStatus& ssl = entry->GetSSL();
    set(entry->GetURL().SchemeIs(url::kHttpsScheme) && ssl.certificate &&
            !net::IsCertStatusError(ssl.cert_status) &&
            ssl.content_status == content::SSLStatus::NORMAL_CONTENT,
        EngineIsSecure);
  }
  return state;
}

std::string Tab::Read(EngineChange what) {
  switch (what) {
    case EngineAddress:
      return contents_->GetVisibleURL().spec();
    case EngineTitle:
      return base::UTF16ToUTF8(contents_->GetTitle());
    case EngineHover:
      return hover_.spec();
    case EngineColor: {
      std::optional<SkColor> color = contents_->GetThemeColor();
      return color ? base::HexEncode(std::vector<uint8_t>{
                         static_cast<uint8_t>(SkColorGetR(*color)),
                         static_cast<uint8_t>(SkColorGetG(*color)),
                         static_cast<uint8_t>(SkColorGetB(*color))})
                   : std::string();
    }
    case EngineMatches:
      return base::NumberToString(match_) + "/" +
             base::NumberToString(matches_);
    case EngineProblem:
      return kept_ ? "KEPT " + base::NumberToString(
                                   kept_->InMillisecondsSinceUnixEpoch() / 1000)
             : problem_ == net::ERR_HTTP_RESPONSE_CODE_FAILURE
                 ? "HTTP " + base::NumberToString(status_)
             : problem_ ? net::ErrorToShortString(problem_)
                        : std::string();
    case EngineMotion:
      return motion_;
    case EngineShield:
      return shield_;
    case EngineBadge:
      return badge_;
    case EngineHistory:
      return History();
    case EngineProgress:
      return base::NumberToString(
          contents_->IsLoading()
              ? static_cast<int>(contents_->GetLoadProgress() * 100)
              : 100);
    case EngineMedia:
      return media_ ? media_->Read() : std::string();
    case EngineCertificate:
      return Certificate();
    case EnginePopup:
      return popup_.SchemeIsHTTPOrHTTPS() ? popup_.spec() : std::string();
    case EngineSecurity:
      return Protocol();
    case EnginePicked:
      return picking_ ? picking_->found() : std::string();
    case EngineCopied:
      return copied_;
    case EngineTip:
      return TipOf(contents_.get());
    case EngineRefused: {
      const int status = RefusedRest(contents_.get());
      return status ? base::NumberToString(status) : std::string();
    }
    case EngineSize:
      return size_.IsEmpty() ? std::string()
                             : base::StringPrintf("%d,%d", size_.width(),
                                                  size_.height());
    case EngineProcess: {
      std::vector<std::string> all;
      contents_->GetPrimaryMainFrame()->ForEachRenderFrameHost(
          [&all](content::RenderFrameHost* frame) {
            const base::Process& process = frame->GetProcess()->GetProcess();
            if (!process.IsValid()) {
              return;
            }
            std::string id = base::NumberToString(process.Pid());
            if (!std::ranges::contains(all, id)) {
              all.push_back(std::move(id));
            }
          });
      return all.empty() ? "0" : base::JoinString(all, " ");
    }
    case EngineIcon:
      for (const auto& icon : contents_->GetFaviconURLs()) {
        if (icon->icon_type == blink::mojom::FaviconIconType::kFavicon) {
          return icon->icon_url.spec();
        }
      }
      return std::string();
    default:
      return std::string();
  }
}

std::string Tab::Protocol() {
  content::NavigationEntry* entry =
      contents_->GetController().GetVisibleEntry();
  if (!entry || !entry->GetSSL().certificate) {
    return std::string();
  }
  const char* name = nullptr;
  net::SSLVersionToString(
      &name,
      net::SSLConnectionStatusToVersion(entry->GetSSL().connection_status));
  return name;
}

std::string Tab::Certificate() {
  content::NavigationEntry* entry =
      contents_->GetController().GetVisibleEntry();
  if (!entry || !entry->GetSSL().certificate) {
    return std::string();
  }
  const net::X509Certificate& cert = *entry->GetSSL().certificate;
  base::ListValue chain;
  chain.Append(base::Base64Encode(
      net::x509_util::CryptoBufferAsSpan(cert.cert_buffer())));
  for (const auto& one : cert.intermediate_buffers()) {
    chain.Append(
        base::Base64Encode(net::x509_util::CryptoBufferAsSpan(one.get())));
  }
  return base::WriteJson(chain).value_or(std::string());
}

void Tab::MenuDo(EngineMenuAction action) {
  using Type = blink::mojom::MediaPlayerActionType;
  content::RenderFrameHost* frame = menu_frame_.AsRenderFrameHostIfValid();
  if (!frame) {
    return;
  }
  auto play = [&](Type type, bool on) {
    frame->ExecuteMediaPlayerActionAtLocation(
        menu_at_, blink::mojom::MediaPlayerAction(type, on));
  };
  switch (action) {
    case EngineCopyImage:
      frame->CopyImageAt(menu_at_.x(), menu_at_.y());
      return;
    case EngineSaveImage:
      if (menu_image_.SchemeIsHTTPOrHTTPS() || menu_image_.SchemeIsBlob()) {
        Wish();
        contents_->SaveFrameWithHeaders(
            menu_image_,
            content::Referrer::SanitizeForRequest(
                menu_image_,
                content::Referrer(
                    frame->GetLastCommittedURL().GetAsReferrer(),
                    network::mojom::ReferrerPolicy::
                        kStrictOriginWhenCrossOrigin)),
            std::string(), std::u16string(), frame, true);
      } else {
        frame->SaveImageAt(menu_at_.x(), menu_at_.y());
      }
      return;
    case EngineCopyFrame:
      play(Type::kCopyVideoFrame, true);
      return;
    case EngineLoop:
      play(Type::kLoop, true);
      return;
    case EngineUnloop:
      play(Type::kLoop, false);
      return;
    case EngineShowControls:
      play(Type::kControls, true);
      return;
    case EngineHideControls:
      play(Type::kControls, false);
      return;
    case EngineFloat:
      play(Type::kPictureInPicture, true);
      return;
  }
}

void Tab::Shot(void* context, EngineShotDone done) {
  GiveShot(context, done, std::exchange(shot_, SkBitmap()));
}

bool Tab::Hidden() const {
  return Shield::HasInside(contents_->GetPrimaryMainFrame(), "capture");
}

bool Tab::KeepShot(base::OnceClosure resume) {
  if (Fresh()) {
    return false;
  }
  if (!taking_.is_empty() && taking_ == contents_->GetLastCommittedURL()) {
    waits_.push_back(std::move(resume));
    return true;
  }
  shot_ = SkBitmap();
  if (InBack()) {
    TellShot(id_, shot_);
  }
  if (!TakeShot(std::move(resume), kLongestShot)) {
    return false;
  }
  return true;
}

bool Tab::Fresh() const {
  return !shot_.drawsNothing() &&
         shot_of_ == contents_->GetLastCommittedURL() &&
         base::TimeTicks::Now() - shot_at_ < kFreshShot;
}

void Tab::ChangedInPlace(content::NavigationHandle* handle) {
  if (!KeepsShots()) {
    return;
  }
  const bool ours = handle->IsRendererInitiated();
  const GURL& before = handle->GetPreviousPrimaryMainFrameURL();
  if (!handle->HasCommitted() || handle->DidReplaceEntry() ||
      handle->GetURL().EqualsIgnoringRef(before)) {
    if (!ours) {
      LetGo();
    }
    return;
  }
  const bool asked =
      !ours || ((handle->HasUserGesture() ||
                 handle->StartedWithTransientActivation()) &&
                pressed_at_ > arrived_at_ &&
                base::TimeTicks::Now() - pressed_at_ < kLongestKept);
  if (!asked || contents_->GetVisibility() != content::Visibility::VISIBLE) {
    LetGo();
    return;
  }
  const base::TimeDelta longest = ours ? kLongestPlace : kLongestBack;
  if (!shot_.drawsNothing() && shot_of_ == before) {
    CoverPlace(longest);
  } else if (taking_ == before ||
             TakeShot(base::DoNothing(), kLongestPlaceShot, before)) {
    awaits_ = longest;
  } else {
    LetGo();
  }
}

void Tab::LetGo() {
  HoldFrames(contents_->GetPrimaryMainFrame(), false);
}

std::optional<base::TimeDelta> Tab::Took() {
  taking_ = GURL();
  return std::exchange(awaits_, std::nullopt);
}

void Tab::Resume() {
  for (base::OnceClosure& wait : std::exchange(waits_, {})) {
    std::move(wait).Run();
  }
}

void Tab::CoverPlace(base::TimeDelta longest) {
  motion_ = wanted_;
  covers_ = true;
  Changed(EngineMotion);
  if (InBack()) {
    shot_ = SkBitmap();
  }
  covered_.Start(FROM_HERE, longest,
                 base::BindOnce(&Tab::Drawn, base::Unretained(this)));
  settles_.Start(FROM_HERE, kSettle,
                 base::BindOnce(&Tab::LetGo, base::Unretained(this)));
}

void Tab::Drawn() {
  if (std::exchange(awaits_, std::nullopt)) {
    LetGo();
  }
  if (std::exchange(covers_, false)) {
    covered_.Stop();
    Changed(EnginePainted);
  }
}

void Tab::MovesInPlace() {
  awaits_.reset();
  LetGo();
  if (std::exchange(covers_, false)) {
    covered_.Stop();
    motion_ = "none";
    Changed(EngineMotion);
  }
}

bool Tab::TakeShot(base::OnceClosure resume,
                   base::TimeDelta longest,
                   const GURL& shows) {
  content::RenderWidgetHostView* view = contents_->GetRenderWidgetHostView();
  if (Hidden() || !view || view->GetVisibleViewportSize().IsEmpty() ||
      contents_->GetVisibility() != content::Visibility::VISIBLE ||
      !IsWeb(contents_->GetLastCommittedURL())) {
    return false;
  }
  taking_ = shows.is_empty() ? contents_->GetLastCommittedURL() : shows;
  auto [taken, late] = base::SplitOnceCallback(std::move(resume));
  auto once = base::MakeRefCounted<base::RefCountedData<bool>>(false);
  view->CopyFromSurface(
      gfx::Rect(), gfx::Size(), longest,
      base::BindOnce(
          [](base::WeakPtr<Tab> tab,
             scoped_refptr<base::RefCountedData<bool>> once, const GURL& of,
             content::WeakDocumentPtr page, base::OnceClosure resume,
             const content::CopyFromSurfaceResult& copied) {
            if (std::exchange(once->data, true)) {
              return;
            }
            content::RenderFrameHost* frame = page.AsRenderFrameHostIfValid();
            const std::optional<base::TimeDelta> awaits =
                tab ? tab->Took() : std::nullopt;
            if (tab && copied.has_value() && !tab->Hidden() && frame &&
                frame->IsInPrimaryMainFrame()) {
              tab->shot_ = copied->bitmap;
              tab->shot_of_ = of;
              tab->shot_at_ = base::TimeTicks::Now();
              if (InBack()) {
                TellShot(IdOf(tab->contents_.get()), tab->shot_);
              }
              tab->shot_over_.Start(FROM_HERE, kLongestKept,
                                    base::BindOnce(&Tab::DropShot, tab));
              if (awaits) {
                tab->CoverPlace(*awaits);
              }
            } else if (awaits) {
              tab->LetGo();
            }
            if (tab) {
              tab->Resume();
            }
            std::move(resume).Run();
          },
          weak_.GetWeakPtr(), once, taking_,
          contents_->GetPrimaryMainFrame()->GetWeakDocumentPtr(),
          std::move(taken)));
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<Tab> tab,
             scoped_refptr<base::RefCountedData<bool>> once,
             base::OnceClosure resume) {
            if (!std::exchange(once->data, true)) {
              if (tab && tab->Took()) {
                tab->LetGo();
              }
              if (tab) {
                tab->Resume();
              }
              std::move(resume).Run();
            }
          },
          weak_.GetWeakPtr(), once, std::move(late)),
      longest);
  return true;
}

void Tab::Guard(const GURL& url) {
  using Policy = blink::mojom::WebRtcIpHandlingPolicy;
  const bool secret = contents_->GetBrowserContext()->IsOffTheRecord();
  const GURL here = contents_->GetPrimaryMainFrame()
                        ->GetLastCommittedOrigin()
                        .GetTupleOrPrecursorTupleIfOpaque()
                        .GetURL();
  Policy policy = Routes::Get().Has(url, secret) ||
                          Routes::Get().Has(here, secret)
                      ? Policy::kDisableNonProxiedUdp
                  : secret ? Policy::kDefaultPublicInterfaceOnly
                           : Policy::kDefault;
  if (Addons::Serves(contents_->GetBrowserContext())) {
    policy = std::max(policy, blink::ToWebRTCIPHandlingPolicy(CallPaths()));
  }
  blink::RendererPreferences* preferences = contents_->GetMutableRendererPrefs();
  if (preferences->webrtc_ip_handling_policy != policy) {
    preferences->webrtc_ip_handling_policy = policy;
    contents_->SyncRendererPrefs();
  }
}

void Tab::DidStartNavigation(content::NavigationHandle* handle) {
  WatchRest(contents_.get());
  if (handle->IsInPrimaryMainFrame() && !handle->IsRendererInitiated()) {
    pestered_ = 0;
  }
  if (handle->IsInPrimaryMainFrame() &&
      handle->GetReloadType() != content::ReloadType::NONE) {
    keeping_ = 0;
  }
  if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument() &&
      Routes::Get().Has(
          handle->GetURL(),
          contents_->GetBrowserContext()->IsOffTheRecord())) {
    Guard(handle->GetURL());
  }
  if (KeepsShots() && handle->IsInPrimaryMainFrame() &&
      (!handle->IsSameDocument() || !handle->IsRendererInitiated()) &&
      handle->GetReloadType() == content::ReloadType::NONE) {
    if (handle->IsSameDocument()) {
      HoldFrames(contents_->GetPrimaryMainFrame(), true);
    }
    if (!Fresh()) {
      TakeShot(base::DoNothing(), kLongestPlaceShot);
    }
  }
}

void Tab::Listen(content::GlobalRenderFrameHostId frame,
                 mojo::PendingAssociatedReceiver<mojom::Arrivals> receiver) {
  Heard().Add(std::make_unique<Arrivals>(frame), std::move(receiver));
}

void Tab::DropShot() {
  shot_ = SkBitmap();
}

void Tab::Picture(int width, void* context, EngineImageDone done) {
  content::RenderWidgetHostView* view = contents_->GetRenderWidgetHostView();
  const gfx::Size size =
      view ? view->GetVisibleViewportSize() : gfx::Size();
  if (size.IsEmpty() || width <= 0 || Hidden()) {
    done(context, {});
    return;
  }
  const int wide = std::min(width, 4 * size.width());
  view->CopyFromSurface(
      gfx::Rect(),
      gfx::Size(wide, std::max(1, wide * size.height() / size.width())),
      base::Seconds(3),
      base::BindOnce(
          [](void* context, EngineImageDone done,
             const content::CopyFromSurfaceResult& copied) {
            GiveImage(context, done,
                      copied.has_value() ? copied->bitmap : SkBitmap());
          },
          base::Unretained(context), base::Unretained(done)));
}

void Tab::Image(const GURL& url,
                int size,
                void* context,
                EngineImageDone done) {
  if ((!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs(url::kDataScheme)) ||
      size <= 0) {
    done(context, {});
    return;
  }
  contents_->DownloadImage(
      url, true, gfx::Size(size, size), 0, false,
      base::BindOnce(
          [](int size, void* context, EngineImageDone done, int id, int status,
             const GURL& url, const std::vector<SkBitmap>& bitmaps,
             const std::vector<gfx::Size>& sizes) {
            const SkBitmap* best = nullptr;
            for (const SkBitmap& one : bitmaps) {
              if (!best ||
                  (best->width() < size ? one.width() > best->width()
                                        : one.width() >= size &&
                                              one.width() < best->width())) {
                best = &one;
              }
            }
            GiveImage(context, done, best ? *best : SkBitmap());
          },
          size, base::Unretained(context), base::Unretained(done)));
}

bool Tab::SavePage(const base::FilePath& file) {
  if (!file.IsAbsolute() || file.ReferencesParent() || Hidden()) {
    return false;
  }
  if (file.MatchesExtension(".mhtml")) {
    contents_->GenerateMHTML(content::MHTMLGenerationParams(file),
                             base::DoNothing());
    return true;
  }
  return contents_->SavePage(
      file,
      file.RemoveExtension().InsertBeforeExtensionASCII("_files"),
      content::SAVE_PAGE_TYPE_AS_COMPLETE_HTML);
}

std::string Tab::History() {
  content::NavigationController& history = contents_->GetController();
  const bool secret = contents_->GetBrowserContext()->IsOffTheRecord();
  base::ListValue pages;
  int at = 0;
  for (int i = 0; i < history.GetEntryCount(); ++i) {
    content::NavigationEntry* entry = history.GetEntryAtIndex(i);
    if (entry->IsInitialEntry() || !IsWeb(entry->GetURL())) {
      continue;
    }
    if (i <= history.GetLastCommittedEntryIndex()) {
      at = static_cast<int>(pages.size());
    }
    auto page = base::DictValue()
                    .Set("address", entry->GetURL().spec())
                    .Set("title", entry->GetTitle())
                    .Set("posted", entry->GetHasPostData());
    if (!secret) {
      page.Set("state",
               base::Base64Encode(entry->GetPageState().ToEncodedData()));
    }
    pages.Append(std::move(page));
  }
  if (pages.empty()) {
    return std::string();
  }
  auto saved =
      base::DictValue().Set("at", at).Set("pages", std::move(pages));
  if (!secret) {
    for (const auto& [space, memory] :
         history.GetSessionStorageNamespaceMap()) {
      if (space == contents_->GetPrimaryMainFrame()
                       ->GetStoragePartition()
                       ->GetConfig()) {
        memory->SetShouldPersist(true);
        saved.Set("memory", memory->id());
      }
    }
  }
  return base::WriteJson(saved).value_or(std::string());
}

bool Tab::Restore(std::string_view text) {
  content::NavigationController& history = contents_->GetController();
  std::optional<base::DictValue> saved =
      base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC);
  const base::ListValue* pages = saved ? saved->FindList("pages") : nullptr;
  if (!pages || pages->empty() || pages->size() > kMostPages ||
      history.GetPendingEntry() ||
      !history.GetLastCommittedEntry()->IsInitialEntry()) {
    return false;
  }
  auto places = content::NavigationEntryRestoreContext::Create();
  std::vector<std::unique_ptr<content::NavigationEntry>> entries;
  for (const base::Value& value : *pages) {
    const base::DictValue* page = value.GetIfDict();
    const std::string* address = page ? page->FindString("address") : nullptr;
    const std::string* title = page ? page->FindString("title") : nullptr;
    const GURL url(address ? *address : std::string());
    if (!IsWeb(url)) {
      return false;
    }
    auto entry = content::NavigationController::CreateNavigationEntry(
        url, content::Referrer(), std::nullopt, std::nullopt,
        ui::PAGE_TRANSITION_RELOAD, false, std::string(),
        contents_->GetBrowserContext(), nullptr);
    entry->SetPageState(StateOf(url, page->FindString("state")), places.get());
    entry->SetTitle(base::UTF8ToUTF16(title ? *title : std::string()));
    entry->SetHasPostData(page->FindBool("posted").value_or(false));
    entries.push_back(std::move(entry));
  }
  history.Restore(std::clamp(saved->FindInt("at").value_or(0), 0,
                             static_cast<int>(entries.size()) - 1),
                  content::RestoreType::kRestored, &entries);
  if (contents_->GetVisibility() == content::Visibility::VISIBLE) {
    history.LoadIfNecessary();
  }
  Changed(EngineAddress | EngineTitle | EngineHistory);
  return true;
}

void Tab::ShowBadge(std::string text) {
  if (badge_ != text) {
    badge_ = std::move(text);
    Changed(EngineBadge);
  }
}

void Tab::MediaSessionCreated(content::MediaSession* session) {
  media_ = std::make_unique<Media>(
      session,
      base::BindRepeating(&Tab::Changed, base::Unretained(this), EngineMedia));
}

void Tab::LoadProgressChanged(double progress) {
  Changed(EngineProgress);
}

void Tab::OnCapabilityTypesChanged(
    content::WebContentsCapabilityType type,
    bool used) {
  Changed(EngineCapture);
}

void Tab::MediaPictureInPictureChanged(bool on) {
  Changed(EngineMedia);
}

void Tab::NavigationEntryCommitted(
    const content::LoadCommittedDetails& details) {
  Changed(EngineHistory);
}

void Tab::NavigationListPruned(const content::PrunedDetails& details) {
  Changed(EngineHistory);
}

void Tab::NavigationEntriesDeleted() {
  Changed(EngineHistory);
}

void Tab::Search(std::string_view text, bool forward, bool again) {
  if (text.empty()) {
    StopSearch();
    return;
  }
  auto options = blink::mojom::FindOptions::New();
  options->forward = forward;
  options->new_session = !again;
  contents_->Find(base::UTF8ToUTF16(text), std::move(options), false,
                  [this](int request) { search_ = request; });
}

bool Tab::Pick(bool on) {
  if (on && locked_) {
    return false;
  }
  picking_ = on ? std::make_unique<Picking>(this) : nullptr;
  return true;
}

void Tab::Lock(bool on) {
  locked_ = on;
  if (on) {
    Tools::Close(contents_.get());
    Mate::Join(contents_.get(), false);
    Addons::Hide(contents_.get());
  }
}

void Tab::Afresh(bool barred) {
  content::NavigationController& history = contents_->GetController();
  content::NavigationEntry* entry = history.GetLastCommittedEntry();
  const bool failed = problem_ == net::ERR_PROXY_CONNECTION_FAILED ||
                      problem_ == net::ERR_SOCKS_CONNECTION_FAILED ||
                      problem_ == net::ERR_SOCKS_CONNECTION_HOST_UNREACHABLE ||
                      problem_ == net::ERR_TUNNEL_CONNECTION_FAILED ||
                      problem_ == net::ERR_PROXY_AUTH_UNSUPPORTED;
  if (content::NavigationEntry* pending = history.GetPendingEntry()) {
    const GURL next = pending->GetURL();
    if (!barred && Routes::Get().Has(
                       next, contents_->GetBrowserContext()->IsOffTheRecord())) {
      contents_->Stop();
      Load(next.spec());
    }
    return;
  }
  if (!entry || entry->IsInitialEntry() || (barred && !failed)) {
    return;
  }
  if (failed || entry->GetHasPostData()) {
    history.Reload(content::ReloadType::NORMAL, true);
  } else {
    turns_.Start(FROM_HERE, kSettled,
                 base::BindOnce(
                     &Tab::Turn, base::Unretained(this),
                     contents_->GetPrimaryMainFrame()->GetWeakDocumentPtr()));
  }
}

bool Tab::Pesters() {
  if (touched_at_ >= pestered_at_) {
    pestered_ = 0;
  }
  pestered_at_ = base::TimeTicks::Now();
  const bool wished =
      !touched_at_.is_null() && pestered_at_ - touched_at_ < kWished;
  return ++pestered_ > (wished ? kMostWished : kMostUnasked);
}

void Tab::Turn(content::WeakDocumentPtr page) {
  content::RenderFrameHost* frame = page.AsRenderFrameHostIfValid();
  content::NavigationController& history = contents_->GetController();
  if (frame && frame->IsInPrimaryMainFrame() && !history.GetPendingEntry()) {
    history.SetNeedsReload();
    history.LoadIfNecessary();
  }
}

Visited* Tab::Visits() {
  return static_cast<Profile*>(contents_->GetBrowserContext())->visited();
}

void Tab::ReadyToCommitNavigation(content::NavigationHandle* handle) {
  Dress(handle);
  if (Visited* visited = Visits()) {
    visited->Committing(handle);
  }
  if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument()) {
    Guard(handle->GetURL());
    content::NavigationEntry* entry = handle->GetNavigationEntry();
    words_ = entry && HoldsWords(entry->GetPageState());
  }
}

void Tab::DidFirstVisuallyNonEmptyPaint() {
  Changed(EnginePainted);
}

void Tab::OnCookiesAccessed(content::NavigationHandle* handle,
                            const content::CookieAccessDetails& details) {
  if (handle->IsInPrimaryMainFrame() && Drops(details)) {
    dropped_ = handle->GetNavigationId();
  }
}

void Tab::OnCookiesAccessed(content::RenderFrameHost* frame,
                            const content::CookieAccessDetails& details) {
  if (frame->IsInPrimaryMainFrame() &&
      details.source ==
          content::CookieAccessDetails::Source::kNavigation &&
      Drops(details)) {
    reopens_ = false;
    Changed(EngineAddress);
  }
}

void KeepZoom(content::WebContents* contents,
              const GURL& before,
              bool failed) {
  const double zoom = content::HostZoomMap::GetZoomLevel(contents);
  if (contents->GetVisibility() != content::Visibility::VISIBLE &&
      (failed ||
       content::HostZoomMap::GetForWebContents(contents)
               ->GetZoomLevelForHostAndScheme(
                   before.GetScheme(), net::GetHostOrSpecFromURL(before)) !=
           zoom)) {
    content::HostZoomMap::SetZoomLevel(contents, zoom);
  }
}

void Tab::Asked(content::NavigationHandle* handle) {
  Tab* tab = Find(IdOf(handle->GetWebContents()));
  if (!tab || !handle->IsRendererInitiated()) {
    return;
  }
  const GURL& url = handle->GetURL();
  tab->insists_ = !handle->HasUserGesture() ||
                  (!tab->asked_at_.is_null() &&
                   tab->asked_at_ >= tab->touched_at_);
  tab->repeated_ = tab->unanswered_ && tab->asked_for_ == url;
  tab->asked_for_ = url;
  tab->unanswered_ = true;
  tab->asked_at_ = base::TimeTicks::Now();
}

std::vector<EngineTab> Tab::Ids() {
  std::vector<EngineTab> ids;
  for (const auto& [id, tab] : Tabs()) {
    ids.push_back(id);
  }
  return ids;
}

void Tab::Answered(content::WebContents* contents, bool yes) {
  if (Tab* tab = Find(IdOf(contents))) {
    tab->unanswered_ = false;
    if (yes) {
      tab->asked_at_ = base::TimeTicks();
    }
  }
}

bool Tab::Pesters(content::NavigationHandle* handle) const {
  return handle->IsRendererInitiated() && insists_ && !asked_at_.is_null() &&
         asked_at_ >= touched_at_ &&
         !(unanswered_ && !repeated_ && handle->GetURL() == asked_for_);
}

void Tab::DidFinishLoad(content::RenderFrameHost* frame, const GURL& url) {
  if (frame->IsInPrimaryMainFrame() && !frame->IsErrorDocument() &&
      !contents_->GetBrowserContext()->IsOffTheRecord() && AheadAllowed() &&
      network::IsUrlPotentiallyTrustworthy(frame->GetLastCommittedURL())) {
    frame->GetPage().GetManifest(base::DoNothing());
  }
}

void Tab::DidGetUserInteraction(const blink::WebInputEvent& event) {
  touched_at_ = base::TimeTicks::Now();
  const bool clicked =
      event.GetType() == blink::WebInputEvent::Type::kMouseDown &&
      static_cast<const blink::WebMouseEvent&>(event).button ==
          blink::WebPointerProperties::Button::kLeft;
  if (clicked || event.GetType() == blink::WebInputEvent::Type::kTouchStart ||
      (event.GetType() == blink::WebInputEvent::Type::kRawKeyDown &&
       Presses(static_cast<const blink::WebKeyboardEvent&>(event)))) {
    pressed_at_ = touched_at_;
  }
  if (clicked && KeepsShots() && hover_.is_valid() &&
      url::IsSameOriginWith(hover_, contents_->GetLastCommittedURL())) {
    TakeShot(base::DoNothing(), kLongestPlaceShot);
  }
}

void Tab::AskAgain(content::WeakDocumentPtr page) {
  content::RenderFrameHost* frame = page.AsRenderFrameHostIfValid();
  if (frame && frame->IsInPrimaryMainFrame() && touched_at_ < arrived_at_ &&
      !contents_->GetController().GetPendingEntry()) {
    ++rescues_;
    contents_->GetController().Reload(
        rescues_ > 1 ? content::ReloadType::BYPASSING_CACHE
                     : content::ReloadType::NORMAL,
        false);
  }
}

void Tab::ResourceLoadComplete(content::RenderFrameHost* frame,
                               const content::GlobalRequestID& request,
                               const GURL& url,
                               const blink::mojom::ResourceLoadInfo& info) {
  if (!old_ || !frame->IsInPrimaryMainFrame() ||
      info.request_destination !=
          network::mojom::RequestDestination::kStyle) {
    return;
  }
  if (info.http_status_code >= 400 || Refused(info.net_error)) {
    old_ = false;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Tab::AskAgain, weak_.GetWeakPtr(),
                                  frame->GetWeakDocumentPtr()));
  }
}

void Tab::DidFinishNavigation(content::NavigationHandle* handle) {
  if (Visited* visited = Visits()) {
    visited->Committed(handle);
  }
  if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument()) {
    Forget(std::exchange(waiting_, 0));
  }
  const std::vector<std::string> shield = Shield::Mark(handle);
  if (handle->HasCommitted() && !handle->IsSameDocument() &&
      (handle->IsInPrimaryMainFrame() ||
       std::ranges::contains(shield, "capture")) &&
      Hidden()) {
    StopCapture(id_, true);
    StopMirrors(id_);
  }
  if (handle->IsInPrimaryMainFrame() && handle->IsSameDocument()) {
    ChangedInPlace(handle);
    return;
  }
  if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted()) {
    return;
  }
  covered_.Stop();
  covers_ = false;
  awaits_.reset();
  Guard(handle->GetURL());
  KeepZoom(contents_.get(), handle->GetPreviousPrimaryMainFrameURL(),
           problem_ != 0);
  ahead_.Arrived();
  LeaveQuestions(id_);
  LeavePicks(contents_.get());
  ArriveRest(contents_.get());
  locked_ = Addons::Relocks(handle);
  problem_ = handle->IsErrorPage() ? handle->GetNetErrorCode() : 0;
  if (!handle->IsRendererInitiated()) {
    asked_at_ = base::TimeTicks();
  }
  status_ = handle->GetResponseHeaders()
                ? handle->GetResponseHeaders()->response_code()
                : 0;
  const int keeping = std::exchange(keeping_, 0);
  kept_.reset();
  if (keeping && !handle->IsErrorPage() && handle->WasResponseCached() &&
      handle->GetNavigationEntry() && handle->GetResponseHeaders() &&
      handle->GetNavigationEntry()->GetUniqueID() == keeping) {
    kept_ = handle->GetResponseHeaders()->GetDateValue().value_or(
        seen_at_.is_null() ? base::Time::Now() : seen_at_);
  }
  const bool reloaded = handle->GetReloadType() != content::ReloadType::NONE;
  if (!reloaded) {
    rescues_ = 0;
  }
  old_ = !kept_ && !handle->IsErrorPage() && !handle->IsPost() &&
         !handle->IsServedFromBackForwardCache() &&
         (reloaded ? rescues_ == 1 : handle->WasResponseCached()) && !words_;
  arrived_at_ = base::TimeTicks::Now();
  reopens_ = !handle->IsErrorPage() && !handle->IsPost() &&
             handle->GetRedirectChain().size() < 2 &&
             dropped_ != handle->GetNavigationId() &&
             handle->GetResponseHeaders() &&
             handle->GetResponseHeaders()->response_code() == 200 &&
             !contents_->GetBrowserContext()->IsOffTheRecord();
  shield_ = base::JoinString(shield, ",");
  if (!handle->IsSameOrigin()) {
    ShowBadge(std::string());
  }
  const net::HttpResponseHeaders* headers = handle->GetResponseHeaders();
  KeepGiven(handle);
  wanted_ = headers ? Moving(headers->GetNormalizedHeader("Page-Motion")
                                 .value_or(std::string()))
                    : std::string();
  motion_ = wanted_;
  if (motion_.empty() && (MovesItself(handle->GetNavigationId()) ||
                          handle->GetReloadType() != content::ReloadType::NONE)) {
    motion_ = "none";
  }
  Changed(EngineProblem | EngineShield | EngineMotion);
}

void DropScripts() {
  Scripts().clear();
  Places().clear();
}

void Tab::CatchUp() {
  contents_->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [this](content::RenderFrameHost* frame) {
        if (frame->IsDOMContentLoaded()) {
          RunScripts(frame, false);
        }
      });
}

void Tab::DOMContentLoaded(content::RenderFrameHost* frame) {
  RunScripts(frame, true);
}

void Tab::RunScripts(content::RenderFrameHost* frame, bool again) {
  if (!frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() || locked_ ||
      frame->IsErrorDocument()) {
    return;
  }
  if (again && !Had::GetOrCreateForCurrentDocument(frame)->Begin()) {
    return;
  }
  const bool secret = frame->GetBrowserContext()->IsOffTheRecord();
  for (const auto& [id, script] : Scripts()) {
    if ((script.frames || frame->IsInPrimaryMainFrame()) &&
        (script.secret || !secret) &&
        (Had::GetOrCreateForCurrentDocument(frame)->Add(id) || again)) {
      if (Places().size() > kMostPlaces) {
        std::erase_if(Places(), [](const auto& entry) {
          return !entry.second.frame.AsRenderFrameHostIfValid();
        });
      }
      const EngineRequest page = NextRequest();
      Places().emplace(page, Place{frame->GetWeakDocumentPtr(), id});
      frame->ExecuteJavaScriptInIsolatedWorld(
          script.code, base::BindOnce(&Said, page), kWorld);
    }
  }
}

bool Tab::HandleKeyboardEvent(content::WebContents* source,
                              const input::NativeWebKeyboardEvent& event) {
  return PassKey(id_, web_contents(), event);
}

void Tab::PrintCrossProcessSubframe(content::WebContents* contents,
                                    const gfx::Rect& rect,
                                    int cookie,
                                    content::RenderFrameHost* frame) const {
  if (auto* client =
          printing::PrintCompositeClient::FromWebContents(contents)) {
    client->PrintCrossProcessSubframe(rect, cookie, frame);
  }
}

void Tab::StopSearch() {
  contents_->StopFinding(content::STOP_FIND_ACTION_KEEP_SELECTION);
  search_ = matches_ = match_ = 0;
  Changed(EngineMatches);
}

void Tab::DidReceiveFindReply(int request,
                              int count,
                              const gfx::Rect& selection,
                              int current,
                              bool final_update) {
  if (request != search_) {
    return;
  }
  if (count >= 0) {
    matches_ = count;
  }
  if (current >= 0) {
    match_ = current;
  }
  Changed(EngineMatches);
}

void Tab::Changed(uint32_t changes) {
  if (Find(id_) == this) {
    Host().changed(id_, changes);
  }
}

content::WebContents* Tab::OpenURLFromTab(
    content::WebContents* source,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)> callback) {
  content::WebContents* target = source;
  if (params.disposition != WindowOpenDisposition::kCurrentTab) {
    if (params.is_renderer_initiated) {
      const bool meant =
          params.user_gesture &&
          params.triggering_event_info !=
              blink::mojom::TriggeringEventInfo::kFromUntrustedEvent &&
          touched_at_ > opened_for_ &&
          base::TimeTicks::Now() - touched_at_ < kMeant;
      if (!meant && !Client::Get()->MayOpen(
                        params.initiator_origin.value_or(url::Origin()))) {
        PopupBlocked(params.url);
        return nullptr;
      }
      opened_for_ = touched_at_;
    }
    EngineTab id =
        OpenIn(source->GetPrimaryMainFrame()->GetStoragePartition()->GetConfig(),
               source->GetBrowserContext());
    const EngineOpening how =
        HowTo(params.disposition, blink::mojom::WindowFeatures(),
              params.user_gesture);
    if (!Host().opened(id_, id, &how)) {
      Close(id);
      return nullptr;
    }
    Tab* tab = Find(id);
    if (!tab) {
      return nullptr;
    }
    target = tab->contents_.get();
  }
  base::WeakPtr<content::NavigationHandle> navigation =
      target->GetController().LoadURLWithParams(
          content::NavigationController::LoadURLParams(params));
  if (callback && navigation) {
    std::move(callback).Run(*navigation);
  }
  return target;
}

content::WebContents* Tab::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> contents,
    const GURL& url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& features,
    bool clicked,
    bool* blocked) {
  Tools* tools = Tools::FromWebContents(contents_.get());
  if (tools && url.host() == kToolsHost) {
    return tools->Stage(std::move(contents));
  }
  using Floats = content::PictureInPictureWindowController;
  const bool floats =
      disposition == WindowOpenDisposition::kNewPictureInPicture;
  if (floats) {
    Floats::GetOrCreateDocumentPictureInPictureController(contents_.get())
        ->Close(true);
  }
  EngineOpening how = HowTo(disposition, features, clicked);
  if (const auto& wanted = contents->GetPictureInPictureOptions()) {
    how.width = static_cast<int32_t>(std::min<uint64_t>(wanted->width, 9999));
    how.height = static_cast<int32_t>(std::min<uint64_t>(wanted->height, 9999));
  }
  EngineTab id = Adopt(std::move(contents));
  if (!Host().opened(id_, id, &how)) {
    Close(id);
    if (blocked) {
      *blocked = true;
    }
    return nullptr;
  }
  Tab* tab = Find(id);
  if (!tab) {
    return nullptr;
  }
  if (floats) {
    auto* window =
        Floats::GetOrCreateDocumentPictureInPictureController(contents_.get());
    window->SetChildWebContents(tab->contents_.get());
    window->Show();
  }
  return tab->contents_.get();
}

void Tab::ActivateContents(content::WebContents* source) {
  Changed(EngineAttention);
}

void Tab::RendererUnresponsive(content::WebContents* source,
                               content::RenderWidgetHost* widget,
                               base::RepeatingClosure wait) {
  wait.Run();
  if (!std::exchange(stuck_, true)) {
    Changed(EngineStuck);
  }
}

void Tab::RendererResponsive(content::WebContents* source,
                             content::RenderWidgetHost* widget) {
  if (std::exchange(stuck_, false)) {
    Changed(EngineStuck);
  }
}

bool Tab::ShouldAllowRendererInitiatedCrossProcessNavigation(bool outermost) {
  return !outermost || Addons::MayLeave(contents_.get());
}

bool Tab::ShowRepostFormWarningDialog(content::WebContents* source) {
  Ask(id_, EngineAskRepost, SiteOf(contents_->GetPrimaryMainFrame()), "",
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> contents, bool yes,
             const std::string&) {
            if (!contents) {
              return;
            }
            if (yes) {
              contents->GetController().ContinuePendingReload();
            } else {
              contents->GetController().CancelPendingReload();
            }
          },
          contents_->GetWeakPtr()));
  return true;
}

void Tab::RegisterProtocolHandler(content::RenderFrameHost* frame,
                                  const std::string& protocol,
                                  const GURL& url,
                                  bool clicked) {
  if (clicked && frame->IsInPrimaryMainFrame()) {
    Ask(id_, EngineAskHandler, SiteOf(frame), Joined({protocol, url.spec()}),
        base::DoNothing());
  }
}

std::unique_ptr<content::EyeDropper> Tab::OpenEyeDropper(
    content::RenderFrameHost* frame,
    content::EyeDropperListener* listener) {
  return MakeDropper(listener);
}

bool Tab::IsBackForwardCacheSupported(content::WebContents& contents) {
  return true;
}

content::PictureInPictureResult Tab::EnterPictureInPicture(
    content::WebContents* contents) {
  return Hidden() ? content::PictureInPictureResult::kNotSupported
                  : content::PictureInPictureResult::kSuccess;
}

void Tab::ExitPictureInPicture() {
  content::PictureInPictureWindowController::
      GetOrCreateVideoPictureInPictureController(contents_.get())
          ->Close(false);
}

void Tab::ResizeDueToAutoResize(content::WebContents* source,
                                const gfx::Size& size) {
  size_ = size;
  Changed(EngineSize);
}

void Tab::NavigationStateChanged(content::WebContents* source,
                                 content::InvalidateTypes changes) {
  uint32_t changed = 0;
  if (changes & content::INVALIDATE_TYPE_URL) {
    changed |= EngineAddress;
  }
  if (changes & content::INVALIDATE_TYPE_TITLE) {
    changed |= EngineTitle;
  }
  if (changes & content::INVALIDATE_TYPE_LOAD) {
    changed |= EngineLoading;
  }
  if (changed) {
    Changed(changed);
  }
}

void Tab::VisibleSecurityStateChanged(content::WebContents* source) {
  Changed(EngineSecurity);
}

void Tab::LoadingStateChanged(content::WebContents* source, bool show) {
  Changed(EngineLoading);
}

void Tab::BeforeUnloadFired(content::WebContents* source,
                            bool proceed,
                            bool* proceed_to_fire_unload) {
  *proceed_to_fire_unload = proceed && unsaved_.empty();
  if (unsaved_.empty()) {
    return;
  }
  Told(std::exchange(unsaved_, {}),
       !proceed || base::TimeTicks::Now() - unsaved_at_ > kPatience);
  if (std::exchange(leave_next_, false)) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&EngineDo, id_, EngineLeave));
  }
}

void Tab::Unsaved(base::OnceCallback<void(bool)> done) {
  if (unsaved_.empty() &&
      (leaving_ || contents_->IsCrashed() || contents_->WasDiscarded() ||
       !contents_->NeedToFireBeforeUnload())) {
    std::move(done).Run(false);
    return;
  }
  unsaved_.push_back(std::move(done));
  if (unsaved_.size() > 1) {
    return;
  }
  Thaw();
  unsaved_at_ = base::TimeTicks::Now();
  contents_->DispatchBeforeUnload(true);
}

void Tab::Thaw() {
  if (std::exchange(frozen_, false)) {
    contents_->SetPageFrozen(false);
  }
}

void Tab::CloseContents(content::WebContents* source) {
  left_ = true;
  if (leaving_) {
    Left(id_);
    return;
  }
  CloseAndTell(id_);
}

void Tab::UpdateTargetURL(content::WebContents* source, const GURL& url) {
  if (hover_ != url) {
    hover_ = url;
    ahead_.Hover(url);
    Changed(EngineHover);
  }
}

bool Tab::HandleContextMenu(content::RenderFrameHost& frame,
                            const content::ContextMenuParams& params) {
  const std::string link = params.link_url.spec();
  const std::string image = params.src_url.spec();
  const std::string selection = base::UTF16ToUTF8(params.selection_text);
  const std::string misspelled = base::UTF16ToUTF8(params.misspelled_word);
  const std::string title = base::UTF16ToUTF8(params.link_text);
  const std::string address = params.is_subframe ? params.frame_url.spec() : "";
  std::vector<std::string> words;
#if BUILDFLAG(IS_MAC)
  for (const std::u16string& word : Corrections(params.misspelled_word)) {
    words.push_back(base::UTF16ToUTF8(word));
  }
#endif
  const std::string suggestions = Joined(words);
  const std::string addons = MenuFor(&frame, params);
  menu_frame_ = frame.GetWeakDocumentPtr();
  menu_at_ = gfx::Point(params.x, params.y);
  menu_image_ = params.src_url;
  EngineMenu menu = {params.x,
                     params.y,
                     Text(link),
                     Text(image),
                     Text(selection),
                     Text(misspelled),
                     Text(suggestions),
                     Text(title),
                     Text(address),
                     KindOf(params.media_type),
                     CanOf(params),
                     params.is_editable,
                     Text(addons)};
  Host().menu(id_, &menu);
  return true;
}

content::JavaScriptDialogManager* Tab::GetJavaScriptDialogManager(
    content::WebContents* source) {
  return this;
}

void Tab::EnumerateDirectory(
    content::WebContents* contents,
    scoped_refptr<content::FileSelectListener> listener,
    const base::FilePath& path) {
  GiveFolder(std::move(listener), path);
}

void Tab::RunFileChooser(content::RenderFrameHost* frame,
                         scoped_refptr<content::FileSelectListener> listener,
                         const blink::mojom::FileChooserParams& params) {
  using Mode = blink::mojom::FileChooserParams::Mode;
  const Mode mode = params.mode;
  if (mode != Mode::kOpen && mode != Mode::kOpenMultiple &&
      mode != Mode::kUploadFolder) {
    listener->FileSelectionCanceled();
    return;
  }
  std::string detail = mode == Mode::kOpenMultiple   ? "many"
                       : mode == Mode::kUploadFolder ? "folder"
                                                     : "one";
  for (const std::u16string& type : params.accept_types) {
    detail += "," + base::UTF16ToUTF8(type);
  }
  Ask(id_, EngineAskFiles, SiteOf(frame), Joined({detail}),
      base::BindOnce(
          [](scoped_refptr<content::FileSelectListener> listener, Mode mode,
             bool yes, const std::string& text) {
            if (yes && mode == Mode::kUploadFolder) {
              const base::FilePath folder(text);
              if (!folder.IsAbsolute() || folder.ReferencesParent()) {
                listener->FileSelectionCanceled();
                return;
              }
              GiveFolder(std::move(listener), folder);
              return;
            }
            std::vector<blink::mojom::FileChooserFileInfoPtr> files;
            for (const std::string& name :
                 base::SplitString(text, std::string_view("\0", 1),
                                   base::KEEP_WHITESPACE,
                                   base::SPLIT_WANT_NONEMPTY)) {
              base::FilePath path(name);
              if (path.IsAbsolute() && !path.ReferencesParent()) {
                files.push_back(
                    blink::mojom::FileChooserFileInfo::NewNativeFile(
                        blink::mojom::NativeFileInfo::New(
                            path, std::u16string(),
                            std::vector<std::u16string>())));
              }
            }
            if (!yes || files.empty() ||
                (mode == Mode::kOpen && files.size() > 1)) {
              listener->FileSelectionCanceled();
              return;
            }
            listener->FileSelected(std::move(files), base::FilePath(), mode);
          },
          std::move(listener), mode));
}

void Tab::EnterFullscreenModeForTab(
    content::RenderFrameHost* frame,
    const blink::mojom::FullscreenOptions& options) {
  fullscreen_ = true;
  Changed(EngineFullscreen);
}

void Tab::ExitFullscreenModeForTab(content::WebContents* contents) {
  fullscreen_ = false;
  Changed(EngineFullscreen);
}

bool Tab::IsFullscreenForTabOrPending(const content::WebContents* contents) {
  return fullscreen_;
}

void Tab::RequestPointerLock(content::WebContents* contents,
                             bool clicked,
                             bool last_unlocked_by_target) {
  contents->GotResponseToPointerLockRequest(
      (clicked && contents->HasRecentInteraction()) || last_unlocked_by_target
          ? blink::mojom::PointerLockResult::kSuccess
          : blink::mojom::PointerLockResult::kRequiresUserGesture);
}

void Tab::RequestMediaAccessPermission(
    content::WebContents* contents,
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {
  Capture(id_, contents, request, std::move(callback));
}

bool Tab::CheckMediaAccessPermission(content::RenderFrameHost* frame,
                                     const url::Origin& origin,
                                     blink::mojom::MediaStreamType type) {
  const bool audio = type == blink::mojom::MediaStreamType::DEVICE_AUDIO_CAPTURE;
  if (!audio && type != blink::mojom::MediaStreamType::DEVICE_VIDEO_CAPTURE) {
    return false;
  }
  return static_cast<Permissions*>(
             frame->GetBrowserContext()->GetPermissionControllerDelegate())
      ->Holds(frame, origin,
              audio ? blink::PermissionType::AUDIO_CAPTURE
                    : blink::PermissionType::VIDEO_CAPTURE);
}

void Tab::PrimaryMainFrameRenderProcessGone(base::TerminationStatus status) {
  if (Resting(contents_.get())) {
    return;
  }
  Changed(EngineCrash);
}

void Tab::OnAudioStateChanged(bool audible) {
  Changed(EngineAudio);
}

void Tab::DidUpdateAudioMutingState(bool muted) {
  Changed(EngineAudio);
}

void Tab::DidChangeThemeColor() {
  Changed(EngineColor);
}

void Tab::DidUpdateFaviconURL(
    content::RenderFrameHost* frame,
    const std::vector<blink::mojom::FaviconURLPtr>& candidates,
    blink::mojom::FaviconUpdateReason reason) {
  if (frame->IsInPrimaryMainFrame()) {
    Changed(EngineIcon);
  }
}

void Tab::RunJavaScriptDialog(content::WebContents* contents,
                              content::RenderFrameHost* frame,
                              content::JavaScriptDialogType type,
                              const std::u16string& message,
                              const std::u16string& text,
                              DialogClosedCallback callback,
                              bool* suppressed) {
  EngineQuestion question = EngineAskAlert;
  std::string detail = base::UTF16ToUTF8(message);
  if (type == content::JAVASCRIPT_DIALOG_TYPE_CONFIRM) {
    question = EngineAskConfirm;
  } else if (type == content::JAVASCRIPT_DIALOG_TYPE_PROMPT) {
    question = EngineAskPrompt;
    detail += std::string(1, '\0') + base::UTF16ToUTF8(text);
  }
  Ask(id_, question, SiteOf(frame), detail,
      base::BindOnce(
          [](DialogClosedCallback callback, bool yes,
             const std::string& text) {
            std::move(callback).Run(yes, base::UTF8ToUTF16(text));
          },
          std::move(callback)));
}

void Tab::RunBeforeUnloadDialog(content::WebContents* contents,
                                content::RenderFrameHost* frame,
                                bool reload,
                                DialogClosedCallback callback) {
  Ask(id_, EngineAskLeave, SiteOf(frame), reload ? "reload" : "leave",
      base::BindOnce(
          [](DialogClosedCallback callback, bool yes, const std::string&) {
            std::move(callback).Run(yes, std::u16string());
          },
          std::move(callback)));
}

void Tab::CancelDialogs(content::WebContents* contents, bool reset) {
  LeaveDialogs(id_);
}

}

EngineTab EngineOpen(bool secret) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* profile = engine::Client::Get()->profile(secret);
  return profile ? engine::Tab::Open(profile) : 0;
}

EngineTab EngineOpenAlone() {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  static uint64_t next = 1;
  content::BrowserContext* profile = engine::Client::Get()->profile(true);
  return profile
             ? engine::Tab::OpenIn(content::StoragePartitionConfig::Create(
                                       profile, "alone",
                                       base::NumberToString(next++), true),
                                   profile)
             : 0;
}

EngineTab EngineOpenSpace(EngineText name) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  const std::string_view space = engine::View(name);
  if (!profile || space.empty()) {
    return 0;
  }
  return engine::Tab::OpenIn(
      content::StoragePartitionConfig::Create(profile, "space", space, false),
      profile);
}

EngineTab EngineReopen(EngineText space, EngineText saved) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  if (!profile) {
    return 0;
  }
  const std::string_view name = engine::View(space);
  return engine::Tab::Reopen(
      name.empty()
          ? content::StoragePartitionConfig::CreateDefault(profile)
          : content::StoragePartitionConfig::Create(profile, "space", name,
                                                    false),
      profile, engine::View(saved));
}

void EngineClose(EngineTab tab) {
  if (engine::Tab::Find(tab)) {
    engine::Tab::Close(tab);
  }
}

void* EngineView(EngineTab tab) {
  return engine::NativeView(tab);
}

bool EngineLoadPlain(EngineTab tab, EngineText address) {
  const GURL url(engine::View(address));
  if (engine::Tab::Find(tab) && url.SchemeIs(url::kHttpScheme)) {
    engine::KeepPlain(tab, url);
  }
  return EngineLoad(tab, address);
}

bool EngineLoad(EngineTab tab, EngineText address) {
  engine::Tab* found = engine::Tab::Find(tab);
  return found && found->Load(engine::View(address));
}

void EngineExpect(EngineTab tab, EngineText address, int32_t times) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Expect(engine::View(address), times >= engine::kTimes);
  }
}

void EngineDo(EngineTab tab, EngineAction action) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Do(action);
  }
}

void EngineMenuDo(EngineTab tab, EngineMenuAction action) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->MenuDo(action);
  }
}

void EngineVolume(EngineTab tab, double volume) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    engine::Media::Volume(found->web_contents(), volume);
  }
}

void EngineSeek(EngineTab tab, double seconds) {
  engine::Tab* found = engine::Tab::Find(tab);
  if (found && std::isfinite(seconds) && seconds >= 0) {
    found->Thaw();
    engine::Media::Seek(found->web_contents(), seconds);
  }
}

void EngineShot(EngineTab tab, void* context, EngineShotDone done) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Shot(context, done);
  } else {
    done(context, nullptr);
  }
}

void EnginePicture(EngineTab tab,
                   int32_t width,
                   void* context,
                   EngineImageDone done) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Picture(width, context, done);
  } else {
    done(context, {});
  }
}

void EngineImage(EngineTab tab,
                 EngineText address,
                 int32_t size,
                 void* context,
                 EngineImageDone done) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Image(GURL(engine::View(address)), size, context, done);
  } else {
    done(context, {});
  }
}

bool EngineSavePage(EngineTab tab, EngineText file) {
  engine::Tab* found = engine::Tab::Find(tab);
  return found && found->SavePage(base::FilePath(engine::View(file)));
}

void EngineGo(EngineTab tab, int32_t steps) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    content::NavigationController& history =
        found->web_contents()->GetController();
    if (steps && history.CanGoToOffset(steps)) {
      history.GoToOffset(steps);
    }
  }
}

bool EngineRestore(EngineTab tab, EngineText history) {
  engine::Tab* found = engine::Tab::Find(tab);
  return found && found->Restore(engine::View(history));
}

void EngineZoom(EngineTab tab, double percent) {
  engine::Tab* found = engine::Tab::Find(tab);
  if (found && std::isfinite(percent)) {
    content::HostZoomMap::SetZoomLevel(
        found->web_contents(),
        blink::ZoomFactorToZoomLevel(std::clamp(percent, 25.0, 500.0) / 100));
  }
}

uint32_t EngineGet(EngineTab tab) {
  engine::Tab* found = engine::Tab::Find(tab);
  return found ? found->State() : 0;
}

size_t EngineTabs(char* out, size_t room) {
  base::ListValue all;
  engine::Tab::ForEach(base::BindRepeating(
      [](base::ListValue* all, content::WebContents* contents) {
        all->Append(
            base::DictValue()
                .Set("tab", base::NumberToString(
                                engine::Tab::IdOf(contents)))
                .Set("private",
                     contents->GetBrowserContext()->IsOffTheRecord())
                .Set("address", contents->GetLastCommittedURL().spec()));
      },
      base::Unretained(&all)));
  const std::string text = base::WriteJson(all).value_or(std::string());
  if (out) {
    text.copy(out, std::min(room, text.size()));
  }
  return text.size();
}

size_t EngineRead(EngineTab tab, EngineChange what, char* out, size_t room) {
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    return 0;
  }
  const std::string text = found->Read(what);
  if (out) {
    text.copy(out, std::min(room, text.size()));
  }
  return text.size();
}

void EngineFind(EngineTab tab, EngineText text, bool forward, bool again) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Search(engine::View(text), forward, again);
  }
}

void EngineFindStop(EngineTab tab) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->StopSearch();
  }
}

void EngineToolsColor(EngineTab tools, uint32_t color) {
  engine::Tab* tab = engine::Tab::Find(tools);
  engine::Tools* open =
      tab ? engine::Tools::FromWebContents(tab->web_contents()) : nullptr;
  if (open) {
    open->Color(color);
  }
}

void EngineToolsTell(EngineTab tools, EngineText text) {
  engine::Tab* tab = engine::Tab::Find(tools);
  engine::Tools* open =
      tab ? engine::Tools::FromWebContents(tab->web_contents()) : nullptr;
  if (open) {
    open->Tell(engine::View(text));
  }
}

void EngineToolsCorner(EngineTab tools, int32_t radius) {
  engine::Tab* tab = engine::Tab::Find(tools);
  engine::Tools* open =
      tab ? engine::Tools::FromWebContents(tab->web_contents()) : nullptr;
  if (open) {
    open->Corner(radius);
  }
}

void EngineToolsUnstage(EngineTab tools) {
  engine::Tab* tab = engine::Tab::Find(tools);
  engine::Tools* open =
      tab ? engine::Tools::FromWebContents(tab->web_contents()) : nullptr;
  if (open) {
    open->Unstage();
  }
}

EngineTab EngineInspect(EngineTab tab, int32_t x, int32_t y) {
  engine::Tab* found = engine::Tab::Find(tab);
  return found && !found->locked()
             ? engine::Tools::Open(found->web_contents(), x, y)
             : 0;
}

EngineRequest EngineAddScript(EngineText code, bool frames, bool secret) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string_view text = engine::View(code);
  if (text.empty()) {
    return 0;
  }
  const EngineRequest id = engine::NextRequest();
  engine::Scripts().emplace(
      id, engine::Script{base::UTF8ToUTF16(text), frames, secret});
  return id;
}

void EngineRemoveScript(EngineRequest script) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Scripts().erase(script);
}

void EngineRunScripts(void) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
    if (engine::Tab* tab = engine::Tab::Find(engine::Tab::IdOf(contents))) {
      tab->CatchUp();
    }
  }));
}

void EngineSay(EngineRequest page, EngineText code) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto found = engine::Places().find(page);
  if (found == engine::Places().end()) {
    return;
  }
  if (content::RenderFrameHost* frame =
          found->second.frame.AsRenderFrameHostIfValid()) {
    frame->ExecuteJavaScriptInIsolatedWorld(
        base::UTF8ToUTF16(engine::View(code)),
        base::BindOnce(
            [](EngineRequest page, base::Value value) {
              engine::Said(page, value.is_none() ? base::Value("")
                                                 : std::move(value));
            },
            page),
        engine::kWorld);
  } else {
    engine::Places().erase(found);
  }
}

void EngineLock(EngineTab tab, bool on) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->Lock(on);
  }
}

void EnginePrint(EngineTab tab) {
  engine::Tab* found = engine::Tab::Find(tab);
  if (engine::Printer* printer =
          found ? engine::Printer::FromWebContents(found->web_contents())
                : nullptr) {
    printer->Print();
  }
}

void EngineSave(EngineTab tab, EngineText address) {
  engine::Tab* found = engine::Tab::Find(tab);
  const GURL url(engine::View(address));
  if (found && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsBlob() ||
                url.SchemeIs(url::kDataScheme))) {
    content::WebContents* contents = found->web_contents();
    found->Wish();
    contents->SaveFrameWithHeaders(url, content::Referrer(), std::string(),
                                   std::u16string(),
                                   contents->GetPrimaryMainFrame(), true);
  }
}

void EngineReplace(EngineTab tab, EngineText word) {
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    found->web_contents()->ReplaceMisspelling(
        base::UTF8ToUTF16(engine::View(word)));
  }
}

void EngineUnsaved(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    done(context, {});
    return;
  }
  found->Unsaved(base::BindOnce(
      [](void* context, EngineTextDone done, bool yes) {
        done(context, engine::Text(yes ? "yes" : "no"));
      },
      base::Unretained(context), base::Unretained(done)));
}

void EngineSeen(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    done(context, {});
    return;
  }
  found->LookForKept(base::BindOnce(
      [](void* context, EngineTextDone done, engine::Seen how,
         base::Time when) {
        const std::string text =
            how == engine::Seen::kNot ? std::string() : engine::Dated(when);
        done(context, engine::Text(text));
      },
      base::Unretained(context), base::Unretained(done)));
}

void EngineRested(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    done(context, {});
    return;
  }
  engine::DateRest(
      found->web_contents(),
      base::BindOnce(
          [](void* context, EngineTextDone done, base::Time when) {
            const std::string text =
                when.is_null() ? std::string() : engine::Dated(when);
            done(context, engine::Text(text));
          },
          base::Unretained(context), base::Unretained(done)));
}

void EngineForgetRest(EngineTab tab) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (engine::Tab* found = engine::Tab::Find(tab)) {
    engine::ForgetRest(found->web_contents());
  }
}

void EngineLinkTo(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  content::RenderFrameHost* frame =
      found && !found->locked()
          ? found->web_contents()->GetPrimaryMainFrame()
          : nullptr;
  if (!frame || !frame->IsRenderFrameLive() ||
      !frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
    done(context, {});
    return;
  }
  engine::LinkTo(frame, base::BindOnce(
                            [](void* context, EngineTextDone done,
                               const std::string& text) {
                              done(context, engine::Text(text));
                            },
                            base::Unretained(context), base::Unretained(done)));
}
