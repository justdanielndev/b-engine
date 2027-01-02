#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_context.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/host.h"
#include "extensions/browser/api/management/management_api.h"
#include "extensions/browser/api/management/management_api_delegate.h"
#include "extensions/common/api/management.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest_handlers/icons_handler.h"

namespace engine {
namespace {

using content::BrowserContext;
using extensions::Extension;
using extensions::ExtensionId;

class Manager : public extensions::ManagementAPIDelegate {
 public:
  bool LaunchAppFunctionDelegate(const Extension* addon,
                                 BrowserContext* context) const override {
    return false;
  }
  GURL GetFullLaunchURL(const Extension* addon) const override { return {}; }
  extensions::LaunchType GetLaunchType(const extensions::ExtensionPrefs* prefs,
                                       const Extension* addon) const override {
    return extensions::LaunchType::kRegular;
  }
  std::unique_ptr<extensions::InstallPromptDelegate> SetEnabledFunctionDelegate(
      content::WebContents* contents,
      BrowserContext* context,
      const Extension* addon,
      base::OnceCallback<void(bool)> done) const override {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(done), false));
    return nullptr;
  }
  void EnableExtension(BrowserContext* context,
                       const ExtensionId& id) const override {}
  void DisableExtension(
      BrowserContext* context,
      const Extension* source,
      const ExtensionId& id,
      extensions::disable_reason::DisableReason reason) const override {}
  std::unique_ptr<extensions::UninstallDialogDelegate>
  UninstallFunctionDelegate(
      extensions::ManagementUninstallFunctionBase* call,
      const Extension* addon,
      bool other) const override {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&extensions::ManagementUninstallFunctionBase::
                           OnExtensionUninstallDialogClosed,
                       base::WrapRefCounted(call), false, std::u16string()));
    return nullptr;
  }
  bool UninstallExtension(BrowserContext* context,
                          const std::string& id,
                          extensions::UninstallReason reason,
                          std::u16string* problem) const override {
    const std::string name = id;
    if (!Addons::Drop(context, name)) {
      return false;
    }
    Host().addon(Text(name), EngineAddonGone);
    return true;
  }
  bool CreateAppShortcutFunctionDelegate(
      extensions::ManagementCreateAppShortcutFunction* call,
      const Extension* addon,
      std::string* problem) const override {
    return false;
  }
  void SetLaunchType(BrowserContext* context,
                     const ExtensionId& id,
                     extensions::LaunchType type) const override {}
  std::unique_ptr<extensions::AppForLinkDelegate>
  GenerateAppForLinkFunctionDelegate(
      extensions::ManagementGenerateAppForLinkFunction* call,
      BrowserContext* context,
      const std::string& title,
      const GURL& url) const override {
    return nullptr;
  }
  bool CanContextInstallWebApps(BrowserContext* context) const override {
    return false;
  }
  void InstallOrLaunchReplacementWebApp(
      BrowserContext* context,
      const GURL& url,
      InstallOrLaunchWebAppCallback done) const override {
    std::move(done).Run(InstallOrLaunchWebAppResult::kInvalidWebApp);
  }
  GURL GetIconURL(const Extension* addon,
                  int size,
                  ExtensionIconSet::Match match,
                  bool gray) const override {
    return extensions::IconsInfo::GetIconURL(addon, size, match);
  }
  GURL GetEffectiveUpdateURL(const Extension& addon,
                             BrowserContext* context) const override {
    return {};
  }
};

}

extensions::ManagementAPIDelegate* MakeManager() {
  return new Manager;
}

}
