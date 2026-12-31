#include "engine/files.h"

#include <algorithm>
#include <array>
#include <vector>

#include "base/base_paths.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/path_service.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/file_system_access_permission_grant.h"
#include "content/public/browser/file_system_access_write_item.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "third_party/blink/public/mojom/file_system_access/file_system_access_manager.mojom.h"
#include "ui/shell_dialogs/select_file_dialog.h"
#include "ui/shell_dialogs/select_file_dialog_factory.h"
#include "ui/shell_dialogs/selected_file_info.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr base::TimeDelta kRefused = base::Minutes(1);

using blink::mojom::PermissionStatus;
using Outcome =
    content::FileSystemAccessPermissionGrant::PermissionRequestOutcome;
using Result =
    content::FileSystemAccessPermissionContext::SensitiveEntryResult;

base::FilePath Home() {
  base::FilePath home;
  base::PathService::Get(base::DIR_HOME, &home);
  return home;
}

bool Within(const base::FilePath& folder, const base::FilePath& path) {
  return folder == path || folder.IsParent(path);
}

bool Private(const base::FilePath& home,
             const base::FilePath& ours,
             const base::FilePath& given,
             bool folder) {
  const base::FilePath path = base::MakeAbsoluteFilePath(given);
  const base::FilePath real = path.empty() ? given : path;
  const base::FilePath cloud =
      home.Append("Library").Append("Mobile Documents");
  if (Within(cloud, real)) {
    return false;
  }
  for (const char* one :
       {"/System", "/Library", "/usr", "/bin", "/sbin", "/etc", "/var/db",
        "/private/etc", "/private/var/db", "/dev", "/proc", "/sys", "/boot",
        "/Applications", "/opt"}) {
    if (Within(base::FilePath(one), real)) {
      return true;
    }
  }
  if (Within(home.Append("Library"), real) || Within(ours, real)) {
    return true;
  }
  base::FilePath rest;
  if (home.AppendRelativePath(real, &rest) &&
      rest.value().starts_with(".")) {
    return true;
  }
  if (!folder) {
    return false;
  }
  for (const base::FilePath& one :
       {home, home.Append("Desktop"), home.Append("Documents"),
        home.Append("Downloads"), ours}) {
    if (Within(real, one)) {
      return true;
    }
  }
  return false;
}

class Whose : public ui::SelectFilePolicy {
 public:
  Whose(EngineTab tab, std::string site) : tab(tab), site(std::move(site)) {}

  bool CanOpenSelectFileDialog() override { return true; }
  void SelectFileDenied() override {}

  const EngineTab tab;
  const std::string site;
};

class Picker : public ui::SelectFileDialog {
 public:
  Picker(Listener* listener, std::unique_ptr<ui::SelectFilePolicy> whose)
      : ui::SelectFileDialog(listener, std::move(whose)) {}

  bool IsRunning(gfx::NativeWindow window) const override {
    return request_ != 0;
  }

  void ListenerDestroyed() override {
    listener_ = nullptr;
    if (const EngineRequest request = std::exchange(request_, 0)) {
      Forget(request);
    }
  }

 private:
  ~Picker() override = default;

  bool HasMultipleFileTypeChoicesImpl() override { return false; }

