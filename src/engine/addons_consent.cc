#include <algorithm>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/task_runner.h"
#include "components/sync/model/string_ordinal.h"
#include "content/public/browser/browser_context.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "components/prefs/pref_service.h"
#include "components/user_prefs/user_prefs.h"
#include "extensions/browser/api/declarative_net_request/install_index_helper.h"
#include "extensions/browser/api/runtime/runtime_api.h"
#include "extensions/browser/extension_file_task_runner.h"
#include "extensions/browser/extension_install_prompt_client.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/install_flag.h"
#include "extensions/browser/ruleset_parse_result.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_l10n_util.h"
#include "extensions/common/file_util.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/mojom/manifest.mojom.h"
#include "extensions/common/permissions/api_permission.h"
#include "extensions/common/permissions/permission_set.h"

namespace engine {
namespace {

using content::BrowserContext;
using extensions::Extension;
using extensions::ExtensionPrefs;
using extensions::PermissionSet;
using extensions::mojom::APIPermissionID;

struct Read {
  scoped_refptr<Extension> addon;
  base::DictValue rules;
  std::string problem;
};

Read ReadFolder(const base::FilePath& folder) {
  Read read;
  const base::FilePath path = base::MakeAbsoluteFilePath(folder);
  if (path.empty()) {
    read.problem = "folder";
    return read;
  }
  std::u16string problem;
  read.addon = extensions::file_util::LoadExtension(
      path, extensions::mojom::ManifestLocation::kUnpacked, Extension::NO_FLAGS,
      &problem);
  if (read.addon && !extension_l10n_util::ValidateExtensionLocales(
                        path, *read.addon->manifest()->value(), &problem)) {
    read.addon = nullptr;
  }
  if (!read.addon) {
    read.problem = base::UTF16ToUTF8(problem);
  }
  return read;
}

Read ReadRules(Read read) {
  extensions::file_util::MaybeCleanupMetadataFolder(read.addon->path());
  extensions::RulesetParseResult result = extensions::declarative_net_request::
      InstallIndexHelper::IndexAndPersistRulesOnInstall(*read.addon);
  if (result.error) {
    read.problem = *result.error;
  } else {
    read.rules = std::move(result.ruleset_install_prefs);
  }
  return read;
}

bool IsHarmless(APIPermissionID id) {
  switch (id) {
    case APIPermissionID::kActiveTab:
    case APIPermissionID::kAlarms:
    case APIPermissionID::kContextMenus:
    case APIPermissionID::kDeclarativeNetRequest:
    case APIPermissionID::kIdle:
    case APIPermissionID::kOffscreen:
    case APIPermissionID::kScripting:
    case APIPermissionID::kStorage:
    case APIPermissionID::kUnlimitedStorage:
    case APIPermissionID::kWebRequest:
    case APIPermissionID::kWebRequestAuthProvider:
    case APIPermissionID::kWebRequestBlocking:
      return true;
    default:
      return false;
  }
}

std::vector<std::string> Wishes(const PermissionSet& wanted,
                                const PermissionSet& whole) {
  std::vector<std::string> list;
  if (wanted.ShouldWarnAllHosts()) {
    list.push_back("pages *");
  } else {
    std::set<std::string> hosts;
    for (const URLPattern& host : wanted.effective_hosts()) {
      hosts.insert((host.match_subdomains() ? "*." : "") + host.host());
    }
    for (const std::string& host : hosts) {
      list.push_back("pages " + host);
    }
  }
  const auto has = [](const PermissionSet& set, APIPermissionID id) {
    return set.HasAPIPermission(id);
  };
  const bool reaches = !whole.effective_hosts().is_empty();
  const bool changes = has(wanted, APIPermissionID::kWebRequestBlocking) ||
                       (has(whole, APIPermissionID::kWebRequestBlocking) &&
                        !wanted.effective_hosts().is_empty());
  if (reaches && changes) {
    list.push_back("requests change");
  } else if (reaches && (has(wanted, APIPermissionID::kWebRequest) ||
                         (has(whole, APIPermissionID::kWebRequest) &&
                          !wanted.effective_hosts().is_empty()))) {
    list.push_back("requests see");
  }
  if (has(wanted, APIPermissionID::kDeclarativeNetRequest)) {
    list.push_back("requests block");
  }
  if (has(wanted, APIPermissionID::kWebRequestAuthProvider)) {
    list.push_back("sign-in");
  }
  for (const extensions::APIPermission* each : wanted.apis()) {
    if (!IsHarmless(each->id())) {
      list.push_back(each->name());
    }
  }
  return list;
}

void Question(const Extension& addon,
              const std::string& why,
              std::vector<std::string> wishes,
              base::OnceCallback<void(bool)> done) {
  std::vector<std::string> parts = {why, addon.name(), addon.VersionString()};
  std::ranges::move(wishes, std::back_inserter(parts));
  Ask(0, EngineAskAddon, addon.id(), Joined(parts),
      base::BindOnce([](base::OnceCallback<void(bool)> done, bool yes,
                        const std::string& text) { std::move(done).Run(yes); },
                     std::move(done)));
}

void Install(base::WeakPtr<BrowserContext> context,
             Addons::Done done,
             Read read) {
  if (!Addons::Serves(context.get())) {
    return;
  }
  if (!read.problem.empty()) {
    std::move(done).Run(std::string(), read.problem);
    return;
  }
  const std::string id = read.addon->id();
  extensions::ExtensionRegistrar::Get(context.get())
      ->OnExtensionInstalled(read.addon.get(), syncer::StringOrdinal(),
                             extensions::kInstallFlagInstallImmediately,
                             std::move(read.rules));
  if (PrefService* prefs = user_prefs::UserPrefs::Get(context.get())) {
    prefs->CommitPendingWrite();
  }
  std::move(done).Run(id, std::string());
}

void Index(base::WeakPtr<BrowserContext> context,
           Addons::Done done,
           Read read) {
  extensions::GetExtensionFileTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&ReadRules, std::move(read)),
      base::BindOnce(&Install, context, std::move(done)));
}

