#include "engine/fresh.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>

#include "base/barrier_callback.h"
#include "base/barrier_closure.h"
#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/posix/eintr_wrapper.h"
#include "base/power_monitor/power_monitor.h"
#include "base/process/kill.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "build/build_config.h"
#include "content/public/browser/browser_child_process_host_iterator.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/child_process_data.h"
#include "content/public/browser/child_process_host.h"
#include "content/public/browser/child_process_termination_info.h"
#include "content/public/browser/gpu_utils.h"
#include "content/public/browser/network_service_instance.h"
#include "content/public/browser/spare_render_process_host_manager.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/common/process_type.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/front.h"
#include "engine/host.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "services/network/public/mojom/network_service.mojom.h"

namespace engine {
namespace {

constexpr base::TimeDelta kLongestAnswer = base::Seconds(8);
constexpr base::TimeDelta kLongestStart = base::Seconds(20);
constexpr base::TimeDelta kLongestCount = base::Seconds(3);
constexpr base::TimeDelta kTrial = base::Seconds(10);
constexpr int kMostEarly = 2;

class Round : public base::SupportsUserData::Data {
 public:
  explicit Round(int number) : number(number) {}

  const int number;
};

const void* const kRound = &kRound;

int RoundOf(const content::RenderProcessHost* host) {
  const auto* round = static_cast<const Round*>(host->GetUserData(kRound));
  return round ? round->number : 0;
}

bool Fits(const base::FilePath& program) {
  int ends[2];
  if (pipe(ends) != 0) {
    return false;
  }
  const base::ScopedFD out(ends[0]);
  base::ScopedFD in(ends[1]);
  fcntl(out.get(), F_SETFD, FD_CLOEXEC);
  fcntl(in.get(), F_SETFD, FD_CLOEXEC);
  base::LaunchOptions options;
  options.fds_to_remap.emplace_back(in.get(), STDOUT_FILENO);
  base::CommandLine line(program);
  line.AppendSwitch(kNear);
  base::Process teller = base::LaunchProcess(line, options);
  if (!teller.IsValid()) {
    return false;
  }
  in.reset();
  std::string heard;
  const base::TimeTicks end = base::TimeTicks::Now() + kLongestAnswer;
  while (heard.size() < 16 && !heard.ends_with('\n')) {
    pollfd one = {out.get(), POLLIN, 0};
    const base::TimeDelta left = end - base::TimeTicks::Now();
    std::array<char, 16> text;
    if (!left.is_positive() ||
        HANDLE_EINTR(poll(&one, 1, left.InMilliseconds() + 1)) != 1) {
      break;
    }
    const ssize_t got = HANDLE_EINTR(read(out.get(), text.data(), text.size()));
    if (got <= 0) {
      break;
    }
    heard.append(text.begin(), text.begin() + got);
  }
  kill(teller.Pid(), SIGKILL);
  base::EnsureProcessTerminated(std::move(teller));
  return heard == base::NumberToString(NearVersion()) + "\n" &&
         TrustedAt(program);
}

base::FilePath Variant(const base::FilePath& program, int flags) {
#if BUILDFLAG(IS_MAC)
  const char* kind = flags == content::ChildProcessHost::CHILD_RENDERER
                         ? " (Renderer)"
                     : flags == content::ChildProcessHost::CHILD_GPU ? " (GPU)"
                                                                     : "";
  const std::string name = program.BaseName().value() + kind;
  return program.DirName()
      .DirName()
      .DirName()
      .DirName()
      .Append(name + ".app")
      .Append("Contents")
      .Append("MacOS")
      .Append(name);
#else
  return program;
#endif
}

std::optional<struct stat> MarkOf(const base::FilePath& program) {
  struct stat mark;
  if (access(program.value().c_str(), X_OK) != 0 ||
      stat(program.value().c_str(), &mark) != 0) {
    return std::nullopt;
  }
  return mark;
}

bool IsNetwork(const content::ChildProcessData& data) {
  return data.metrics_name == network::mojom::NetworkService::Name_;
}

}

uint32_t NearVersion() {
#include "engine/near.inc"
}

Fresh& Fresh::Get() {
  static base::NoDestructor<Fresh> fresh;
  return *fresh;
}

void Fresh::Start() {
  if (std::exchange(started_, true)) {
    return;
  }
  content::BrowserChildProcessObserver::Add(this);
  if (auto* power = base::PowerMonitor::GetInstance();
      power->IsInitialized()) {
    power->AddPowerSuspendObserver(this);
  }
}

void Fresh::Stop() {
  weak_.InvalidateWeakPtrs();
  counting_.InvalidateWeakPtrs();
  slow_.Stop();
  counters_.clear();
  watched_.RemoveAllObservations();
  if (std::exchange(started_, false)) {
    content::BrowserChildProcessObserver::Remove(this);
    base::PowerMonitor::GetInstance()->RemovePowerSuspendObserver(this);
  }
}

uint32_t Fresh::State() const {
  if (program_.empty()) {
    return EngineMendNone;
  }
  return EngineMendPages | (roads_ == round_ ? EngineMendRoads : 0) |
         (pictures_ == round_ ? EngineMendPictures : 0);
}

uint32_t Fresh::Mend(const base::FilePath& program, bool quiet) {
  if (!started_) {
    return EngineMendNone;
  }
  base::FilePath own;
  base::PathService::Get(base::FILE_EXE, &own);
  if (program == own) {
    return EngineMendPages | EngineMendRoads | EngineMendPictures;
  }
  if (!asked_.empty()) {
    return State() | EngineMendAsking;
  }
  if (program.empty()) {
    return State();
  }
  if (program == unfit_) {
    unfit_.clear();
    return State() | EngineMendUnfit;
  }
  if (program == program_ && Same()) {
    if (quiet) {
      Rest();
    }
    return State();
  }
  if (program == program_) {
    Leave();
  }
  mark_ = MarkOf(program);
  if (!mark_) {
    return State();
  }
  asked_ = program;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&Fits, program),
      base::BindOnce(&Fresh::Heard, weak_.GetWeakPtr()));
  return State() | EngineMendAsking;
}