  void SelectFileImpl(Type type,
                      const std::u16string& title,
                      const base::FilePath& start,
                      const FileTypeInfo* types,
                      int index,
                      const base::FilePath::StringType& extension,
                      gfx::NativeWindow window,
                      const GURL* caller) override {
    const bool file = type == SELECT_OPEN_FILE ||
                      type == SELECT_OPEN_MULTI_FILE ||
                      type == SELECT_SAVEAS_FILE;
    std::string detail = type == SELECT_OPEN_MULTI_FILE ? "many"
                         : type == SELECT_SAVEAS_FILE   ? "save"
                         : file                         ? "one"
                                                        : "folder";
    if (file && types &&
        (type == SELECT_SAVEAS_FILE || !types->include_all_files)) {
      auto lists = types->extensions;
      if (index > 1 && static_cast<size_t>(index) <= lists.size()) {
        std::rotate(lists.begin(), lists.begin() + index - 1,
                    lists.begin() + index);
      }
      for (const auto& list : lists) {
        for (const std::string& one : list) {
          detail += ",." + one;
        }
      }
    }
    const auto* whose = static_cast<const Whose*>(select_file_policy());
    auto answer = base::BindPostTaskToCurrentDefault(base::BindOnce(
        &Picker::Answered, scoped_refptr<Picker>(this), type));
    if (!whose || !whose->tab) {
      std::move(answer).Run(false, std::string());
      return;
    }
    request_ = Ask(whose->tab, EngineAskFiles, whose->site,
                   Joined({detail, start.value()}), std::move(answer));
  }

  void Answered(Type type, bool yes, const std::string& text) {
    request_ = 0;
    Listener* listener = std::exchange(listener_, nullptr);
    if (!listener) {
      return;
    }
    std::vector<base::FilePath> paths;
    for (const std::string& name :
         base::SplitString(text, std::string_view("\0", 1),
                           base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      base::FilePath path(name);
      if (path.IsAbsolute() && !path.ReferencesParent()) {
        paths.push_back(std::move(path));
      }
    }
    if (!yes || paths.empty() ||
        (type != SELECT_OPEN_MULTI_FILE && paths.size() > 1)) {
      listener->FileSelectionCanceled();
    } else if (type == SELECT_OPEN_MULTI_FILE) {
      listener->MultiFilesSelected(
          ui::FilePathListToSelectedFileInfoList(paths));
    } else {
      listener->FileSelected(ui::SelectedFileInfo(paths[0]), 0);
    }
  }

  EngineRequest request_ = 0;
};

class Pickers : public ui::SelectFileDialogFactory {
 public:
  ui::SelectFileDialog* Create(
      ui::SelectFileDialog::Listener* listener,
      std::unique_ptr<ui::SelectFilePolicy> whose) override {
    return new Picker(listener, std::move(whose));
  }
};

class Grant : public content::FileSystemAccessPermissionGrant {
 public:
  Grant(base::WeakPtr<Files> files,
        const url::Origin& origin,
        const content::PathInfo& path,
        bool folder,
        bool write)
      : files_(std::move(files)),
        origin_(origin),
        path_(path),
        folder_(folder),
        write_(write) {}

 private:
  ~Grant() override = default;

  PermissionStatus GetStatus() override {
    if (!files_ || refused_) {
      return PermissionStatus::DENIED;
    }
    return files_->Has(origin_, path_.path, write_) ? PermissionStatus::GRANTED
                                                    : PermissionStatus::ASK;
  }

  base::FilePath GetPath() override { return path_.path; }
  std::string GetDisplayName() override { return path_.display_name; }

  void RequestPermission(
      content::GlobalRenderFrameHostId id,
      UserActivationState activation,
      base::OnceCallback<void(Outcome)> callback) override {
    if (GetStatus() != PermissionStatus::ASK) {
      std::move(callback).Run(refused_ ? Outcome::kUserDenied
                                       : Outcome::kUserGranted);
      return;
    }
    content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
    const EngineTab tab =
        frame ? Tab::IdOf(content::WebContents::FromRenderFrameHost(frame))
              : 0;
    if (!tab) {
      std::move(callback).Run(Outcome::kInvalidFrame);
      return;
    }
    if (files_->Refused(origin_, path_.path, write_)) {
      std::move(callback).Run(Outcome::kUserDenied);
      return;
    }
    if (activation == UserActivationState::kRequired &&
        !frame->HasTransientUserActivation()) {
      std::move(callback).Run(Outcome::kNoUserActivation);
      return;
    }
    if (origin_ != frame->GetMainFrame()->GetLastCommittedOrigin()) {
      std::move(callback).Run(Outcome::kThirdPartyContext);
      return;
    }
    Ask(tab, EngineAskFolder, origin_.Serialize(),
        Joined({write_ ? "write" : "read", folder_ ? "folder" : "file",
                path_.path.value()}),
        base::BindOnce(&Grant::Answered, this, std::move(callback)));
  }

