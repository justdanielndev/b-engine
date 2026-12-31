#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/post_job.h"
#include "base/task/task_runner.h"
#include "base/task/task_traits.h"
#include "components/sync/model/string_ordinal.h"
#include "content/public/browser/browser_context.h"
#include "crypto/hash.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "engine/sealed.h"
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
#include "extensions/common/permissions/permissions_data.h"

namespace engine {
namespace {

using content::BrowserContext;
using extensions::Extension;
using extensions::ExtensionPrefs;
using extensions::PermissionSet;
using extensions::mojom::APIPermissionID;

constexpr size_t kMostKept = 2;
constexpr size_t kPiece = 1 << 18;
constexpr size_t kMostAtOnce = 8;

bool g_sure = false;

struct Sums {
  std::string code;
  std::string rules;
};

struct Read {
  scoped_refptr<Extension> addon;
  bool sealed = false;
  bool known = false;
  std::optional<Sums> kept;
  Sums sums;
  base::DictValue rules;
  std::string problem;
};

using Sum = std::array<uint8_t, crypto::hash::kSha256Size>;

struct One {
  std::string name;
  int64_t size;
  Sum sum = {};
};

bool ReadFile(const base::FilePath& file, One& one) {
  base::File from(file, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (!from.IsValid()) {
    return false;
  }
  crypto::hash::Hasher sum(crypto::hash::kSha256);
  std::vector<uint8_t> piece(
      static_cast<size_t>(std::min<int64_t>(kPiece, one.size)));
  for (int64_t left = one.size; left > 0;) {
    const std::optional<size_t> got = from.ReadAtCurrentPos(
        base::span(piece).first(static_cast<size_t>(
            std::min<int64_t>(static_cast<int64_t>(piece.size()), left))));
    if (!got || !*got) {
      return false;
    }
    sum.Update(base::span(piece).first(*got));
    left -= static_cast<int64_t>(*got);
  }
  sum.Finish(one.sum);
  return true;
}

Sums SumsOf(const base::FilePath& folder) {
  std::vector<One> files;
  base::FileEnumerator each(folder, true,
                            base::FileEnumerator::FILES |
                                base::FileEnumerator::DIRECTORIES |
                                base::FileEnumerator::SHOW_SYM_LINKS);
  for (base::FilePath one = each.Next(); !one.empty(); one = each.Next()) {
    const base::FileEnumerator::FileInfo info = each.GetInfo();
    if (info.IsDirectory() || one.BaseName().value() == ".DS_Store") {
      continue;
    }
    base::FilePath name;
    if (!S_ISREG(info.stat().st_mode) ||
        !folder.AppendRelativePath(one, &name)) {
      return {};
    }
    files.push_back({name.value(), info.GetSize()});
  }
  if (each.GetError() != base::File::FILE_OK) {
    return {};
  }
  std::ranges::sort(files, {}, &One::name);
  std::atomic<size_t> next = 0;
  std::atomic<bool> good = true;
  base::PostJob(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
      base::BindRepeating(
          [](const base::FilePath& folder, base::span<One> all,
             std::atomic<size_t>* next, std::atomic<bool>* good,
             base::JobDelegate* job) {
            for (size_t at = (*next)++; at < all.size(); at = (*next)++) {
              if (!ReadFile(folder.Append(all[at].name), all[at])) {
                *good = false;
              }
              if (job->ShouldYield()) {
                return;
              }
            }
          },
          folder, base::span(files), &next, &good),
      base::BindRepeating(
          [](size_t all, std::atomic<size_t>* next, size_t) {
            const size_t left = all - std::min(all, next->load());
            return std::min(kMostAtOnce, left);
          },
          files.size(), &next))
      .Join();
  if (!good) {
    return {};
  }
  crypto::hash::Hasher code(crypto::hash::kSha256);
  crypto::hash::Hasher rules(crypto::hash::kSha256);
  for (const One& one : files) {
    crypto::hash::Hasher& all =
        one.name.starts_with("_metadata/") ? rules : code;
    all.Update(base::U64ToLittleEndian(one.name.size()));
    all.Update(one.name);
    all.Update(base::U64ToLittleEndian(static_cast<uint64_t>(one.size)));
    all.Update(one.sum);
  }
  const auto told = [](crypto::hash::Hasher& sum) {
    std::array<uint8_t, crypto::hash::kSha256Size> all;
    sum.Finish(all);
    return base::HexEncode(all);
  };
  return {told(code), told(rules)};
}

std::vector<uint8_t> SumsKey() {
  return base::ToVector(KeyFor("added"));
}

base::DictValue ReadSums() {
  for (const char* name : {"Added", "Added.copy"}) {
    std::optional<base::DictValue> all = base::JSONReader::ReadDict(
        ReadKept(Folder().Append(name), SumsKey()), base::JSON_PARSE_RFC);
    if (all) {
      return std::move(*all);
    }
  }
  return base::DictValue();
}

void WriteSums(const base::DictValue& all) {
  const std::string text = base::WriteJson(all).value_or(std::string());
  if (!text.empty()) {
    WriteKept(Folder().Append("Added"), SumsKey(), text);
    WriteKept(Folder().Append("Added.copy"), SumsKey(), text);
  }
}

void Remember(const std::string& id, const std::string& version, Sums sums) {
  base::DictValue all = ReadSums();
  base::ListValue* list = all.EnsureList(id);
  list->EraseIf([&version](const base::Value& one) {
    const std::string* its =
        one.is_dict() ? one.GetDict().FindString("version") : nullptr;
    return !its || *its == version;
  });
  while (list->size() >= kMostKept) {
    list->erase(list->begin());
  }
  list->Append(base::DictValue()
                   .Set("version", version)
                   .Set("code", sums.code)
                   .Set("rules", sums.rules));
  WriteSums(all);
}

void ForgetSums(const std::string& id) {
  base::DictValue all = ReadSums();
  if (all.Remove(id)) {
    WriteSums(all);
  }
}

void Compare(Read& read) {
  const Extension& addon = *read.addon;
  read.sealed =
      Seals() && addon.path().DirName().BaseName().value() == addon.id();
  if (!read.sealed) {
    return;
  }
  read.sums = SumsOf(addon.path());
  const base::DictValue all = ReadSums();
  const base::ListValue* list = all.FindList(addon.id());
  if (!list) {
    return;
  }
  read.known = true;
  for (const base::Value& one : *list) {
    const base::DictValue* its = one.GetIfDict();
    const std::string* version = its ? its->FindString("version") : nullptr;
    const std::string* code = its ? its->FindString("code") : nullptr;
    const std::string* rules = its ? its->FindString("rules") : nullptr;
    if (version && code && rules && *version == addon.VersionString()) {
      read.kept = Sums{*code, *rules};
    }
  }
}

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
  } else {
    Compare(read);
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
  if (read.sealed && read.problem.empty()) {
    Sums now = SumsOf(read.addon->path());
    if (now.code.empty() || now.code != read.sums.code) {
      read.problem = "changed";
    } else {
      Remember(read.addon->id(), read.addon->VersionString(), std::move(now));
    }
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
  const bool runs = extensions::ExtensionRegistry::Get(context.get())
                        ->GetInstalledExtension(addon.id());
  if (read.sealed &&
      (read.sums.code.empty() ||
       (read.kept ? read.kept->code != read.sums.code
                  : !runs && (read.known || (g_sure && before))))) {
    std::move(done).Run(std::string(), "changed");
    return;
  }
  const bool same_rules = !read.kept || read.kept->rules == read.sums.rules;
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
        before->extension_path == addon.path() && same_rules && !runs) {
      if (read.sealed && !read.kept) {
        extensions::GetExtensionFileTaskRunner()->PostTask(
            FROM_HERE, base::BindOnce(&Remember, addon.id(),
                                      addon.VersionString(), read.sums));
      }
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
            addon->permissions_data()->active_permissions(), *wanted);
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

void SureOfAddons(bool on) {
  g_sure = on;
}

void ForgetAddon(BrowserContext* context, const std::string& id) {
  if (!extensions::ExtensionRegistry::Get(context)->GetInstalledExtension(
          id)) {
    ExtensionPrefs::Get(context)->DeleteExtensionPrefs(id);
  }
  if (Seals()) {
    extensions::GetExtensionFileTaskRunner()->PostTask(
        FROM_HERE, base::BindOnce(&ForgetSums, id));
  }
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
