#include "engine/fresh.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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

constexpr base::TimeDelta kLongestAnswer = base::Seconds(30);
constexpr base::TimeDelta kLongestStart = base::Seconds(40);
constexpr base::TimeDelta kLongestCount = base::Seconds(3);
constexpr base::TimeDelta kTrial = base::Seconds(10);
constexpr base::TimeDelta kWatch = base::Minutes(1);
constexpr base::TimeDelta kLongestTrust = base::Hours(12);
constexpr base::TimeDelta kPause = base::Seconds(2);
constexpr base::TimeDelta kLongPause = base::Minutes(1);
constexpr base::TimeDelta kFirstWait = base::Seconds(10);
constexpr base::TimeDelta kLongestWait = base::Hours(1);
constexpr int kMostEarly = 3;

class Round : public base::SupportsUserData::Data {
 public:
  explicit Round(int number) : number(number) {}

  const int number;
  base::TimeTicks used;
};

const void* const kRound = &kRound;

int RoundOf(const content::RenderProcessHost* host) {
  const auto* round = static_cast<const Round*>(host->GetUserData(kRound));
  return round ? round->number : 0;
}

bool Fits(const base::FilePath& program) {
  if (!TrustedAt(program)) {
    return false;
  }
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
  return heard == base::NumberToString(NearVersion()) + "\n";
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

std::vector<base::FilePath> PartsOf(const base::FilePath& program) {
#if BUILDFLAG(IS_MAC)
  return {program, Variant(program, content::ChildProcessHost::CHILD_RENDERER),
          Variant(program, content::ChildProcessHost::CHILD_GPU),
          program.DirName().DirName().DirName().DirName().DirName().Append(
              "Engine")};
#else
  return {program};
#endif
}

Fresh::Mark MarkOf(const base::FilePath& program) {
  Fresh::Mark mark;
  for (const base::FilePath& part : PartsOf(program)) {
    struct stat about;
    if (stat(part.value().c_str(), &about) != 0) {
      return {};
    }
#if BUILDFLAG(IS_MAC)
    const timespec& changed = about.st_mtimespec;
#else
    const timespec& changed = about.st_mtim;
#endif
    mark.push_back({static_cast<int64_t>(about.st_dev),
                    static_cast<int64_t>(about.st_ino),
                    static_cast<int64_t>(about.st_size),
                    static_cast<int64_t>(changed.tv_sec),
                    static_cast<int64_t>(changed.tv_nsec)});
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
  for (content::BrowserChildProcessHostIterator one; !one.Done(); ++one) {
    lives_[one.GetData().GetChildProcessId()];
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
  prover_.reset();
  count_.Reset();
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
  LookAtPages();
  if (!asked_.empty()) {
    return State() | EngineMendAsking;
  }
  if (program.empty()) {
    return State();
  }
  const Mark mark = MarkOf(program);
  if (program == program_ && mark == taken_) {
    if (quiet) {
      Rest();
    }
    return State();
  }
  if (program == program_) {
    Leave();
  }
  if (mark.empty()) {
    return State();
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  if (mark == unfit_ && now < unfit_until_) {
    return State() | EngineMendUnfit;
  }
  if (now < not_before_) {
    return State();
  }
  asked_ = program;
  asking_ = mark;
  if (mark == fitted_) {
    Prove();
    return State() | (asked_.empty() ? 0 : EngineMendAsking);
  }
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
    unfit_ = asking_;
    unfit_until_ = base::TimeTicks::Max();
    Forget();
    return;
  }
  fitted_ = asking_;
  Prove();
}

void Fresh::Prove() {
  if (asked_.empty() || MarkOf(asked_) != asking_) {
    Later(kPause);
    return;
  }
  auto& spares = content::SpareRenderProcessHostManager::Get();
  spares.CleanupSparesForTesting();
  trying_ = asked_;
  content::RenderProcessHost* host =
      spares.WarmupSpare(Client::Get()->profile(false));
  trying_.clear();
  if (!host || !host->IsInitializedAndNotDead()) {
    Later(kLongPause);
    return;
  }
  proof_ = host->GetID();
  slow_.Start(FROM_HERE, kLongestStart,
              base::BindOnce(&Fresh::Refuse, base::Unretained(this)));
}

void Fresh::Proved(content::ChildProcessId process, bool good) {
  if (process != proof_) {
    return;
  }
  if (good) {
    Take();
  } else {
    Refuse();
  }
}

void Fresh::Refuse() {
  const bool again = Again();
  unfit_ = asking_;
  unfit_until_ = base::TimeTicks::Now() + kLongestTrust;
  Forget();
  if (again) {
    Leave();
  }
}

void Fresh::Later(base::TimeDelta pause) {
  not_before_ = base::TimeTicks::Now() + pause;
  Forget();
}

void Fresh::Forget() {
  slow_.Stop();
  proof_ = content::ChildProcessId();
  prover_.reset();
  asked_.clear();
  asking_.clear();
  Renew();
}

void Fresh::Renew() {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<Fresh> fresh) {
                       if (fresh && fresh->StaleSpare()) {
                         Client::Get()->Renew();
                       }
                     },
                     weak_.GetWeakPtr()));
}