  void Answered(base::OnceCallback<void(Outcome)> callback,
                bool yes,
                const std::string& text) {
    if (!yes && text == kLater) {
      std::move(callback).Run(Outcome::kUserDismissed);
      return;
    }
    if (yes && files_) {
      files_->Allow(origin_, path_.path, write_);
    } else {
      refused_ = true;
      if (files_) {
        files_->Refuse(origin_, path_.path, write_);
      }
    }
    std::move(callback).Run(yes ? Outcome::kUserGranted
                                : Outcome::kUserDenied);
    NotifyPermissionStatusChanged();
  }

  base::WeakPtr<Files> files_;
  const url::Origin origin_;
  const content::PathInfo path_;
  const bool folder_;
  const bool write_;
  bool refused_ = false;
};

}

std::unique_ptr<ui::SelectFilePolicy> PickerFor(
    content::WebContents* contents) {
  static const bool ready = [] {
    ui::SelectFileDialog::SetFactory(std::make_unique<Pickers>());
    return true;
  }();
  return std::make_unique<Whose>(
      ready && contents ? Tab::IdOf(contents) : 0,
      contents ? contents->GetPrimaryMainFrame()
                     ->GetLastCommittedOrigin()
                     .Serialize()
               : std::string());
}

Files::Files() = default;

Files::~Files() = default;

bool Files::Has(const url::Origin& origin,
                const base::FilePath& path,
                bool write) const {
  for (base::FilePath at = path;; at = at.DirName()) {
    if (allowed_.contains({origin, at, write})) {
      return true;
    }
    if (at == at.DirName()) {
      return false;
    }
  }
}

void Files::Refuse(const url::Origin& origin,
                   const base::FilePath& path,
                   bool write) {
  const base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(refused_, [now](const auto& one) { return one.second < now; });
  refused_[{origin, path, write}] = now + kRefused;
}

bool Files::Refused(const url::Origin& origin,
                    const base::FilePath& path,
                    bool write) const {
  const auto found = refused_.find({origin, path, write});
  return found != refused_.end() &&
         found->second >= base::TimeTicks::Now();
}

void Files::Allow(const url::Origin& origin,
                  const base::FilePath& path,
                  bool write) {
  allowed_.emplace(origin, path, write);
}

void Files::Forget(std::string_view host) {
  std::erase_if(allowed_, [&](const auto& one) {
    return std::get<0>(one).host() == host;
  });
  std::erase_if(last_, [&](const auto& one) {
    return one.first.first.host() == host;
  });
}

scoped_refptr<content::FileSystemAccessPermissionGrant>
Files::GetReadPermissionGrant(const url::Origin& origin,
                              const content::PathInfo& path,
                              HandleType type,
                              AccessTrigger trigger) {
  if (trigger == AccessTrigger::kOpen || trigger == AccessTrigger::kSave ||
      trigger == AccessTrigger::kDragAndDrop) {
    Allow(origin, path.path, false);
  }
  return base::MakeRefCounted<Grant>(weak_.GetWeakPtr(), origin, path,
                                     type == HandleType::kDirectory, false);
}

scoped_refptr<content::FileSystemAccessPermissionGrant>
Files::GetWritePermissionGrant(const url::Origin& origin,
                               const content::PathInfo& path,
                               HandleType type,
                               AccessTrigger trigger) {
  if (trigger == AccessTrigger::kSave) {
    Allow(origin, path.path, true);
  }
  return base::MakeRefCounted<Grant>(weak_.GetWeakPtr(), origin, path,
                                     type == HandleType::kDirectory, true);
}

