#include "engine/profile.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/client_hints/browser/in_memory_client_hints_controller_delegate.h"
#include "components/download/public/common/download_danger_type.h"
#include "components/download/public/common/download_item.h"
#include "components/download/public/common/download_source.h"
#include "components/download/public/common/download_target_info.h"
#include "components/keyed_service/content/browser_context_dependency_manager.h"
#include "components/keyed_service/core/simple_dependency_manager.h"
#include "components/keyed_service/core/simple_key_map.h"
#include "components/services/quarantine/quarantine_impl.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/background_sync_parameters.h"
#include "content/public/browser/background_sync_registration.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/browsing_data_filter_builder.h"
#include "content/public/browser/browsing_data_remover.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/notification_database_data.h"
#include "content/public/browser/notification_event_dispatcher.h"
#include "content/public/browser/permission_request_description.h"
#include "content/public/browser/permission_result.h"
#include "content/public/browser/permission_status_subscription.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/zoom_level_delegate.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/addons_program.h"
#include "engine/client.h"
#include "engine/devices.h"
#include "engine/files.h"
#include "engine/host.h"
#include "engine/rest.h"
#include "engine/roads.h"
#include "engine/salts.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/filename_util.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/schemeful_site.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "net/http/http_content_disposition.h"
#include "services/network/public/cpp/is_potentially_trustworthy.h"
#include "services/network/public/mojom/clear_data_filter.mojom.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/permissions_policy/permissions_policy_feature.mojom.h"
#include "third_party/blink/public/common/notifications/notification_resources.h"
#include "third_party/blink/public/common/notifications/platform_notification_data.h"
#include "third_party/blink/public/common/permissions/permission_utils.h"

