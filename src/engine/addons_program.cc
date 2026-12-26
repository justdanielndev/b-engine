#include "engine/addons_program.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/files/file_descriptor_watcher_posix.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/path_service.h"
#include "base/posix/eintr_wrapper.h"
#include "base/process/kill.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_util.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"
#include "base/threading/sequence_bound.h"
#include "base/values.h"
#include "build/build_config.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "engine/addons.h"
#include "engine/host.h"
#include "extensions/browser/api/messaging/native_message_host.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/api/messaging/message.h"
#include "extensions/common/api/messaging/port_id.h"
#include "extensions/common/extension.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr size_t kMostIn = 1024 * 1024;
constexpr size_t kMostAbout = 64 * 1024;
constexpr size_t kHeader = 4;
constexpr char kDecided[] = "programs";
constexpr char kOnce[] = "once";

struct Found {
  base::FilePath path;
  std::string about;
  std::string problem;
};

struct Started {
  Started() = default;
  Started(Started&&) = default;
  Started& operator=(Started&&) = default;
  ~Started() {
    in.reset();
    out.reset();
    if (process.IsValid()) {
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
          base::BindOnce(&base::EnsureProcessTerminated, std::move(process)));
    }
  }

  base::Process process;
  base::ScopedFD in;
  base::ScopedFD out;
};

using extensions::NativeMessageHost;
using Decision = base::OnceCallback<void(bool)>;

std::map<std::string, std::vector<Decision>>& Waiting() {
  static base::NoDestructor<std::map<std::string, std::vector<Decision>>> all;
  return *all;
}

bool GoodName(const std::string& name) {
  return !name.empty() && name.front() != '.' && name.back() != '.' &&
         !name.contains("..") && std::ranges::all_of(name, [](char c) {
           return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '.' ||
                  c == '_';
         });
}

std::vector<base::FilePath> Folders() {
  base::FilePath home;
  base::PathService::Get(base::DIR_HOME, &home);
#if BUILDFLAG(IS_MAC)
  const base::FilePath own = home.Append("Library/Application Support");
  return {own.Append("Google/Chrome/NativeMessagingHosts"),
          own.Append("Chromium/NativeMessagingHosts"),
          base::FilePath("/Library/Google/Chrome/NativeMessagingHosts"),
          base::FilePath(
              "/Library/Application Support/Chromium/NativeMessagingHosts")};
#else
  const base::FilePath own = home.Append(".config");
  return {own.Append("google-chrome/NativeMessagingHosts"),
          own.Append("chromium/NativeMessagingHosts"),
          base::FilePath("/etc/opt/chrome/native-messaging-hosts"),
          base::FilePath("/etc/chromium/native-messaging-hosts")};
#endif
}

Found Look(const std::string& name, const std::string& addon) {
  Found found;
  if (!GoodName(name)) {
    found.problem = NativeMessageHost::kInvalidNameError;
    return found;
  }
  found.problem = NativeMessageHost::kNotFoundError;
  std::string text;
  for (const base::FilePath& folder : Folders()) {
    if (base::ReadFileToStringWithMaxSize(folder.Append(name + ".json"), &text,
                                          kMostAbout)) {
      break;
    }
    text.clear();
  }
  const std::optional<base::DictValue> about =
      base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC);
  if (!about) {
    return found;
  }
  const std::string* own = about->FindString("name");
  const std::string* type = about->FindString("type");
  const std::string* path = about->FindString("path");
  const std::string* words = about->FindString("description");
  const base::ListValue* addons = about->FindList("allowed_origins");
  if (!own || *own != name || !type || *type != "stdio" || !path || !addons ||
      !base::FilePath(*path).IsAbsolute()) {
    return found;
  }
  const bool allowed = std::ranges::any_of(*addons, [&](const base::Value& each) {
    const GURL origin(each.is_string() ? each.GetString() : std::string());
    return origin.SchemeIs(extensions::kExtensionScheme) &&
           origin.host() == addon;
  });
  found.problem =
      allowed ? std::string() : NativeMessageHost::kForbiddenError;
  found.path = base::FilePath(*path);
  found.about = words ? *words : std::string();
  return found;
}

