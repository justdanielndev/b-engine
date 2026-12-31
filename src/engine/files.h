#ifndef ENGINE_FILES_H_
#define ENGINE_FILES_H_

#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "content/public/browser/file_system_access_permission_context.h"
#include "ui/shell_dialogs/select_file_policy.h"

namespace content {
class WebContents;
}

namespace engine {

std::unique_ptr<ui::SelectFilePolicy> PickerFor(content::WebContents* contents);

class Files : public content::FileSystemAccessPermissionContext {
 public:
  Files();
  ~Files() override;

  bool Has(const url::Origin& origin,
           const base::FilePath& path,
           bool write) const;
  void Allow(const url::Origin& origin, const base::FilePath& path, bool write);
  void Refuse(const url::Origin& origin,
              const base::FilePath& path,
              bool write);
  bool Refused(const url::Origin& origin,
               const base::FilePath& path,
               bool write) const;
  void Forget(std::string_view host);
  base::WeakPtr<Files> Weak() { return weak_.GetWeakPtr(); }

  scoped_refptr<content::FileSystemAccessPermissionGrant>
  GetReadPermissionGrant(const url::Origin& origin,
                         const content::PathInfo& path,
                         HandleType type,
                         AccessTrigger trigger) override;
  scoped_refptr<content::FileSystemAccessPermissionGrant>
  GetWritePermissionGrant(const url::Origin& origin,
                          const content::PathInfo& path,
                          HandleType type,
                          AccessTrigger trigger) override;
  void ConfirmSensitiveEntryAccess(
      const url::Origin& origin,
      const content::PathInfo& path,
      HandleType type,
      AccessTrigger trigger,
      content::GlobalRenderFrameHostId frame,
      base::OnceCallback<void(SensitiveEntryResult)> callback) override;
  void PerformAfterWriteChecks(
      std::unique_ptr<content::FileSystemAccessWriteItem> item,
      content::GlobalRenderFrameHostId frame,
      base::OnceCallback<void(AfterWriteCheckResult)> callback) override;
  bool IsFileTypeDangerous(const base::FilePath& path) override;
  base::expected<void, std::string> CanShowFilePicker(
      content::RenderFrameHost* frame) override;
  bool CanObtainReadPermission(const url::Origin& origin) override;
  bool CanObtainWritePermission(const url::Origin& origin) override;
  void SetLastPickedDirectory(const url::Origin& origin,
                              const std::string& id,
                              const content::PathInfo& path) override;
  content::PathInfo GetLastPickedDirectory(const url::Origin& origin,
                                           const std::string& id) override;
  base::FilePath GetWellKnownDirectoryPath(
      blink::mojom::WellKnownDirectory directory,
      const url::Origin& origin) override;
  std::u16string GetPickerTitle(
      const blink::mojom::FilePickerOptionsPtr& options) override;
  void NotifyEntryMoved(const url::Origin& origin,
                        const content::PathInfo& before,
                        const content::PathInfo& after) override;
  void NotifyEntryModified(const url::Origin& origin,
                           const content::PathInfo& path) override;
  void NotifyEntryRemoved(const url::Origin& origin,
                          const content::PathInfo& path) override;
  void OnFileCreatedFromShowSaveFilePicker(
      const GURL& page,
      const storage::FileSystemURL& url) override;
  void CheckPathsAgainstEnterprisePolicy(
      std::vector<content::PathInfo> entries,
      content::GlobalRenderFrameHostId frame,
      EntriesAllowedByEnterprisePolicyCallback callback) override;

 private:
  std::set<std::tuple<url::Origin, base::FilePath, bool>> allowed_;
  std::map<std::tuple<url::Origin, base::FilePath, bool>, base::TimeTicks>
      refused_;
  std::map<std::pair<url::Origin, std::string>, content::PathInfo> last_;
  base::WeakPtrFactory<Files> weak_{this};
};

}

#endif