void Files::ConfirmSensitiveEntryAccess(
    const url::Origin& origin,
    const content::PathInfo& path,
    HandleType type,
    AccessTrigger trigger,
    content::GlobalRenderFrameHostId frame,
    base::OnceCallback<void(SensitiveEntryResult)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()},
      base::BindOnce(&Private, Home(), Folder(), path.path,
                     type == HandleType::kDirectory),
      base::BindOnce(
          [](base::OnceCallback<void(SensitiveEntryResult)> callback,
             bool secret) {
            std::move(callback).Run(secret ? Result::kAbort
                                           : Result::kAllowed);
          },
          std::move(callback)));
}

void Files::PerformAfterWriteChecks(
    std::unique_ptr<content::FileSystemAccessWriteItem> item,
    content::GlobalRenderFrameHostId frame,
    base::OnceCallback<void(AfterWriteCheckResult)> callback) {
  std::move(callback).Run(AfterWriteCheckResult::kAllow);
}

bool Files::IsFileTypeDangerous(const base::FilePath& path) {
  static constexpr std::array<std::string_view, 16> kRuns = {
      ".app",     ".command",  ".tool",    ".terminal", ".pkg",   ".mpkg",
      ".scpt",    ".scptd",    ".applescript", ".workflow", ".action",
      ".webloc",  ".inetloc",  ".fileloc", ".mobileconfig", ".jar"};
  const std::string end = base::ToLowerASCII(path.FinalExtension());
  return std::ranges::find(kRuns, end) != kRuns.end();
}

base::expected<void, std::string> Files::CanShowFilePicker(
    content::RenderFrameHost* frame) {
  return base::ok();
}

bool Files::CanObtainReadPermission(const url::Origin& origin) {
  return true;
}

bool Files::CanObtainWritePermission(const url::Origin& origin) {
  return true;
}

void Files::SetLastPickedDirectory(const url::Origin& origin,
                                   const std::string& id,
                                   const content::PathInfo& path) {
  last_[{origin, id}] = path;
}

content::PathInfo Files::GetLastPickedDirectory(const url::Origin& origin,
                                                const std::string& id) {
  auto found = last_.find({origin, id});
  return found == last_.end() ? content::PathInfo() : found->second;
}

base::FilePath Files::GetWellKnownDirectoryPath(
    blink::mojom::WellKnownDirectory directory,
    const url::Origin& origin) {
  using Known = blink::mojom::WellKnownDirectory;
  switch (directory) {
    case Known::kDirDesktop:
      return Home().Append("Desktop");
    case Known::kDirDownloads:
      return Home().Append("Downloads");
    case Known::kDirMusic:
      return Home().Append("Music");
    case Known::kDirPictures:
      return Home().Append("Pictures");
    case Known::kDirVideos:
      return Home().Append("Movies");
    default:
      return Home().Append("Documents");
  }
}

std::u16string Files::GetPickerTitle(
    const blink::mojom::FilePickerOptionsPtr& options) {
  return std::u16string();
}

void Files::NotifyEntryMoved(const url::Origin& origin,
                             const content::PathInfo& before,
                             const content::PathInfo& after) {
  for (bool write : {false, true}) {
    if (Has(origin, before.path, write)) {
      Allow(origin, after.path, write);
      allowed_.erase({origin, before.path, write});
    }
  }
}

void Files::NotifyEntryModified(const url::Origin& origin,
                                const content::PathInfo& path) {}

void Files::NotifyEntryRemoved(const url::Origin& origin,
                               const content::PathInfo& path) {}

void Files::OnFileCreatedFromShowSaveFilePicker(
    const GURL& page,
    const storage::FileSystemURL& url) {}

void Files::CheckPathsAgainstEnterprisePolicy(
    std::vector<content::PathInfo> entries,
    content::GlobalRenderFrameHostId frame,
    EntriesAllowedByEnterprisePolicyCallback callback) {
  std::move(callback).Run(std::move(entries));
}

}