namespace engine {
namespace {

using blink::PermissionType;
using content::PermissionResult;
using content::PermissionStatus;

bool CanAsk(PermissionType type) {
  switch (type) {
    case PermissionType::GEOLOCATION:
    case PermissionType::NOTIFICATIONS:
    case PermissionType::AUDIO_CAPTURE:
    case PermissionType::VIDEO_CAPTURE:
    case PermissionType::CLIPBOARD_READ_WRITE:
    case PermissionType::PERSISTENT_STORAGE:
    case PermissionType::STORAGE_ACCESS_GRANT:
    case PermissionType::LOCAL_NETWORK_ACCESS:
    case PermissionType::LOCAL_NETWORK:
    case PermissionType::LOOPBACK_NETWORK:
    case PermissionType::GEOLOCATION_APPROXIMATE:
    case PermissionType::MIDI:
    case PermissionType::MIDI_SYSEX:
    case PermissionType::IDLE_DETECTION:
    case PermissionType::WINDOW_MANAGEMENT:
    case PermissionType::LOCAL_FONTS:
    case PermissionType::CAMERA_PAN_TILT_ZOOM:
    case PermissionType::CAPTURED_SURFACE_CONTROL:
      return true;
    default:
      return false;
  }
}

bool IsHarmless(PermissionType type) {
  switch (type) {
    case PermissionType::CLIPBOARD_SANITIZED_WRITE:
    case PermissionType::WAKE_LOCK_SCREEN:
    case PermissionType::BACKGROUND_FETCH:
    case PermissionType::BACKGROUND_SYNC:
    case PermissionType::PAYMENT_HANDLER:
    case PermissionType::SENSORS:
    case PermissionType::POINTER_LOCK:
    case PermissionType::KEYBOARD_LOCK:
      return true;
    default:
      return false;
  }
}

std::string SpaceOf(content::StoragePartition* partition) {
  return partition->GetConfig().partition_name();
}

}

Permissions::Permissions(bool secret) : secret_(secret) {}
Permissions::~Permissions() = default;

Permissions::Key Permissions::KeyOf(PermissionType type,
                                    const url::Origin& requester,
                                    const url::Origin& embedder,
                                    const std::string& space) {
  return Key(type == PermissionType::STORAGE_ACCESS_GRANT
                 ? space + ' ' + net::SchemefulSite(embedder).Serialize()
                 : space,
             requester, type);
}

PermissionStatus Permissions::Status(PermissionType type,
                                     const url::Origin& requester,
                                     const url::Origin& embedder,
                                     const std::string& space) const {
  if (IsHarmless(type)) {
    return PermissionStatus::GRANTED;
  }
  if (!CanAsk(type) || requester.opaque() ||
      (type != PermissionType::STORAGE_ACCESS_GRANT &&
       requester != embedder)) {
    return PermissionStatus::DENIED;
  }
  if (std::optional<bool> told = Told(requester, type)) {
    return *told ? PermissionStatus::GRANTED : PermissionStatus::DENIED;
  }
  if (type == PermissionType::STORAGE_ACCESS_GRANT &&
      Client::Get()->LendsCookies(requester, embedder, secret_)) {
    return PermissionStatus::GRANTED;
  }
  const Key key = KeyOf(type, requester, embedder, space);
  if (granted_.contains(key)) {
    return PermissionStatus::GRANTED;
  }
  return denied_.contains(key) ? PermissionStatus::DENIED
                               : PermissionStatus::ASK;
}

void Permissions::RequestPermissionsFromCurrentDocument(
    content::RenderFrameHost* frame,
    const content::PermissionRequestDescription& request,
    base::OnceCallback<void(const std::vector<PermissionResult>&)> callback) {
  const url::Origin requester = frame->GetLastCommittedOrigin();
  const url::Origin embedder =
      frame->GetMainFrame()->GetLastCommittedOrigin();
  const std::string space = SpaceOf(frame->GetStoragePartition());
  std::vector<PermissionType> types;
  std::string names;
  bool ask = false;
  for (const auto& permission : request.permissions) {
    PermissionType type =
        blink::PermissionDescriptorToPermissionType(permission);
    types.push_back(type);
    if (Status(type, requester, embedder, space) == PermissionStatus::ASK) {
      ask = true;
      names += (names.empty() ? "" : ",") + blink::GetPermissionString(type);
    }
  }
  auto finish = base::BindOnce(
      [](base::WeakPtr<Permissions> self, std::vector<PermissionType> types,
         url::Origin requester, url::Origin embedder,
         const std::string& space, content::GlobalRenderFrameHostId id,
         bool asked,
         base::OnceCallback<void(const std::vector<PermissionResult>&)>
             callback,
         bool yes, const std::string& text) {
        std::vector<PermissionResult> results;
        bool changed = false;
        bool lend = false;
        for (PermissionType type : types) {
          PermissionStatus status = PermissionStatus::DENIED;
          if (self) {
            status = self->Status(type, requester, embedder, space);
            if (asked && status == PermissionStatus::ASK) {
              if (yes || text != kLater) {
                (yes ? self->granted_ : self->denied_)
                    .insert(KeyOf(type, requester, embedder, space));
                changed = true;
              }
              status = yes ? PermissionStatus::GRANTED
                           : PermissionStatus::DENIED;
              lend |= yes && type == PermissionType::STORAGE_ACCESS_GRANT;
            }
          }
          results.emplace_back(status);
        }
        if (changed) {
          self->Announce();
        }
        auto* one = lend ? content::RenderFrameHost::FromID(id) : nullptr;
        if (!one) {
          std::move(callback).Run(results);
          return;
        }
        Client::Get()->AllowStorage(
            one, requester, embedder,
            mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                base::BindOnce(std::move(callback), std::move(results))));
      },
      weak_.GetWeakPtr(), types, requester, embedder, space,
      frame->GetGlobalId(), ask,
      std::move(callback));
  EngineTab tab =
      Tab::IdOf(content::WebContents::FromRenderFrameHost(frame));
  if (!ask || !tab) {
    std::move(finish).Run(false, std::string());
    return;
  }
  if (secret_ &&
      names == blink::GetPermissionString(PermissionType::NOTIFICATIONS)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(std::move(finish), false, std::string()),
        base::Seconds(1 + base::RandDouble()));
    return;
  }
  Ask(tab, EngineAskPermission, requester.Serialize(),
      names + std::string(1, '\0') +
          (request.user_gesture ? "clicked" : "unasked"),
      std::move(finish));
}

PermissionStatus Permissions::GetPermissionStatus(
    const blink::mojom::PermissionDescriptorPtr& permission,
    const GURL& requester,
    const GURL& embedder) {
  return Status(blink::PermissionDescriptorToPermissionType(permission),
                url::Origin::Create(requester), url::Origin::Create(embedder),
                std::string());
}

PermissionResult Permissions::GetPermissionResultForOriginWithoutContext(
    const blink::mojom::PermissionDescriptorPtr& permission,
    const url::Origin& requester,
    const url::Origin& embedder) {
  return PermissionResult(
      Status(blink::PermissionDescriptorToPermissionType(permission),
             requester, embedder, std::string()));
}

