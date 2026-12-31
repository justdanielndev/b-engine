#ifndef ENGINE_PROFILE_H_
#define ENGINE_PROFILE_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "components/download/public/common/download_item.h"
#include "components/keyed_service/core/simple_factory_key.h"
#include "content/public/browser/background_sync_controller.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/client_hints_controller_delegate.h"
#include "content/public/browser/download_manager_delegate.h"
#include "content/public/browser/permission_controller_delegate.h"
#include "content/public/browser/platform_notification_service.h"
#include "engine/engine.h"
#include "engine/fetches.h"
#include "engine/files.h"
#include "engine/push.h"
#include "engine/trust.h"
#include "engine/visited.h"

class PrefService;

namespace engine {

class Permissions : public content::PermissionControllerDelegate {
 public:
  explicit Permissions(bool secret);
  ~Permissions() override;

  void RequestPermissionsFromCurrentDocument(
      content::RenderFrameHost* frame,
      const content::PermissionRequestDescription& request,
      base::OnceCallback<void(const std::vector<content::PermissionResult>&)>
          callback) override;
  content::PermissionStatus GetPermissionStatus(
      const blink::mojom::PermissionDescriptorPtr& permission,
      const GURL& requester,
      const GURL& embedder) override;
  content::PermissionResult GetPermissionResultForOriginWithoutContext(
      const blink::mojom::PermissionDescriptorPtr& permission,
      const url::Origin& requester,
      const url::Origin& embedder) override;
  content::PermissionResult GetPermissionResultForCurrentDocument(
      const blink::mojom::PermissionDescriptorPtr& permission,
      content::RenderFrameHost* frame,
      bool device_status) override;
  content::PermissionResult GetPermissionResultForWorker(
      const blink::mojom::PermissionDescriptorPtr& permission,
      content::RenderProcessHost* process,
      const GURL& worker) override;
  void ResetPermission(blink::PermissionType permission,
                       const GURL& requester,
                       const GURL& embedder) override;
  void OnPermissionStatusChangeSubscriptionAdded(
      content::PermissionController::SubscriptionId id) override;
  void AskAgain(std::string_view host);
  void Tell(const std::string& host, std::string_view yes, std::string_view no);
  void Hear(content::RenderFrameHost* frame,
            const url::Origin& site,
            blink::PermissionType type);
  bool Holds(content::RenderFrameHost* frame,
             const url::Origin& site,
             blink::PermissionType type) const;

 private:
  using Key = std::tuple<std::string, url::Origin, blink::PermissionType>;

  static Key KeyOf(blink::PermissionType type,
                   const url::Origin& requester,
                   const url::Origin& embedder,
                   const std::string& space);
  content::PermissionStatus Status(blink::PermissionType type,
                                   const url::Origin& requester,
                                   const url::Origin& embedder,
                                   const std::string& space) const;

  content::PermissionResult Now(
      const content::PermissionResultSubscription& one);
  void Announce();
  std::optional<bool> Told(const url::Origin& site,
                           blink::PermissionType type) const;

  std::map<std::string, std::map<blink::PermissionType, bool>> told_;
  const bool secret_;
  std::set<Key> granted_;
  std::set<Key> denied_;
  base::WeakPtrFactory<Permissions> weak_{this};
};

download::QuarantineConnectionCallback MarkFiles();

class Downloads : public content::DownloadManagerDelegate,
                  public download::DownloadItem::Observer {
 public:
  Downloads();
  ~Downloads() override;

  bool DetermineDownloadTarget(
      download::DownloadItem* item,
      download::DownloadTargetCallback* callback) override;
  download::QuarantineConnectionCallback GetQuarantineConnectionCallback()
      override;

  static void Do(EngineRequest id, EngineDownloadAction action);
  static void TellAll();
  static void Leave(content::BrowserContext* context);

 private:
  using Items = std::map<EngineRequest, raw_ptr<download::DownloadItem>>;

  static Items& All();
  static void Tell(EngineRequest id, download::DownloadItem* item);
  EngineRequest IdOf(download::DownloadItem* item);

  void OnDownloadUpdated(download::DownloadItem* item) override;
  void OnDownloadDestroyed(download::DownloadItem* item) override;

  std::set<EngineRequest> mine_;
};

class Notices : public content::PlatformNotificationService {
 public:
  Notices();
  ~Notices() override;