bool Fresh::Again() const {
  return !program_.empty() && asked_ == program_ && asking_ == taken_;
}

void Fresh::Take() {
  if (Again()) {
    Forget();
    return;
  }
  slow_.Stop();
  proof_ = content::ChildProcessId();
  prover_.reset();
  program_ = std::exchange(asked_, base::FilePath());
  taken_ = std::exchange(asking_, Mark());
  good_ = false;
  early_ = 0;
  cut_ = base::TimeTicks();
  released_ = base::TimeTicks();
  ++round_;
  Renew();
}

void Fresh::Drop() {
  if (program_.empty()) {
    return;
  }
  unfit_ = taken_;
  unfit_until_ = base::TimeTicks::Now() + kLongestTrust;
  Leave();
}

void Fresh::Leave() {
  if (program_.empty()) {
    return;
  }
  program_.clear();
  taken_.clear();
  ++round_;
  Renew();
}

void Fresh::LookAtPages() {
  if (good_ || program_.empty()) {
    return;
  }
  for (auto host = content::RenderProcessHost::AllHostsIterator();
       !host.IsAtEnd(); host.Advance()) {
    auto* round =
        static_cast<Round*>(host.GetCurrentValue()->GetUserData(kRound));
    if (!round || round->number != round_ ||
        !host.GetCurrentValue()->IsInitializedAndNotDead() ||
        host.GetCurrentValue()->IsUnused()) {
      continue;
    }
    const base::TimeTicks now = base::TimeTicks::Now();
    if (round->used.is_null()) {
      round->used = now;
    } else if (now - round->used > kTrial) {
      good_ = true;
      return;
    }
  }
}

base::FilePath Fresh::Program(int flags, content::ChildProcessId process) {
  const bool proof = !trying_.empty();
  if (!proof && !program_.empty() && MarkOf(program_) != taken_) {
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

bool Fresh::StaleSpare() const {
  return std::ranges::any_of(
      content::SpareRenderProcessHostManager::Get().GetSpares(),
      [&](content::RenderProcessHost* host) {
        return RoundOf(host) != round_;
      });
}

void Fresh::RenderProcessReady(content::RenderProcessHost* host) {
  if (host->GetID() != proof_) {
    return;
  }
  prover_.reset();
  host->BindReceiver(prover_.BindNewPipeAndPassReceiver());
  prover_->Prove(base::BindOnce(&Fresh::Proved, weak_.GetWeakPtr(), proof_));
}

void Fresh::RenderProcessExited(
    content::RenderProcessHost* host,
    const content::ChildProcessTerminationInfo& info) {
  const bool failed =
      info.status == base::TERMINATION_STATUS_LAUNCH_FAILED ||
      info.status == base::TERMINATION_STATUS_PROCESS_CRASHED ||
      info.status == base::TERMINATION_STATUS_ABNORMAL_TERMINATION;
  if (host->GetID() == proof_) {
    if (failed) {
      Refuse();
    } else {
      Later(kPause);
    }
    return;
  }
  LookAtPages();
  if (failed && !good_ && !program_.empty() && RoundOf(host) == round_ &&
      ++early_ >= kMostEarly && asked_.empty()) {
    early_ = 0;
    asked_ = program_;
    asking_ = taken_;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Fresh::Prove, weak_.GetWeakPtr()));
  }
}

void Fresh::RenderProcessHostDestroyed(content::RenderProcessHost* host) {
  watched_.RemoveObservation(host);
  if (host->GetID() == proof_) {
    Later(kPause);
  }
}

void Fresh::BrowserChildProcessLaunchedAndConnected(
    const content::ChildProcessData& data,
    const base::Process& process) {
  lives_[data.GetChildProcessId()] = {round_, base::TimeTicks::Now()};
  if (IsNetwork(data)) {
    roads_ = round_;
  } else if (data.process_type == content::PROCESS_TYPE_GPU) {
    pictures_ = round_;
  }
}