PermissionResult Permissions::GetPermissionResultForCurrentDocument(
    const blink::mojom::PermissionDescriptorPtr& permission,
    content::RenderFrameHost* frame,
    bool device_status) {
  using Feature = network::mojom::PermissionsPolicyFeature;
  const PermissionType type =
      blink::PermissionDescriptorToPermissionType(permission);
  const url::Origin site = frame->GetLastCommittedOrigin();
  if (!site.opaque() &&
      ((type == PermissionType::DISPLAY_CAPTURE &&
        frame->IsFeatureEnabled(Feature::kDisplayCapture)) ||
       (type == PermissionType::WEB_APP_INSTALLATION &&
        frame->IsFeatureEnabled(Feature::kWebAppInstallation)))) {
    return PermissionResult(PermissionStatus::ASK);
  }
  const bool lent =
      (type == PermissionType::AUDIO_CAPTURE &&
       frame->IsFeatureEnabled(Feature::kMicrophone)) ||
      (type == PermissionType::VIDEO_CAPTURE &&
       frame->IsFeatureEnabled(Feature::kCamera));
  return PermissionResult(
      Status(type, site,
             lent ? site : frame->GetMainFrame()->GetLastCommittedOrigin(),
             SpaceOf(frame->GetStoragePartition())));
}

PermissionResult Permissions::Now(
    const content::PermissionResultSubscription& one) {
  if (auto* frame = content::RenderFrameHost::FromID(one.render_process_id,
                                                     one.render_frame_id)) {
    return GetPermissionResultForCurrentDocument(one.permission_descriptor,
                                                 frame, false);
  }
  auto* process = content::RenderProcessHost::FromID(one.render_process_id);
  const url::Origin site = url::Origin::Create(one.requesting_origin);
  return PermissionResult(Status(
      blink::PermissionDescriptorToPermissionType(one.permission_descriptor),
      site, site,
      process ? SpaceOf(process->GetStoragePartition()) : std::string()));
}

void Permissions::OnPermissionStatusChangeSubscriptionAdded(
    content::PermissionController::SubscriptionId id) {
  if (auto* one = subscriptions() ? subscriptions()->Lookup(id) : nullptr) {
    one->permission_result = Now(*one);
  }
}

void Permissions::Announce() {
  if (!subscriptions()) {
    return;
  }
  std::vector<base::OnceClosure> all;
  for (content::PermissionController::SubscriptionsMap::iterator it(
           subscriptions());
       !it.IsAtEnd(); it.Advance()) {
    content::PermissionResultSubscription* one = it.GetCurrentValue();
    if (!one || !one->permission_result) {
      continue;
    }
    const PermissionResult now = Now(*one);
    if (now.status != one->permission_result->status) {
      one->permission_result = now;
      all.push_back(base::BindOnce(one->callback, now, false));
    }
  }
  for (base::OnceClosure& tell : all) {
    std::move(tell).Run();
  }
}

PermissionResult Permissions::GetPermissionResultForWorker(
    const blink::mojom::PermissionDescriptorPtr& permission,
    content::RenderProcessHost* process,
    const GURL& worker) {
  url::Origin origin = url::Origin::Create(worker);
  return PermissionResult(
      Status(blink::PermissionDescriptorToPermissionType(permission), origin,
             origin, SpaceOf(process->GetStoragePartition())));
}

void Permissions::ResetPermission(PermissionType permission,
                                  const GURL& requester,
                                  const GURL& embedder) {
  const url::Origin origin = url::Origin::Create(requester);
  const auto same = [&](const Key& key) {
    return std::get<1>(key) == origin && std::get<2>(key) == permission;
  };
  std::erase_if(granted_, same);
  std::erase_if(denied_, same);
  Announce();
}

std::optional<bool> Permissions::Told(const url::Origin& site,
                                      PermissionType type) const {
  auto host = told_.find(site.host());
  if (host == told_.end() || type == PermissionType::STORAGE_ACCESS_GRANT ||
      !network::IsOriginPotentiallyTrustworthy(site)) {
    return std::nullopt;
  }
  auto one = host->second.find(type);
  return one == host->second.end() ? std::nullopt
                                   : std::optional<bool>(one->second);
}