Started Launch(const base::FilePath& path, const std::string& addon) {
  Started started;
  std::array<int, 2> out;
  std::array<int, 2> in;
  if (HANDLE_EINTR(pipe(out.data())) != 0) {
    return started;
  }
  base::ScopedFD out_theirs(out[0]);
  started.out.reset(out[1]);
  if (HANDLE_EINTR(pipe(in.data())) != 0) {
    return started;
  }
  started.in.reset(in[0]);
  base::ScopedFD in_theirs(in[1]);
  base::LaunchOptions options;
  options.fds_to_remap.emplace_back(out_theirs.get(), STDIN_FILENO);
  options.fds_to_remap.emplace_back(in_theirs.get(), STDOUT_FILENO);
  options.current_directory = path.DirName();
#if BUILDFLAG(IS_MAC)
  options.disclaim_responsibility = true;
#else
  options.allow_new_privs = true;
#endif
  base::CommandLine line(path);
  line.AppendArg(std::string(extensions::kExtensionScheme) + "://" + addon +
                 "/");
  started.process = base::LaunchProcess(line, options);
  if (!base::SetNonBlocking(started.in.get()) ||
      !base::SetNonBlocking(started.out.get())) {
    started.in.reset();
  }
  return started;
}

void Decided(base::WeakPtr<content::BrowserContext> context,
             const std::string& addon,
             const std::string& key,
             bool yes,
             const std::string& text) {
  auto waiting = Waiting().extract(addon + " " + key);
  if (Addons::Serves(context.get()) && text != kOnce &&
      (yes || text != kLater) &&
      extensions::ExtensionRegistry::Get(context.get())
          ->GetInstalledExtension(addon)) {
    auto* prefs = extensions::ExtensionPrefs::Get(context.get());
    const base::DictValue* before = prefs->ReadPrefAsDict(addon, kDecided);
    base::DictValue all = before ? before->Clone() : base::DictValue();
    all.Set(key, yes);
    prefs->UpdateExtensionPref(addon, kDecided, base::Value(std::move(all)));
  }
  if (waiting) {
    for (Decision& each : waiting.mapped()) {
      std::move(each).Run(yes);
    }
  }
}

void Decide(base::WeakPtr<content::BrowserContext> context,
            const std::string& addon,
            const std::string& name,
            const Found& found,
            Decision done) {
  const extensions::Extension* known =
      Addons::Serves(context.get())
          ? extensions::ExtensionRegistry::Get(context.get())
                ->GetInstalledExtension(addon)
          : nullptr;
  if (!known) {
    std::move(done).Run(false);
    return;
  }
  const std::string key = name + " " + found.path.value();
  const base::DictValue* before =
      extensions::ExtensionPrefs::Get(context.get())
          ->ReadPrefAsDict(addon, kDecided);
  const base::Value* said = before ? before->Find(key) : nullptr;
  if (said && said->is_bool()) {
    std::move(done).Run(said->GetBool());
    return;
  }
  std::vector<Decision>& waiting = Waiting()[addon + " " + key];
  waiting.push_back(std::move(done));
  if (waiting.size() == 1) {
    Ask(0, EngineAskProgram, addon,
        Joined({known->name(), found.about, found.path.value()}),
        base::BindOnce(&Decided, context, addon, key));
  }
}

using Say = base::RepeatingCallback<void(const std::string&)>;