  void DisplayNotification(
      const std::string& id,
      const GURL& origin,
      const GURL& document,
      const blink::PlatformNotificationData& data,
      const blink::NotificationResources& resources) override;
  void DisplayPersistentNotification(
      const std::string& id,
      const GURL& worker,
      const GURL& origin,
      const blink::PlatformNotificationData& data,
      const blink::NotificationResources& resources) override;
  void CloseNotification(const std::string& id) override;
  void ClosePersistentNotification(const std::string& id) override;
  void GetDisplayedNotifications(
      DisplayedNotificationsCallback callback) override;
  void GetDisplayedNotificationsForOrigin(
      const GURL& origin,
      DisplayedNotificationsCallback callback) override;
  void ScheduleTrigger(base::Time timestamp) override;
  base::Time ReadNextTriggerTimestamp() override;
  int64_t ReadNextPersistentNotificationId() override;
  void RecordNotificationUkmEvent(
      const content::NotificationDatabaseData& data) override;

  void Forget(const std::string& id);

 private:
  void Show(const std::string& id,
            const GURL& origin,
            const blink::PlatformNotificationData& data,
            bool persistent);

  std::map<std::string, url::Origin> shown_;
  int64_t last_ = 0;
};

class Syncing : public content::BackgroundSyncController {
 public:
  Syncing();
  ~Syncing() override;

  base::TimeDelta GetNextEventDelay(
      const content::BackgroundSyncRegistration& registration,
      content::BackgroundSyncParameters* parameters,
      base::TimeDelta soonest) override;
  std::unique_ptr<BackgroundSyncEventKeepAlive>
  CreateBackgroundSyncEventKeepAlive() override;
  void NoteSuspendedPeriodicSyncOrigins(
      std::set<url::Origin> origins) override;
  void NoteRegisteredPeriodicSyncOrigins(
      std::set<url::Origin> origins) override;
  void AddToTrackedOrigins(const url::Origin& origin) override;
  void RemoveFromTrackedOrigins(const url::Origin& origin) override;
};

class Profile : public content::BrowserContext {
 public:
  explicit Profile(bool secret);
  ~Profile() override;

  Notices& notices() { return notices_; }
  Trust& trust() { return trust_; }
  Visited* visited() { return visited_.get(); }

  std::unique_ptr<content::ZoomLevelDelegate> CreateZoomLevelDelegate(
      const base::FilePath& path) override;
  base::FilePath GetPath() const override;
  void Listen();
  bool IsOffTheRecord() override;
  content::DownloadManagerDelegate* GetDownloadManagerDelegate() override;
  content::BrowserPluginGuestManager* GetGuestManager() override;
  storage::SpecialStoragePolicy* GetSpecialStoragePolicy() override;
  content::PlatformNotificationService* GetPlatformNotificationService()
      override;
  content::PushMessagingService* GetPushMessagingService() override;
  content::StorageNotificationService* GetStorageNotificationService() override;
  content::SSLHostStateDelegate* GetSSLHostStateDelegate() override;
  content::PermissionControllerDelegate* GetPermissionControllerDelegate()
      override;
  content::FileSystemAccessPermissionContext*
  GetFileSystemAccessPermissionContext() override;
  content::ClientHintsControllerDelegate* GetClientHintsControllerDelegate()
      override;
  content::BackgroundFetchDelegate* GetBackgroundFetchDelegate() override;
  content::BackgroundSyncController* GetBackgroundSyncController() override;
  content::BrowsingDataRemoverDelegate* GetBrowsingDataRemoverDelegate()
      override;

 private:
  const bool secret_;
  const base::FilePath path_;
  std::unique_ptr<PrefService> prefs_;
  SimpleFactoryKey key_;
  Downloads downloads_;
  bool loads_ = false;
  Permissions permissions_{secret_};
  Notices notices_;
  Trust trust_;
  Files files_;
  Syncing syncing_;
  Push push_{this};
  std::unique_ptr<content::ClientHintsControllerDelegate> hints_;
  std::unique_ptr<content::ClientHintsControllerDelegate> past_;
  Fetches fetches_;
  std::unique_ptr<Visited> visited_;
};

}

#endif