void Permissions::Tell(const std::string& host,
                       std::string_view yes,
                       std::string_view no) {
  std::map<PermissionType, bool> all;
  for (const bool good : {false, true}) {
    for (std::string_view name :
         base::SplitStringPiece(good ? yes : no, ",", base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      for (PermissionType type : blink::GetAllPermissionTypes()) {
        if (CanAsk(type) &&
            (name == blink::GetPermissionString(type) ||
             (name == "microphone" && type == PermissionType::AUDIO_CAPTURE) ||
             (name == "camera" && type == PermissionType::VIDEO_CAPTURE))) {
          all[type] = good;
        }
      }
    }
  }
  const auto lends = [&](const Key& key) {
    return std::get<1>(key).host() == host &&
           std::get<2>(key) == PermissionType::STORAGE_ACCESS_GRANT;
  };
  const bool lent = std::ranges::any_of(granted_, lends);
  std::map<PermissionType, bool> before =
      std::exchange(told_[host], std::move(all));
  const std::map<PermissionType, bool>& now = told_[host];
  for (const bool good : {false, true}) {
    std::erase_if(good ? granted_ : denied_, [&](const Key& key) {
      const PermissionType type = std::get<2>(key);
      auto one = now.find(type);
      return std::get<1>(key).host() == host &&
             (one == now.end() ? before.contains(type) : one->second != good);
    });
  }
  if (lent && std::ranges::none_of(granted_, lends)) {
    Client::Get()->DropStorage(this, host);
  }
  if (now.empty()) {
    told_.erase(host);
  }
  Announce();
}

void Permissions::Hear(content::RenderFrameHost* frame,
                       const url::Origin& site,
                       PermissionType type) {
  granted_.emplace(SpaceOf(frame->GetStoragePartition()), site, type);
  Announce();
}

bool Permissions::Holds(content::RenderFrameHost* frame,
                        const url::Origin& site,
                        PermissionType type) const {
  return granted_.contains(
             Key(SpaceOf(frame->GetStoragePartition()), site, type)) ||
         Told(site, type).value_or(false);
}

void Permissions::AskAgain(std::string_view host) {
  const auto same = [&](const Key& key) {
    return std::get<1>(key).host() == host;
  };
  std::erase_if(granted_, same);
  std::erase_if(denied_, same);
  Client::Get()->DropStorage(this, host);
  Announce();
}

Downloads::Downloads() = default;

Downloads::~Downloads() {
  for (EngineRequest id : mine_) {
    All()[id]->RemoveObserver(this);
    All().erase(id);
  }
}

Downloads::Items& Downloads::All() {
  static base::NoDestructor<Items> items;
  return *items;
}

EngineRequest Downloads::IdOf(download::DownloadItem* item) {
  for (EngineRequest id : mine_) {
    if (All()[id] == item) {
      return id;
    }
  }
  return 0;
}

void Downloads::Do(EngineRequest id, EngineDownloadAction action) {
  auto found = All().find(id);
  if (found == All().end()) {
    return;
  }
  download::DownloadItem* item = found->second;
  switch (action) {
    case EngineDownloadPause:
      item->Pause();
      return;
    case EngineDownloadResume:
      if (item->CanResume()) {
        item->Resume(true);
      }
      return;
    case EngineDownloadCancel:
      item->Cancel(true);
      return;
  }
}

void Downloads::OnDownloadUpdated(download::DownloadItem* item) {
  if (const EngineRequest id = IdOf(item)) {
    Tell(id, item);
  }
}

void Downloads::Leave(content::BrowserContext* context) {
  std::vector<download::DownloadItem*> left;
  for (const auto& [id, item] : All()) {
    if (content::DownloadItemUtils::GetBrowserContext(item) == context &&
        item->GetState() == download::DownloadItem::INTERRUPTED) {
      left.push_back(item);
    }
  }
  for (download::DownloadItem* item : left) {
    item->Cancel(true);
  }
}

void Downloads::TellAll() {
  for (const auto& [id, item] : All()) {
    Tell(id, item);
  }
}

void Downloads::Tell(EngineRequest id, download::DownloadItem* item) {
  if (item->GetTargetFilePath().empty()) {
    return;
  }
  EngineDownloadState state = EngineDownloadRunning;
  switch (item->GetState()) {
    case download::DownloadItem::IN_PROGRESS:
      if (item->IsPaused()) {
        state = EngineDownloadPaused;
      }
      break;
    case download::DownloadItem::COMPLETE:
      state = EngineDownloadDone;
      break;
    case download::DownloadItem::CANCELLED:
      state = EngineDownloadCancelled;
      break;
    default:
      state = item->CanResume() ? EngineDownloadPaused : EngineDownloadFailed;
      break;
  }
  content::BrowserContext* context =
      content::DownloadItemUtils::GetBrowserContext(item);
  const std::string file = item->GetTargetFilePath().value();
  const std::string address = item->GetURL().spec();
  const EngineDownload download = {id,
                                   Text(file),
                                   Text(address),
                                   item->GetReceivedBytes(),
                                   item->GetTotalBytes(),
                                   state,
                                   context && context->IsOffTheRecord()};
  Host().download(&download);
}

void Downloads::OnDownloadDestroyed(download::DownloadItem* item) {
  const EngineRequest id = IdOf(item);
  mine_.erase(id);
  All().erase(id);
}

bool Downloads::DetermineDownloadTarget(
    download::DownloadItem* item,
    download::DownloadTargetCallback* callback) {
  if (!item->GetTargetFilePath().empty()) {
    download::DownloadTargetInfo info;
    info.target_path = item->GetTargetFilePath();
    info.intermediate_path = info.target_path.AddExtensionASCII("part");
    std::move(*callback).Run(std::move(info));
    return true;
  }
  if (!IdOf(item)) {
    const EngineRequest id = NextRequest();
    All().emplace(id, item);
    mine_.insert(id);
    item->AddObserver(this);
  }
  base::FilePath name = net::GenerateFileName(
      item->GetURL(), item->GetContentDisposition(), std::string(),
      item->GetSuggestedFilename(), item->GetMimeType(), "download");
  auto finish = base::BindOnce(
      [](download::DownloadTargetCallback callback, bool yes,
         const std::string& text) {
        download::DownloadTargetInfo info;
        base::FilePath path(text);
        if (yes && path.IsAbsolute() && !path.ReferencesParent()) {
          info.target_path = path;
          info.intermediate_path = path.AddExtensionASCII("part");
        } else {
          info.interrupt_reason =
              download::DOWNLOAD_INTERRUPT_REASON_USER_CANCELED;
        }
        std::move(callback).Run(std::move(info));
      },
      std::move(*callback));
  const bool shown =
      item->GetDownloadSource() == download::DownloadSource::NAVIGATION &&
      !net::HttpContentDisposition(item->GetContentDisposition(),
                                   std::string())
           .is_attachment();
  content::RenderFrameHost* frame =
      content::DownloadItemUtils::GetRenderFrameHost(item);
  const bool inside = !frame || frame->GetParentOrOuterDocument();
  EngineTab tab =
      Tab::IdOf(content::DownloadItemUtils::GetWebContents(item));
  Tab* found = Tab::Find(tab);
  if (!found || (!item->HasUserGesture() && found->Pesters())) {
    std::move(finish).Run(false, std::string());
    return true;
  }
  Ask(tab, EngineAskDownload,
      url::Origin::Create(item->GetURL()).Serialize(),
      name.value() + std::string(1, '\0') + item->GetMimeType() +
          std::string(1, '\0') + (shown ? "inline" : "attachment") +
          (inside ? std::string(1, '\0') + "frame" : std::string()),
      std::move(finish));
  return true;
}

class Marks : public quarantine::mojom::Quarantine {
 public:
  void QuarantineFile(const base::FilePath& file,
                      const GURL& source,
                      const GURL& referrer,
                      const std::optional<url::Origin>& from,
                      const std::string& client,
                      QuarantineFileCallback done) override {
    real_.QuarantineFile(file, source.GetWithEmptyPath(),
                         referrer.GetWithEmptyPath(), from, client,
                         std::move(done));
  }

 private:
  quarantine::QuarantineImpl real_;
};

download::QuarantineConnectionCallback MarkFiles() {
  return base::BindRepeating(
      [](mojo::PendingReceiver<quarantine::mojom::Quarantine> receiver) {
        mojo::MakeSelfOwnedReceiver(std::make_unique<Marks>(),
                                    std::move(receiver));
      });
}

download::QuarantineConnectionCallback
Downloads::GetQuarantineConnectionCallback() {
  return MarkFiles();
}

Notices::Notices() = default;
Notices::~Notices() = default;

void Notices::Show(const std::string& id,
                   const GURL& origin,
                   const blink::PlatformNotificationData& data,
                   bool persistent) {
  const url::Origin site = url::Origin::Create(origin);
  shown_.insert_or_assign(id, site);
  const std::string name = site.Serialize();
  const std::string title = base::UTF16ToUTF8(data.title);
  const std::string body = base::UTF16ToUTF8(data.body);
  const EngineNotice notice = {Text(id),   Text(name),
                               Text(title), Text(body),
                               Text(data.icon.spec()), data.silent,
                               persistent};
  Host().notice(&notice);
}

void Notices::DisplayNotification(
    const std::string& id,
    const GURL& origin,
    const GURL& document,
    const blink::PlatformNotificationData& data,
    const blink::NotificationResources& resources) {
  Show(id, origin, data, false);
  content::NotificationEventDispatcher::GetInstance()
      ->DispatchNonPersistentShowEvent(id);
}

void Notices::DisplayPersistentNotification(
    const std::string& id,
    const GURL& worker,
    const GURL& origin,
    const blink::PlatformNotificationData& data,
    const blink::NotificationResources& resources) {
  Show(id, origin, data, true);
}

void Notices::CloseNotification(const std::string& id) {
  if (shown_.erase(id)) {
    Host().unnotice(Text(id));
  }
}

void Notices::ClosePersistentNotification(const std::string& id) {
  CloseNotification(id);
}

void Notices::GetDisplayedNotifications(
    DisplayedNotificationsCallback callback) {
  std::set<std::string> ids;
  for (const auto& [id, site] : shown_) {
    ids.insert(id);
  }
  std::move(callback).Run(std::move(ids), true);
}

void Notices::GetDisplayedNotificationsForOrigin(
    const GURL& origin,
    DisplayedNotificationsCallback callback) {
  std::set<std::string> ids;
  for (const auto& [id, site] : shown_) {
    if (site.IsSameOriginWith(origin)) {
      ids.insert(id);
    }
  }
  std::move(callback).Run(std::move(ids), true);
}

void Notices::ScheduleTrigger(base::Time timestamp) {}

base::Time Notices::ReadNextTriggerTimestamp() {
  return base::Time::Max();
}

int64_t Notices::ReadNextPersistentNotificationId() {
  last_ = std::max(last_ + 1, base::Time::Now()
                                  .ToDeltaSinceWindowsEpoch()
                                  .InMicroseconds());
  return last_;
}

void Notices::RecordNotificationUkmEvent(
    const content::NotificationDatabaseData& data) {}

void Notices::Forget(const std::string& id) {
  shown_.erase(id);
}

Syncing::Syncing() = default;

Syncing::~Syncing() = default;

base::TimeDelta Syncing::GetNextEventDelay(
    const content::BackgroundSyncRegistration& registration,
    content::BackgroundSyncParameters* parameters,
    base::TimeDelta soonest) {
  if (registration.sync_type() !=
      blink::mojom::BackgroundSyncType::ONE_SHOT) {
    return base::TimeDelta::Max();
  }
  base::TimeDelta delay;
  if (registration.num_attempts() > 0) {
    delay = parameters->initial_retry_delay;
    for (int i = 1; i < registration.num_attempts(); ++i) {
      delay *= parameters->retry_delay_factor;
    }
  }
  return delay;
}

std::unique_ptr<content::BackgroundSyncController::BackgroundSyncEventKeepAlive>
Syncing::CreateBackgroundSyncEventKeepAlive() {
  return nullptr;
}

void Syncing::NoteSuspendedPeriodicSyncOrigins(std::set<url::Origin> origins) {}

void Syncing::NoteRegisteredPeriodicSyncOrigins(
    std::set<url::Origin> origins) {}

void Syncing::AddToTrackedOrigins(const url::Origin& origin) {}

void Syncing::RemoveFromTrackedOrigins(const url::Origin& origin) {}

Profile::Profile(bool secret)
    : secret_(secret),
      path_(Folder().Append(secret ? "Private" : "Default")),
      key_(path_, secret) {
  BrowserContextDependencyManager::GetInstance()->MarkBrowserContextLive(this);
  Listen();
  SimpleKeyMap::GetInstance()->Associate(this, &key_);
  if (!secret) {
    prefs_ = Addons::Prepare(this);
  }
  BrowserContextDependencyManager::GetInstance()->CreateBrowserContextServices(
      this);
  Addons::Start(this);
  if (!secret) {
    visited_ = std::make_unique<Visited>(this);
  }
}

Profile::~Profile() {
  visited_.reset();
  NotifyWillBeDestroyed();
  Addons::Leave(this);
  DependencyManager::PerformInterlockedTwoPhaseShutdown(
      BrowserContextDependencyManager::GetInstance(), this,
      SimpleDependencyManager::GetInstance(), &key_);
  Addons::Stop(this);
  SimpleKeyMap::GetInstance()->Dissociate(this);
  ShutdownStoragePartitions();
  if (loads_) {
    GetDownloadManager()->Shutdown();
  }
}

std::unique_ptr<content::ZoomLevelDelegate> Profile::CreateZoomLevelDelegate(
    const base::FilePath& path) {
  return nullptr;
}

base::FilePath Profile::GetPath() const {
  return path_;
}

void Profile::Listen() {
  past_ = std::move(hints_);
  hints_ = std::make_unique<client_hints::InMemoryClientHintsControllerDelegate>(
      Client::Get()->line(), base::BindRepeating([](const GURL&) {
        return true;
      }),
      Client::Get()->GetUserAgentMetadata());
}

bool Profile::IsOffTheRecord() {
  return secret_;
}

content::DownloadManagerDelegate* Profile::GetDownloadManagerDelegate() {
  loads_ = true;
  return &downloads_;
}

content::BrowserPluginGuestManager* Profile::GetGuestManager() {
  return nullptr;
}

storage::SpecialStoragePolicy* Profile::GetSpecialStoragePolicy() {
  return nullptr;
}

content::PlatformNotificationService*
Profile::GetPlatformNotificationService() {
  return &notices_;
}

content::PushMessagingService* Profile::GetPushMessagingService() {
  return secret_ ? nullptr : &push_;
}

content::StorageNotificationService* Profile::GetStorageNotificationService() {
  return nullptr;
}

content::SSLHostStateDelegate* Profile::GetSSLHostStateDelegate() {
  return &trust_;
}

content::PermissionControllerDelegate*
Profile::GetPermissionControllerDelegate() {
  return &permissions_;
}

content::ClientHintsControllerDelegate*
Profile::GetClientHintsControllerDelegate() {
  return hints_.get();
}

content::BackgroundFetchDelegate* Profile::GetBackgroundFetchDelegate() {
  return &fetches_;
}

content::FileSystemAccessPermissionContext*
Profile::GetFileSystemAccessPermissionContext() {
  return &files_;
}

content::BackgroundSyncController* Profile::GetBackgroundSyncController() {
  return &syncing_;
}

content::BrowsingDataRemoverDelegate*
Profile::GetBrowsingDataRemoverDelegate() {
  return nullptr;
}

}