void Fresh::BrowserChildProcessHostDisconnected(
    const content::ChildProcessData& data) {
  lives_.erase(data.GetChildProcessId());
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
  if (program_.empty() ||
      (!IsNetwork(data) && data.process_type != content::PROCESS_TYPE_GPU)) {
    return;
  }
  const auto life = lives_.find(data.GetChildProcessId());
  const base::TimeTicks now = base::TimeTicks::Now();
  if (life != lives_.end() &&
      (life->second.round != round_ || now - life->second.since > kTrial ||
       cut_.is_null() || now - cut_ > kWatch)) {
    return;
  }
  Drop();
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
  pictures_first_ = !pictures_first_;
  if (pictures_ != round_ && (pictures_first_ || roads_ == round_)) {
    CutPictures();
  } else if (roads_ != round_) {
    CutRoads();
  }
}

void Fresh::Count(CountedCallback done) {
  if (count_) {
    std::move(done).Run(1, 1);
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
    std::move(done).Run(0, 0);
    return;
  }
  count_ = std::move(done);
  const auto each = base::BarrierCallback<Held>(
      hosts.size(),
      base::BindOnce(&Fresh::CountedAll, counting_.GetWeakPtr()));
  for (content::RenderProcessHost* host : hosts) {
    host->BindReceiver(counters_.emplace_back().BindNewPipeAndPassReceiver());
    counters_.back()->Count(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
        base::BindOnce(
            [](base::RepeatingCallback<void(Held)> each, uint32_t drawings,
               uint32_t workers) { each.Run({drawings, workers}); },
            each),
        1u, 1u));
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&Fresh::CountedAll, counting_.GetWeakPtr(),
                     std::vector<Held>{{1u, 1u}}),
      kLongestCount);
}

void Fresh::CountedAll(const std::vector<Held>& all) {
  counting_.InvalidateWeakPtrs();
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::make_unique<std::vector<mojo::Remote<mojom::Drawings>>>(
                     std::exchange(counters_, {})));
  uint32_t drawings = 0;
  uint32_t workers = 0;
  for (const auto& [some, others] : all) {
    drawings += some;
    workers += others;
  }
  std::move(count_).Run(drawings, workers);
}

void Fresh::CutRoads() {
  if (busy_ || !Client::Get()->MayCutRoads()) {
    return;
  }
  busy_ = true;
  Count(base::BindOnce(&Fresh::WorkersCounted, weak_.GetWeakPtr(), false));
}

void Fresh::WorkersCounted(bool flushed, uint32_t drawings, uint32_t workers) {
  if (workers) {
    busy_ = false;
    return;
  }
  auto done = mojo::WrapCallbackWithDefaultInvokeIfNotRun(
      base::BindOnce(&Fresh::RoadsCounted, weak_.GetWeakPtr(), flushed), 1u, 1u,
      true);
  content::GetNetworkService()->Busy(std::move(done));
}

void Fresh::RoadsCounted(bool flushed,
                         uint32_t loads,
                         uint32_t lines,
                         bool known) {
  if (loads || lines || known || program_.empty() ||
      !Client::Get()->MayCutRoads()) {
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
              fresh->Count(
                  base::BindOnce(&Fresh::WorkersCounted, fresh, true));
            }
          },
          weak_.GetWeakPtr()));
  for (network::mojom::CookieManager* cookies : all) {
    cookies->FlushCookieStore(
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(base::OnceClosure(done)));
  }
}

void Fresh::CutPictures() {
  if (!count_) {
    Count(base::BindOnce(&Fresh::PicturesCounted, weak_.GetWeakPtr()));
  }
}

void Fresh::Release() {
  const base::TimeTicks now = base::TimeTicks::Now();
  if (!released_.is_null() && now - released_ < wait_) {
    return;
  }
  wait_ = released_.is_null() ? kFirstWait : std::min(2 * wait_, kLongestWait);
  released_ = now;
  for (auto host = content::RenderProcessHost::AllHostsIterator();
       !host.IsAtEnd(); host.Advance()) {
    if (host.GetCurrentValue()->IsInitializedAndNotDead()) {
      mojo::Remote<mojom::Drawings> drawings;
      host.GetCurrentValue()->BindReceiver(
          drawings.BindNewPipeAndPassReceiver());
      drawings->Release();
    }
  }
}

void Fresh::PicturesCounted(uint32_t drawings, uint32_t workers) {
  if (program_.empty()) {
    return;
  }
  if (drawings) {
    Release();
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