void Decide(base::WeakPtr<BrowserContext> context,
            bool may_ask,
            Addons::Done done,
            Read read) {
  if (!Addons::Serves(context.get())) {
    return;
  }
  if (!read.addon) {
    std::move(done).Run(std::string(), read.problem);
    return;
  }
  const Extension& addon = *read.addon;
  ExtensionPrefs* prefs = ExtensionPrefs::Get(context.get());
  const std::optional<ExtensionPrefs::InstallRecord> before =
      prefs->GetInstalledExtensionInfo(addon.id());
  const PermissionSet& wanted =
      extensions::PermissionsParser::GetRequiredPermissions(&addon);
  const std::unique_ptr<PermissionSet> granted =
      prefs->GetGrantedPermissions(addon.id());
  const bool more = !before || !granted || !granted->Contains(wanted);
  if (!more) {
    const std::string* version =
        before->extension_manifest
            ? before->extension_manifest->FindString("version")
            : nullptr;
    if (version && *version == addon.VersionString() &&
        before->extension_path == addon.path() &&
        !extensions::ExtensionRegistry::Get(context.get())
             ->GetInstalledExtension(addon.id())) {
      extensions::ExtensionRegistrar::Get(context.get())
          ->AddExtension(read.addon);
      extensions::RuntimeEventRouter::DispatchOnStartupEvent(context.get(),
                                                             addon.id());
      std::move(done).Run(addon.id(), std::string());
      return;
    }
    Index(context, std::move(done), std::move(read));
    return;
  }
  if (!may_ask) {
    std::move(done).Run(std::string(), "more");
    return;
  }
  const std::unique_ptr<PermissionSet> added =
      granted ? PermissionSet::CreateDifference(wanted, *granted)
              : wanted.Clone();
  std::vector<std::string> wishes = Wishes(*added, wanted);
  AddonsSettled(true);
  Question(addon, before ? "update" : "install", std::move(wishes),
           base::BindOnce(
               [](base::WeakPtr<BrowserContext> context, Addons::Done done,
                  Read read, bool yes) {
                 if (yes) {
                   Index(context, std::move(done), std::move(read));
                 } else {
                   std::move(done).Run(std::string(), "refused");
                 }
               },
               context, std::move(done), std::move(read)));
}

class Consent : public extensions::ExtensionInstallPromptClient {
 public:
  void OnInstallSuccess(scoped_refptr<const Extension> addon,
                        SkBitmap* icon) override {}
  void OnInstallFailure(const extensions::CrxInstallError& error) override {}
  void SetUseAppInstalledBubble(bool use) override {}
  void SetSkipPostInstallUI(bool skip) override {}
  void ConfirmInstall(DoneCallback done, const Extension* addon) override {
    std::move(done).Run(DoneCallbackPayload(Result::ABORTED));
  }
  void ConfirmReEnable(DoneCallback done,
                       const Extension* addon,
                       BrowserContext* context) override {
    std::move(done).Run(DoneCallbackPayload(Result::ABORTED));
  }
  void ShowInstallDialog(DoneCallback done,
                         const Extension* addon,
                         const SkBitmap* icon) override {
    std::move(done).Run(DoneCallbackPayload(Result::ABORTED));
  }
  void ConfirmPermissions(
      DoneCallback done,
      const Extension* addon,
      std::unique_ptr<const PermissionSet> wanted) override {
    const std::unique_ptr<const PermissionSet> whole =
        PermissionSet::CreateUnion(
            extensions::PermissionsParser::GetRequiredPermissions(addon),
            *wanted);
    std::vector<std::string> wishes = Wishes(*wanted, *whole);
    if (wishes.empty()) {
      std::move(done).Run(DoneCallbackPayload(Result::ACCEPTED));
      return;
    }
    Question(*addon, "more", std::move(wishes),
             base::BindOnce(
                 [](DoneCallback done, bool yes) {
                   std::move(done).Run(DoneCallbackPayload(
                       yes ? Result::ACCEPTED : Result::USER_CANCELED));
                 },
                 std::move(done)));
  }
};

}

std::unique_ptr<extensions::ExtensionInstallPromptClient> MakeConsent() {
  return std::make_unique<Consent>();
}

void ReadAddon(BrowserContext* context,
               const base::FilePath& folder,
               bool may_ask,
               Addons::Done done) {
  extensions::GetExtensionFileTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&ReadFolder, folder),
      base::BindOnce(&Decide, context->GetWeakPtr(), may_ask, std::move(done)));
}

}