void EngineNoticed(EngineText id,
                   EngineText site,
                   bool persistent,
                   bool clicked) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto* profile =
      static_cast<engine::Profile*>(engine::Client::Get()->profile(false));
  const GURL origin(engine::View(site));
  const std::string name(engine::View(id));
  if (!profile || !origin.is_valid() || name.empty() ||
      engine::AddonNoticed(profile, name, clicked)) {
    return;
  }
  auto* events = content::NotificationEventDispatcher::GetInstance();
  if (persistent && clicked) {
    events->DispatchNotificationClickEvent(profile, name, origin, std::nullopt,
                                           std::nullopt, base::DoNothing());
  } else if (persistent) {
    events->DispatchNotificationCloseEvent(profile, name, origin, true,
                                           base::DoNothing());
  } else if (clicked) {
    events->DispatchNonPersistentClickEvent(name, base::DoNothing());
  } else {
    events->DispatchNonPersistentCloseEvent(name, base::DoNothing());
  }
  if (!clicked) {
    profile->notices().Forget(name);
  }
}

void EngineDownloadDo(EngineRequest download, EngineDownloadAction action) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Downloads::Do(download, action);
}

void EngineCookies(EngineText address,
                   void* context,
                   void (*done)(void* context, EngineText cookies)) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  const GURL url(engine::View(address));
  if (!profile || !url.SchemeIsHTTPOrHTTPS()) {
    done(context, {});
    return;
  }
  profile->GetDefaultStoragePartition()
      ->GetCookieManagerForBrowserProcess()
      ->GetCookieList(
          url, net::CookieOptions::MakeAllInclusive(),
          net::CookiePartitionKeyCollection(),
          base::BindOnce(
              [](void* context, void (*done)(void*, EngineText),
                 const net::CookieAccessResultList& found,
                 const net::CookieAccessResultList&) {
                base::ListValue list;
                for (const net::CookieWithAccessResult& one : found) {
                  const net::CanonicalCookie& cookie = one.cookie;
                  list.Append(
                      base::DictValue()
                          .Set("name", cookie.Name())
                          .Set("value", cookie.Value())
                          .Set("domain", cookie.Domain())
                          .Set("path", cookie.Path())
                          .Set("expires",
                               cookie.IsPersistent()
                                   ? cookie.ExpiryDate()
                                         .InSecondsFSinceUnixEpoch()
                                   : 0.0)
                          .Set("secure", cookie.SecureAttribute())
                          .Set("httpOnly", cookie.IsHttpOnly())
                          .Set("sameSite", net::CookieSameSiteToString(
                                               cookie.SameSite())));
                }
                const std::string text =
                    base::WriteJson(list).value_or(std::string());
                done(context, engine::Text(text));
              },
              base::Unretained(context), base::Unretained(done)));
}