void Fresh::Heard(bool near) {
  if (!near) {
    Refuse();
    return;
  }
  auto& spares = content::SpareRenderProcessHostManager::Get();
  spares.CleanupSparesForTesting();
  trying_ = asked_;
  content::RenderProcessHost* host =
      spares.WarmupSpare(Client::Get()->profile(false));
  trying_.clear();
  if (!host || !host->IsInitializedAndNotDead()) {
    Refuse();
    return;
  }
  proof_ = host->GetID();
  slow_.Start(FROM_HERE, kLongestStart,
              base::BindOnce(&Fresh::Refuse, base::Unretained(this)));
}

void Fresh::Refuse() {
  slow_.Stop();
  proof_ = content::ChildProcessId();
  unfit_ = std::exchange(asked_, base::FilePath());
  Client::Get()->Renew();
}

void Fresh::Take() {
  slow_.Stop();
  proof_ = content::ChildProcessId();
  program_ = std::exchange(asked_, base::FilePath());
  taken_ = mark_;
  early_ = 0;
  ++round_;
}

bool Fresh::Same() const {
  const auto now = MarkOf(program_);
  return now && taken_ && now->st_dev == taken_->st_dev &&
         now->st_ino == taken_->st_ino && now->st_size == taken_->st_size;
}

void Fresh::Drop() {
  if (program_.empty()) {
    return;
  }
  unfit_ = program_;
  Leave();
}

void Fresh::Leave() {
  if (program_.empty()) {
    return;
  }
  program_.clear();
  early_ = 0;
  ++round_;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<Fresh> fresh) {
                       if (fresh) {
                         Client::Get()->Renew();
                       }
                     },
                     weak_.GetWeakPtr()));
}

base::FilePath Fresh::Program(int flags, content::ChildProcessId process) {
  const bool proof = !trying_.empty();
  if (!proof && !program_.empty() && !Same()) {
    Leave();
  }
  if (content::RenderProcessHost* host =
          process ? content::RenderProcessHost::FromID(process) : nullptr) {
    host->SetUserData(kRound,
                      std::make_unique<Round>(round_ + (proof ? 1 : 0)));
    if ((proof || !program_.empty()) && !watched_.IsObservingSource(host)) {
      watched_.AddObservation(host);
    }
  }
  const base::FilePath& program = proof ? trying_ : program_;
  return program.empty() ? base::FilePath() : Variant(program, flags);
}

bool Fresh::Stale(content::RenderProcessHost* host) const {
  return host && host->IsInitializedAndNotDead() && RoundOf(host) < round_;
}

void Fresh::RenderProcessReady(content::RenderProcessHost* host) {
  watched_.RemoveObservation(host);
  early_ = 0;
  if (host->GetID() == proof_) {
    Take();
  }
}

void Fresh::RenderProcessExited(
    content::RenderProcessHost* host,
    const content::ChildProcessTerminationInfo& info) {
  if (host->GetID() == proof_) {
    Refuse();
  } else if (RoundOf(host) == round_ &&
             (info.status == base::TERMINATION_STATUS_LAUNCH_FAILED ||
              info.status == base::TERMINATION_STATUS_PROCESS_CRASHED ||
              info.status == base::TERMINATION_STATUS_ABNORMAL_TERMINATION) &&
             ++early_ == kMostEarly) {
    Drop();
  }
}

void Fresh::RenderProcessHostDestroyed(content::RenderProcessHost* host) {
  watched_.RemoveObservation(host);
  if (host->GetID() == proof_) {
    Refuse();
  }
}