class Program {
 public:
  Program(base::WeakPtr<content::BrowserContext> context,
          const std::string& addon,
          const std::string& name,
          Say say,
          Say end)
      : context_(std::move(context)),
        addon_(addon),
        name_(name),
        say_(std::move(say)),
        end_(std::move(end)) {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&Look, name_, addon_),
        base::BindOnce(&Program::HaveLooked, weak_.GetWeakPtr()));
  }

  ~Program() {
    reading_.reset();
    writing_.reset();
  }

  void Take(const std::string& json) {
    if (closed_) {
      return;
    }
    const auto size =
        base::U32ToNativeEndian(static_cast<uint32_t>(json.size()));
    std::string whole(size.begin(), size.end());
    whole += json;
    queue_.push_back(std::move(whole));
    Write();
  }

 private:
  void HaveLooked(Found found) {
    if (!found.problem.empty()) {
      Close(found.problem);
      return;
    }
    const base::FilePath path = found.path;
    content::GetUIThreadTaskRunner({})->PostTask(
        FROM_HERE,
        base::BindOnce(&Decide, context_, addon_, name_, std::move(found),
                       base::BindPostTaskToCurrentDefault(
                           base::BindOnce(&Program::HaveDecided,
                                          weak_.GetWeakPtr(), path))));
  }

  void HaveDecided(const base::FilePath& path, bool yes) {
    if (!yes) {
      Close(NativeMessageHost::kForbiddenError);
      return;
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&Launch, path, addon_),
        base::BindOnce(&Program::HaveLaunched, weak_.GetWeakPtr()));
  }

  void HaveLaunched(Started started) {
    started_ = std::move(started);
    if (!started_.process.IsValid() || !started_.in.is_valid()) {
      Close(NativeMessageHost::kFailedToStartError);
      return;
    }
    reading_ = base::FileDescriptorWatcher::WatchReadable(
        started_.in.get(),
        base::BindRepeating(&Program::Read, base::Unretained(this)));
    Write();
  }

  void Read() {
    std::array<char, 1 << 16> part;
    const ssize_t got = HANDLE_EINTR(
        read(started_.in.get(), part.data(), part.size()));
    if (got < 0 && errno == EAGAIN) {
      return;
    }
    if (got <= 0) {
      Close(got ? NativeMessageHost::kHostInputOutputError
                : NativeMessageHost::kNativeHostExited);
      return;
    }
    incoming_.append(part.data(), static_cast<size_t>(got));
    size_t used = 0;
    while (incoming_.size() - used >= kHeader) {
      const size_t size = base::U32FromNativeEndian(
          base::as_byte_span(incoming_).subspan(used).first<kHeader>());
      if (size > kMostIn) {
        Close(NativeMessageHost::kHostInputOutputError);
        return;
      }
      if (incoming_.size() - used < kHeader + size) {
        break;
      }
      say_.Run(incoming_.substr(used + kHeader, size));
      used += kHeader + size;
    }
    incoming_.erase(0, used);
  }

  void Write() {
    if (closed_ || !reading_) {
      return;
    }
    while (!queue_.empty()) {
      const std::string& first = queue_.front();
      const base::span<const char> left = base::span(first).subspan(written_);
      const ssize_t put =
          HANDLE_EINTR(write(started_.out.get(), left.data(), left.size()));
      if (put < 0 && errno == EAGAIN) {
        if (!writing_) {
          writing_ = base::FileDescriptorWatcher::WatchWritable(
              started_.out.get(),
              base::BindRepeating(&Program::Write, base::Unretained(this)));
        }
        return;
      }
      if (put < 0) {
        Close(NativeMessageHost::kHostInputOutputError);
        return;
      }
      written_ += static_cast<size_t>(put);
      if (written_ == first.size()) {
        queue_.pop_front();
        written_ = 0;
      }
    }
    writing_.reset();
  }

  void Close(const std::string& problem) {
    if (std::exchange(closed_, true)) {
      return;
    }
    reading_.reset();
    writing_.reset();
    started_.in.reset();
    started_.out.reset();
    end_.Run(problem);
  }

  const base::WeakPtr<content::BrowserContext> context_;
  const std::string addon_;
  const std::string name_;
  const Say say_;
  const Say end_;
  Started started_;
  std::unique_ptr<base::FileDescriptorWatcher::Controller> reading_;
  std::unique_ptr<base::FileDescriptorWatcher::Controller> writing_;
  std::string incoming_;
  std::deque<std::string> queue_;
  size_t written_ = 0;
  bool closed_ = false;
  base::WeakPtrFactory<Program> weak_{this};
};

class Wire : public extensions::MessagePort {
 public:
  Wire(content::BrowserContext* context,
       base::WeakPtr<ChannelDelegate> channel,
       const std::string& addon,
       const extensions::PortId& port,
       const std::string& name)
      : MessagePort(std::move(channel), port) {
    program_ = base::SequenceBound<Program>(
        content::GetIOThreadTaskRunner({}), context->GetWeakPtr(), addon, name,
        base::BindPostTaskToCurrentDefault(
            base::BindRepeating(&Wire::Say, weak_.GetWeakPtr())),
        base::BindPostTaskToCurrentDefault(
            base::BindRepeating(&Wire::End, weak_.GetWeakPtr())));
  }

  bool IsValidPort() override { return true; }

  void DispatchOnMessage(extensions::Message message) override {
    program_.AsyncCall(&Program::Take).WithArgs(message.data());
  }

 private:
  void Say(const std::string& text) {
    if (weak_channel_delegate_) {
      weak_channel_delegate_->PostMessage(port_id_,
                                          extensions::Message(text, false));
    }
  }

  void End(const std::string& problem) {
    if (weak_channel_delegate_) {
      weak_channel_delegate_->CloseChannel(port_id_, problem);
    }
  }

  base::SequenceBound<Program> program_;
  base::WeakPtrFactory<Wire> weak_{this};
};

}

std::unique_ptr<extensions::MessagePort> OpenProgram(
    content::BrowserContext* context,
    base::WeakPtr<extensions::MessagePort::ChannelDelegate> channel,
    const std::string& addon,
    const extensions::PortId& port,
    const std::string& name) {
  return std::make_unique<Wire>(context, std::move(channel), addon, port, name);
}

void ForgetPrograms(content::BrowserContext* context, std::string_view addon) {
  const std::string id(addon);
  if (context && extensions::ExtensionRegistry::Get(context)
                     ->GetInstalledExtension(id)) {
    extensions::ExtensionPrefs::Get(context)->UpdateExtensionPref(
        id, kDecided, std::nullopt);
  }
}

}