void EngineAskAgain(EngineText host) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  for (bool secret : {false, true}) {
    if (content::BrowserContext* profile =
            engine::Client::Get()->profile(secret)) {
      static_cast<engine::Permissions*>(
          profile->GetPermissionControllerDelegate())
          ->AskAgain(engine::View(host));
      static_cast<engine::Files*>(
          profile->GetFileSystemAccessPermissionContext())
          ->Forget(engine::View(host));
    }
  }
  engine::ForgetDevices(engine::View(host));
  engine::ForgetPrograms(engine::Client::Get()->profile(false),
                         engine::View(host));
}

void EngineTold(EngineText site, EngineText yes, EngineText no) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url("https://" + std::string(engine::View(site)) + "/");
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  if (profile && url.is_valid() && url.has_host()) {
    static_cast<engine::Permissions*>(
        profile->GetPermissionControllerDelegate())
        ->Tell(url.GetHost(), engine::View(yes), engine::View(no));
  }
}

void EngineClear(EngineText site, bool data, bool cache, double seconds) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  using Remover = content::BrowsingDataRemover;
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  const std::string_view name = engine::View(site);
  const GURL place(name);
  std::string domain =
      net::registry_controlled_domains::GetDomainAndRegistry(
          place, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  if (domain.empty() && place.SchemeIsHTTPOrHTTPS()) {
    domain = place.GetHost();
  }
  if (!profile || (!data && !cache) || (!name.empty() && domain.empty())) {
    return;
  }
  uint64_t what = 0;
  if (data) {
    static_cast<engine::Profile*>(profile)->trust().Clear(
        base::BindRepeating(
            [](const std::string& domain, const std::string& host) {
              return domain.empty() || host == domain ||
                     host.ends_with("." + domain);
            },
            domain));
    profile->ForEachLoadedStoragePartition(
        [&domain](content::StoragePartition* partition) {
          network::mojom::NetworkContext* web = partition->GetNetworkContext();
          web->CloseIdleConnections(base::DoNothing());
          auto which = [&domain] {
            return domain.empty()
                       ? nullptr
                       : network::mojom::ClearDataFilter::New(
                             network::mojom::ClearDataFilter::Type::
                                 DELETE_MATCHES,
                             std::vector<std::string>{domain},
                             std::vector<url::Origin>());
          };
          web->ClearReportingCacheReports(which(), base::DoNothing());
          web->ClearReportingCacheClients(which(), base::DoNothing());
          web->ClearNetworkErrorLogging(which(), base::DoNothing());
        });
    what |= Remover::DATA_TYPE_COOKIES | Remover::DATA_TYPE_DOM_STORAGE;
  }
  if (cache) {
    what |= Remover::DATA_TYPE_CACHE;
  }
  const base::Time from = seconds > 0
                              ? base::Time::Now() - base::Seconds(seconds)
                              : base::Time();
  engine::ForgetRoads(domain, from);
  if (data) {
    engine::ForgetRests(domain);
    engine::ForgetSalts(domain, from);
  }
  Remover* remover = profile->GetBrowsingDataRemover();
  if (name.empty()) {
    remover->Remove(from, base::Time::Max(), what,
                    Remover::ORIGIN_TYPE_UNPROTECTED_WEB);
    return;
  }
  auto filter = content::BrowsingDataFilterBuilder::Create(
      content::BrowsingDataFilterBuilder::Mode::kDelete);
  filter->AddRegisterableDomain(domain);
  remover->RemoveWithFilter(from, base::Time::Max(), what,
                            Remover::ORIGIN_TYPE_UNPROTECTED_WEB,
                            std::move(filter));
}