void Fresh::BrowserChildProcessLaunchedAndConnected(
    const content::ChildProcessData& data,
    const base::Process& process) {
  if (IsNetwork(data)) {
    roads_ = round_;
  } else if (data.process_type == content::PROCESS_TYPE_GPU) {
    pictures_ = round_;
  }
}

void Fresh::BrowserChildProcessCrashed(
    const content::ChildProcessData& data,
    const content::ChildProcessTerminationInfo& info) {
  Failed(data);
}

void Fresh::BrowserChildProcessLaunchFailed(
    const content::ChildProcessData& data,
    const content::ChildProcessTerminationInfo& info) {
  Failed(data);
}

void Fresh::Failed(const content::ChildProcessData& data) {
  if (!cut_.is_null() && base::TimeTicks::Now() - cut_ < kTrial &&
      (IsNetwork(data) || data.process_type == content::PROCESS_TYPE_GPU)) {
    Drop();
  }
}

void Fresh::OnResume() {
  if (!program_.empty() && roads_ != round_) {
    CutRoads();
  }
}

void Fresh::Rest() {
  if (!cut_.is_null() && base::TimeTicks::Now() - cut_ < kTrial) {
    return;
  }
  if (roads_ != round_) {
    CutRoads();
  }
  if (pictures_ != round_) {
    CutPictures();
  }
}

void Fresh::CutRoads() {
  if (busy_ || !Client::Get()->MayCutRoads()) {
    return;
  }
  busy_ = true;
  content::GetNetworkService()->Busy(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
      base::BindOnce(&Fresh::RoadsCounted, weak_.GetWeakPtr(), false), 1u, 1u));
}

void Fresh::RoadsCounted(bool flushed, uint32_t loads, uint32_t lines) {
  if (loads || lines || !Client::Get()->MayCutRoads() || program_.empty()) {
    busy_ = false;
    return;
  }
  if (!flushed) {
    Flush();
    return;
  }
  busy_ = false;
  for (content::BrowserChildProcessHostIterator one(
           content::PROCESS_TYPE_UTILITY);
       !one.Done(); ++one) {
    if (IsNetwork(one.GetData()) && one.GetProcess().IsValid()) {
      cut_ = base::TimeTicks::Now();
      one.GetProcess().Terminate(0, false);
      return;
    }
  }
}

void Fresh::Flush() {
  std::vector<network::mojom::CookieManager*> all;
  Client::Get()->profile(false)->ForEachLoadedStoragePartition(
      [&](content::StoragePartition* partition) {
        all.push_back(partition->GetCookieManagerForBrowserProcess());
      });
  const base::RepeatingClosure done = base::BarrierClosure(
      all.size(),
      base::BindOnce(
          [](base::WeakPtr<Fresh> fresh) {
            if (fresh) {
              content::GetNetworkService()->Busy(
                  mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                      base::BindOnce(&Fresh::RoadsCounted, fresh, true), 1u,
                      1u));
            }
          },
          weak_.GetWeakPtr()));
  for (network::mojom::CookieManager* cookies : all) {
    cookies->FlushCookieStore(
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(base::OnceClosure(done)));
  }
}

void Fresh::CutPictures() {
  if (!counters_.empty()) {
    return;
  }
  std::vector<content::RenderProcessHost*> hosts;
  for (auto host = content::RenderProcessHost::AllHostsIterator();
       !host.IsAtEnd(); host.Advance()) {
    if (host.GetCurrentValue()->IsInitializedAndNotDead()) {
      hosts.push_back(host.GetCurrentValue());
    }
  }
  if (hosts.empty()) {
    PicturesCounted({});
    return;
  }
  const auto count = base::BarrierCallback<uint32_t>(
      hosts.size(),
      base::BindOnce(&Fresh::PicturesCounted, counting_.GetWeakPtr()));
  for (content::RenderProcessHost* host : hosts) {
    host->BindReceiver(counters_.emplace_back().BindNewPipeAndPassReceiver());
    counters_.back()->Count(
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(base::BindOnce(count), 1u));
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&Fresh::PicturesCounted, counting_.GetWeakPtr(),
                     std::vector<uint32_t>{1u}),
      kLongestCount);
}

void Fresh::PicturesCounted(const std::vector<uint32_t>& all) {
  counting_.InvalidateWeakPtrs();
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::make_unique<std::vector<mojo::Remote<mojom::Drawings>>>(
                     std::exchange(counters_, {})));
  if (std::ranges::any_of(all, [](uint32_t one) { return one != 0; }) ||
      program_.empty()) {
    return;
  }
  cut_ = base::TimeTicks::Now();
  content::KillGpuProcess();
}

}

uint32_t EngineMend(EngineText folder, bool quiet) {
  const base::FilePath path(engine::View(folder));
  return engine::Fresh::Get().Mend(
      path.IsAbsolute() ? engine::ProgramIn(path) : base::FilePath(), quiet);
}
