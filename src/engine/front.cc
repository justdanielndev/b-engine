#include "engine/front.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/to_vector.h"
#include "base/feature_list.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/numerics/checked_math.h"
#include "base/process/launch.h"
#include "base/run_loop.h"
#include "base/posix/eintr_wrapper.h"
#include "base/process/kill.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/task/single_thread_task_executor.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool/thread_pool_instance.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "build/build_config.h"
#include "content/public/app/content_main.h"
#include "content/public/app/content_main_delegate.h"
#include "content/public/common/content_client.h"
#include "content/public/common/content_switches.h"
#include "crypto/hmac.h"
#include "crypto/random.h"
#include "engine/back.h"
#include "engine/host.h"
#include "engine/link.mojom.h"
#include "engine/pulse.h"
#include "engine/sent.h"
#include "mojo/core/embedder/configuration.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/core/embedder/scoped_ipc_support.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/platform/named_platform_channel.h"
#include "mojo/public/cpp/system/isolated_connection.h"

namespace engine {
namespace {

constexpr char kFront[] = "front";
constexpr base::TimeDelta kAgain = base::Milliseconds(4);
constexpr int kTries = 5000;
constexpr base::TimeDelta kLongest = base::Seconds(30);
constexpr base::TimeDelta kMinute = base::Minutes(1);
constexpr base::TimeDelta kLongestKept = base::Seconds(2);
constexpr size_t kMostLosses = 5;
constexpr size_t kLargestKept = 1 << 20;
constexpr int kTrialTries = 2000;
constexpr int kLook = 16;
constexpr base::TimeDelta kLongestQuit = base::Seconds(10);
constexpr base::TimeDelta kLongestHello = base::Seconds(12);
constexpr int kMostFailed = 3;
constexpr size_t kMostClosed = 4096;
constexpr int kEnded = 0;
constexpr int kNeverCame = 3;
constexpr int kGaveUp = 4;

bool g_early = false;

base::ScopedFD& Warmed() {
  static base::NoDestructor<base::ScopedFD> pipe;
  return *pipe;
}

base::FilePath& Chosen() {
  static base::NoDestructor<base::FilePath> program;
  return *program;
}

base::Process& Child() {
  static base::NoDestructor<base::Process> child;
  return *child;
}

void Stop(base::Process& process, int how) {
  if (process.IsValid()) {
    kill(process.Pid(), how);
  }
}

base::ScopedFD Spawn() {
  int ends[2];
  if (pipe(ends) != 0) {
    return {};
  }
  base::ScopedFD out(ends[0]);
  base::ScopedFD in(ends[1]);
  fcntl(in.get(), F_SETFD, FD_CLOEXEC);
#if BUILDFLAG(IS_MAC)
  fcntl(in.get(), F_SETNOSIGPIPE, 1);
#endif
  base::CommandLine line(Chosen().empty() ? BackProgram() : Chosen());
  line.AppendSwitch(kBack);
  if (!Chosen().empty()) {
    Child() = SpawnHalted(line, out.get());
    if (Child().IsValid() &&
        (!Trusted(Child().Pid()) || !LetGo(Child().Pid()))) {
      Stop(Child(), SIGKILL);
      return {};
    }
    return Child().IsValid() ? std::move(in) : base::ScopedFD();
  }
  base::LaunchOptions options;
  options.fds_to_remap.emplace_back(out.get(), STDIN_FILENO);
  Child() = base::LaunchProcess(line, options);
  return Child().IsValid() ? std::move(in) : base::ScopedFD();
}

bool Gone(base::Process& process) {
  if (!process.IsValid()) {
    return true;
  }
  return HANDLE_EINTR(waitpid(process.Pid(), nullptr, WNOHANG)) ==
             process.Pid() ||
         (kill(process.Pid(), 0) != 0 && errno == ESRCH);
}

bool Launch() {
  Words words;
  words.Text(Folder().value());
  words.Text(Languages());
  words.Text(base::as_string_view(base::span(FileKey())));
  const mojo_base::BigBuffer raw = words.Take();
  std::vector<uint8_t> all(4 + raw.size());
  auto [size, rest] = base::span(all).split_at<4>();
  size.copy_from(base::U32ToLittleEndian(static_cast<uint32_t>(raw.size())));
  rest.copy_from(base::span<const uint8_t>(raw));
  base::ScopedFD warm = std::exchange(Warmed(), base::ScopedFD());
  if (warm.is_valid() && base::WriteFileDescriptor(warm.get(), all)) {
    return true;
  }
  const base::ScopedFD in = Spawn();
  return in.is_valid() && base::WriteFileDescriptor(in.get(), all);
}

struct Said {
  uint32_t what;
  bool first;
  Words words;
  Words key;
  base::TimeTicks until;
};

std::vector<Said>& Kept() {
  static base::NoDestructor<std::vector<Said>> all;
  return *all;
}

class Link : public mojom::Front {
 public:
  explicit Link(base::OnceClosure end) : end_(std::move(end)) {}

  void Try() {
    const bool early = std::exchange(g_early, false);
    mojo::NamedPlatformChannel::Options options;
    mojo::PlatformChannelEndpoint endpoint =
        mojo::NamedPlatformChannel::ConnectToServer(LinkName());
    if (!endpoint.is_valid()) {
      if (launched_ && Chosen().empty() && tries_ % kLook == kLook - 1 &&
          Child().IsValid() && Gone(Child())) {
        Child() = base::Process();
        launched_ = false;
        tries_ = 0;
      }
      if (!launched_) {
        if (Chosen().empty() && failed_++ >= kMostFailed) {
          End(told_ ? kGaveUp : kNeverCame);
          return;
        }
        launched_ = early || Launch();
      }
      if (!Chosen().empty() &&
          (!launched_ || tries_ > kTrialTries ||
           (tries_ % kLook == kLook - 1 && Gone(Child())))) {
        Return();
        return;
      }
      if (++tries_ > kTries) {
        End(told_ ? kGaveUp : kNeverCame);
        return;
      }
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::BindOnce(&Link::Try, weak_.GetWeakPtr()), kAgain);
      return;
    }
    connection_ = std::make_unique<mojo::IsolatedConnection>();
    back_.Bind(mojo::PendingRemote<mojom::Back>(
        connection_->Connect(std::move(endpoint)), 0));
    back_.set_disconnect_handler(
        base::BindOnce(&Link::Lost, base::Unretained(this)));
    slow_.Start(FROM_HERE, launched_ ? kLongest : kLongestHello,
                base::BindOnce(&Link::GiveUp, base::Unretained(this)));
    crypto::RandBytes(nonce_);
    back_->Greet(nonce_,
                 base::BindOnce(&Link::Greeted, base::Unretained(this)));
  }

  void SendSurely(uint32_t what, Words words) {
    if (in_) {
      Send(what, std::move(words));
    } else {
      later_.emplace_back(what, std::move(words));
    }
  }

  void Send(uint32_t what, Words words) {
    if (!in_) {
      return;
    }
    kept_for_.clear();
    const uint64_t number = sent_.Add(what, words);
    if (!inside_) {
      back_->Send(number, what, words.Take(),
                  base::BindOnce(&Sent::Seen, base::Unretained(&sent_),
                                 number));
    }
  }

  void SendLater(uint32_t what,
                 Words words,
                 base::OnceCallback<void(Reader)> done) {
    if (!in_) {
      std::move(done).Run(Reader());
      return;
    }
    kept_for_.clear();
    waiting_[++ticket_] = std::move(done);
    back_->Later(what, ticket_, words.Take());
  }

  Reader Ask(uint32_t what, Words words) {
    kept_for_.clear();
    if (!in_ || inside_) {
      return Reader();
    }
    mojo_base::BigBuffer answer;
    bool again = false;
    BeginAsk(Child().IsValid() ? Child().Pid() : 0);
    bool good = back_->Ask({}, false, what, words.Take(), &answer, &again);
    if (good && again && in_) {
      good = back_->Ask(sent_.Copies(), true, what, words.Take(), &answer,
                        &again);
    }
    EndAsk();
    return good ? Reader(base::span<const uint8_t>(answer)) : Reader();
  }

  std::string AskText(uint32_t what, Words words, bool keep) {
    const mojo_base::BigBuffer raw = words.Take();
    const std::string question =
        base::NumberToString(what) +
        std::string(base::as_string_view(base::span<const uint8_t>(raw)));
    if (kept_for_ == question) {
      kept_for_.clear();
      return std::move(kept_);
    }
    Reader read = Ask(what, std::move(words));
    std::string text = read.Text();
    if (keep && !text.empty()) {
      kept_for_ = question;
      kept_ = text;
    }
    return text;
  }

  bool KnownState(EngineTab tab, uint32_t& state) {
    auto it = facts_.find(tab);
    if (!hearing_ || it == facts_.end()) {
      return false;
    }
    state = it->second.state;
    return true;
  }

  bool FillsScreen(EngineTab tab) const { return whole_.contains(tab); }

  void Closed(EngineTab tab) {
    whole_.erase(tab);
    if (closed_.size() >= kMostClosed) {
      closed_.erase(closed_.begin());
    }
    closed_.insert(tab);
  }

  bool WasClosed(EngineTab tab) const { return closed_.contains(tab); }

  int code() const { return code_; }

  bool KnownText(EngineTab tab, uint32_t what, std::string& text) {
    auto it = facts_.find(tab);
    if (!hearing_ || it == facts_.end() || !it->second.texts.contains(what)) {
      return false;
    }
    text = it->second.texts[what];
    return true;
  }

  void GiveShot(EngineTab tab, void* context, EngineShotDone done) {
#if BUILDFLAG(IS_MAC)
    const auto surface = shot_of_ == tab
                             ? surface_
                             : base::apple::ScopedCFTypeRef<IOSurfaceRef>();
    if (shot_of_ == tab) {
      DropShot();
    }
    done(context, surface.get());
#else
    void* image = nullptr;
    if (shot_of_ == tab) {
      size_t size = 0;
      if (shot_width_ > 0 && shot_height_ > 0 &&
          base::CheckMul(shot_width_, shot_height_, 4).AssignIfValid(&size) &&
          size == shot_.size()) {
        image = ImageFrom(shot_width_, shot_height_, shot_);
      }
      DropShot();
    }
    done(context, image);
    DropImage(image);
#endif
  }

  EngineRenewal Renew(const base::FilePath& program, bool now) {
    if (!next_.empty() || (Renewed() && Chosen() == program)) {
      return EngineRenewalDone;
    }
    if (!asked_.empty()) {
      return EngineRenewalAsking;
    }
    if (!in_ || leaving_ || trial_ || !base::PathExists(program)) {
      return EngineRenewalNone;
    }
    if (program == unfit_) {
      unfit_.clear();
      return EngineRenewalUnfit;
    }
    if (program == fits_) {
      if (!now) {
        return EngineRenewalFits;
      }
      fits_.clear();
      next_ = program;
      back_->Quit();
      given_up_.Start(FROM_HERE, kLongestQuit,
                      base::BindOnce(&Link::Stay, base::Unretained(this)));
      return EngineRenewalDone;
    }
    int ends[2];
    if (now || pipe(ends) != 0) {
      return EngineRenewalNone;
    }
    answer_.reset(ends[0]);
    const base::ScopedFD out(ends[1]);
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[0], F_SETFL, O_NONBLOCK);
    base::LaunchOptions options;
    options.fds_to_remap.emplace_back(out.get(), STDOUT_FILENO);
    base::CommandLine line(program);
    line.AppendSwitch(kLink);
    teller_ = base::LaunchProcess(line, options);
    if (!teller_.IsValid()) {
      answer_.reset();
      return EngineRenewalUnfit;
    }
    asked_ = program;
    heard_.clear();
    looks_ = 0;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Link::Listen, weak_.GetWeakPtr()));
    return EngineRenewalAsking;
  }

  void Listen() {
    std::array<char, 16> text;
    const ssize_t got = HANDLE_EINTR(
        read(answer_.get(), text.data(), text.size()));
    if (got > 0) {
      heard_.append(text.begin(), text.begin() + got);
    }
    const bool over = got == 0 || heard_.size() > text.size() ||
                      heard_.ends_with('\n') || ++looks_ > kTrialTries;
    if (!over) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::BindOnce(&Link::Listen, weak_.GetWeakPtr()), kAgain);
      return;
    }
    answer_.reset();
    Stop(teller_, SIGKILL);
    base::EnsureProcessTerminated(std::move(teller_));
    base::FilePath program = std::exchange(asked_, base::FilePath());
    if (heard_ == base::NumberToString(LinkVersion()) + "\n") {
      fits_ = std::move(program);
    } else {
      unfit_ = std::move(program);
    }
  }

  bool Renewed() const { return in_ && !Chosen().empty(); }

  void Quit() {
    leaving_ = true;
    if (!in_) {
      Stop(Child(), SIGTERM);
      End(kEnded);
      return;
    }
    back_->Quit();
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Link::End, weak_.GetWeakPtr(), kEnded),
        base::Seconds(10));
  }

 private:
  void Greeted(const std::vector<uint8_t>& nonce,
               const std::vector<uint8_t>& proof) {
    if (proof != Proof("back", nonce_, nonce)) {
      GiveUp();
      return;
    }
    back_->Enter(LinkVersion(), Proof("front", nonce, nonce_), getpid(),
                 receiver_.BindNewEndpointAndPassRemote(),
                 base::BindOnce(&Link::Entered, base::Unretained(this)));
  }

  void Stay() { Stop(Child(), SIGKILL); }

  void GiveUp() {
    if (!told_ && !leaving_ && Chosen().empty() &&
        !std::exchange(freed_, true)) {
      const int pid = HolderOf(Folder()).engine;
      if (pid > 1 && pid != getpid() && Trusted(pid)) {
        kill(pid, SIGKILL);
      }
      Forget();
      After();
      return;
    }
    if (Chosen().empty() || leaving_) {
      End(leaving_ ? kEnded : told_ ? kGaveUp : kNeverCame);
    } else {
      Return();
    }
  }

  void Return() {
    slow_.Stop();
    proven_.Stop();
    trial_ = false;
    Chosen().clear();
    losses_.clear();
    Stop(Child(), SIGKILL);
    Forget();
    After();
  }

  void Forget() {
    slow_.Stop();
    back_.reset();
    receiver_.reset();
    connection_.reset();
    launched_ = false;
    tries_ = 0;
  }

  void After() {
    if (leaving_) {
      End(kEnded);
      return;
    }
    if (!Gone(Child()) && ++waits_ < 2 * kTrialTries) {
      if (waits_ == kTrialTries) {
        Stop(Child(), SIGKILL);
      }
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::BindOnce(&Link::After, weak_.GetWeakPtr()), kAgain);
      return;
    }
    waits_ = 0;
    Child() = base::Process();
    Try();
  }

  void Entered(bool fresh, int32_t pid, const std::string& program) {
    slow_.Stop();
    if (pid > 0 && (!Child().IsValid() || Child().Pid() != pid)) {
      Child() = base::Process::Open(pid);
    }
    if (Chosen().empty() &&
        base::MakeAbsoluteFilePath(BackProgram()) !=
            base::MakeAbsoluteFilePath(base::FilePath(program))) {
      Chosen() = base::FilePath(program);
    }
    if (trial_) {
      proven_.Start(FROM_HERE, kMinute,
                    base::BindOnce(&Link::Prove, base::Unretained(this)));
    }
    in_ = true;
    launched_ = false;
    tries_ = 0;
    failed_ = 0;
#if BUILDFLAG(IS_MAC)
    back_->Cocoa(GiveCocoa());
#endif
#if BUILDFLAG(IS_MAC)
    SayEars();
#endif
    if (!std::exchange(told_, true)) {
      Host().ready();
      return;
    }
    for (const bool first : {true, false}) {
      for (const Said& said : Kept()) {
        if (said.first != first || said.words.bytes().empty()) {
          continue;
        }
        if (said.until.is_null()) {
          Send(said.what, said.words.Copy());
          continue;
        }
        const int64_t left =
            (said.until - base::TimeTicks::Now()).InSeconds();
        if (left > 0) {
          Words words = said.key.Copy();
          words.Int(left);
          Send(said.what, std::move(words));
        }
      }
    }
    for (auto& [what, words] : std::exchange(later_, {})) {
      Send(what, std::move(words));
    }
    if (Host().lost) {
      Host().lost();
    }
  }

  void Lost() {
    slow_.Stop();
    in_ = false;
    back_.reset();
    receiver_.reset();
    connection_.reset();
    kept_for_.clear();
    auto waiting = std::exchange(waiting_, {});
    for (auto& [ticket, done] : waiting) {
      std::move(done).Run(Reader());
    }
    sent_.Clear();
    seen_ = 0;
    facts_.clear();
    whole_.clear();
    DropShot();
    for (const EngineTab tab : DropPlaces()) {
      Host().floated(tab, nullptr, 0, 0);
    }
    given_up_.Stop();
    if (!next_.empty() && !leaving_) {
      Chosen() = std::exchange(next_, base::FilePath());
      trial_ = true;
      Warmed().reset();
      launched_ = false;
      tries_ = 0;
      After();
      return;
    }
    if (trial_ && !leaving_) {
      Return();
      return;
    }
    const base::TimeTicks now = base::TimeTicks::Now();
    std::erase_if(losses_, [&](base::TimeTicks one) {
      return now - one > kMinute;
    });
    losses_.push_back(now);
    if (leaving_ || (told_ && !Host().lost) || losses_.size() > kMostLosses) {
      GiveUp();
      return;
    }
    launched_ = false;
    tries_ = 0;
    After();
  }

  void Prove() { trial_ = false; }

  void End(int code) {
    if (end_) {
      code_ = code;
      std::move(end_).Run();
    }
  }

  void Take(uint64_t number, uint32_t what, base::span<const uint8_t> words) {
    if (number <= seen_) {
      return;
    }
    seen_ = number;
    kept_for_.clear();
    Reader in(words);
    if (what == kRaw) {
      DeliverRaw(in.Text());
      return;
    }
    if (what == kKey || what == kFloat || what == kPane ||
        what == kEarsHere) {
      TakeNative(what, in);
      return;
    }
    if (what == kFacts) {
      const EngineTab tab = static_cast<EngineTab>(in.Int());
      Fact& fact = facts_[tab];
      fact.state = static_cast<uint32_t>(in.Int());
      if (fact.state & EngineIsFullscreen) {
        whole_.insert(tab);
      } else {
        whole_.erase(tab);
      }
      while (const uint32_t bit = static_cast<uint32_t>(in.Int())) {
        fact.texts[bit] = in.Text();
      }
      return;
    }
    {
      base::AutoReset<int> hold(&hearing_, hearing_ + 1);
      engine::Deliver(what, in);
    }
    if (!hearing_) {
      facts_.clear();
    }
  }

  void Hook(std::vector<mojom::CallPtr> before,
            uint32_t what,
            mojo_base::BigBuffer words,
            HookCallback callback) override {
    base::AutoReset<bool> hold(&inside_, true);
    for (const mojom::CallPtr& call : before) {
      Take(call->number, call->what, base::span<const uint8_t>(call->words));
    }
    kept_for_.clear();
    Reader in{base::span<const uint8_t>(words)};
    const bool yes = engine::Deliver(what, in);
    std::move(callback).Run(yes, sent_.TakeAll());
  }

  void Deliver(uint64_t number,
               uint32_t what,
               mojo_base::BigBuffer words,
               DeliverCallback callback) override {
    Take(number, what, base::span<const uint8_t>(words));
    std::move(callback).Run();
  }

  void Shot(uint64_t tab,
            int32_t width,
            int32_t height,
            mojo_base::BigBuffer pixels) override {
    if (width <= 0 || height <= 0) {
      if (shot_of_ == tab) {
        DropShot();
      }
      return;
    }
    shot_of_ = tab;
    shot_width_ = width;
    shot_height_ = height;
    shot_ = std::move(pixels);
    shot_over_.Start(FROM_HERE, kLongestKept,
                     base::BindOnce(&Link::DropShot, base::Unretained(this)));
  }

#if BUILDFLAG(IS_MAC)
  void Picture(uint64_t tab, mojo::PlatformHandle surface) override {
    if (!surface.is_valid()) {
      if (shot_of_ == tab) {
        DropShot();
      }
      return;
    }
    shot_of_ = tab;
    surface_ = SurfaceFrom(std::move(surface));
    shot_over_.Start(FROM_HERE, kLongestKept,
                     base::BindOnce(&Link::DropShot, base::Unretained(this)));
  }
#endif

  void DropShot() {
    shot_of_ = 0;
#if BUILDFLAG(IS_MAC)
    surface_.reset();
#endif
    shot_ = mojo_base::BigBuffer();
    shot_over_.Stop();
  }

  void Done(uint64_t ticket, mojo_base::BigBuffer words) override {
    kept_for_.clear();
    auto found = waiting_.extract(ticket);
    if (!found.empty()) {
      std::move(found.mapped())
          .Run(Reader(base::span<const uint8_t>(words)));
    }
  }

  base::OnceClosure end_;
  int code_ = kEnded;
  int failed_ = 0;
  bool freed_ = false;
  std::vector<std::pair<uint32_t, Words>> later_;
  std::set<EngineTab> closed_;
  std::unique_ptr<mojo::IsolatedConnection> connection_;
  mojo::Remote<mojom::Back> back_;
  mojo::AssociatedReceiver<mojom::Front> receiver_{this};
  std::vector<uint8_t> nonce_ = std::vector<uint8_t>(32);
  std::map<uint64_t, base::OnceCallback<void(Reader)>> waiting_;
  uint64_t ticket_ = 0;
  int tries_ = 0;
  bool launched_ = false;
  bool in_ = false;
  bool told_ = false;
  bool leaving_ = false;
  base::FilePath asked_;
  base::FilePath fits_;
  base::FilePath unfit_;
  base::Process teller_;
  base::ScopedFD answer_;
  std::string heard_;
  int looks_ = 0;
  base::FilePath next_;
  bool trial_ = false;
  int waits_ = 0;
  base::OneShotTimer given_up_;
  base::OneShotTimer proven_;
  std::vector<base::TimeTicks> losses_;
  struct Fact {
    uint32_t state = 0;
    std::map<uint32_t, std::string> texts;
  };
  std::map<EngineTab, Fact> facts_;
  std::set<EngineTab> whole_;
  int hearing_ = 0;
  EngineTab shot_of_ = 0;
#if BUILDFLAG(IS_MAC)
  base::apple::ScopedCFTypeRef<IOSurfaceRef> surface_;
#endif
  int shot_width_ = 0;
  int shot_height_ = 0;
  mojo_base::BigBuffer shot_;
  base::OneShotTimer shot_over_;
  base::OneShotTimer slow_;
  Sent sent_;
  uint64_t seen_ = 0;
  bool inside_ = false;
  std::string kept_for_;
  std::string kept_;
  base::WeakPtrFactory<Link> weak_{this};
};

Link* g_link = nullptr;
bool g_front = false;

class FrontMain : public content::ContentMainDelegate {
 public:
  std::optional<int> BasicStartupComplete() override {
    PrepareFront();
    return std::nullopt;
  }

  void PreSandboxStartup() override {
    base::FeatureList::InitInstance(std::string(), std::string());
    mojo::core::InitFeatures();
    mojo::core::Configuration config;
    config.is_broker_process = true;
    mojo::core::Init(config);
  }

  std::variant<int, content::MainFunctionParams> RunProcess(
      const std::string& type,
      content::MainFunctionParams params) override {
    if (type != kFront) {
      return std::move(params);
    }
    base::ThreadPoolInstance::Get()->StartWithDefaultParams();
    base::Thread io("io");
    base::Thread::Options options;
    options.message_pump_type = base::MessagePumpType::IO;
    io.StartWithOptions(std::move(options));
    mojo::core::ScopedIPCSupport ipc(
        io.task_runner(),
        mojo::core::ScopedIPCSupport::ShutdownPolicy::FAST);
    base::SingleThreadTaskExecutor main(base::MessagePumpType::UI, true);
    BeginFront();
    base::RunLoop loop;
    Link link(loop.QuitClosure());
    g_link = &link;
    link.Try();
    loop.Run();
    g_link = nullptr;
    base::ThreadPoolInstance::Get()->Shutdown();
    return link.code();
  }

  bool ShouldCreateFeatureList(InvokedIn) override { return false; }
  bool ShouldInitializeMojo(InvokedIn) override { return false; }
  bool ShouldInitializePerfetto(InvokedIn) override { return false; }
  bool ShouldReconfigurePartitionAlloc() override { return false; }
  bool ShouldLoadV8Snapshot(const std::string&) override { return false; }

 protected:
  content::ContentClient* CreateContentClient() override { return &client_; }

 private:
  content::ContentClient client_;
};

}

bool InFront() {
  return g_front;
}

void Warm() {
  if (!Warmed().is_valid()) {
    Warmed() = Spawn();
  }
}

void Cool() {
  Warmed().reset();
}

void StartEarly() {
  if (mojo::NamedPlatformChannel::ConnectToServer(LinkName()).is_valid()) {
    Warmed().reset();
  } else {
    g_early = Launch();
  }
}

int RunFront(int argc, const char** argv) {
  g_front = true;
  std::vector<const char*> all(argv, UNSAFE_BUFFERS(argv + argc));
  const std::string type =
      std::string("--") + switches::kProcessType + "=" + kFront;
  all.insert(all.begin() + std::min<size_t>(all.size(), 1),
             {type.c_str(), "--no-sandbox"});
  FrontMain main;
  content::ContentMainParams params(&main);
  params.argc = static_cast<int>(all.size());
  params.argv = all.data();
  return content::ContentMain(std::move(params));
}

void QuitFront() {
  if (g_link) {
    g_link->Quit();
  }
}

void Send(uint32_t what, Words words) {
  if (g_link) {
    g_link->Send(what, std::move(words));
  }
}

void SendSurely(uint32_t what, Words words) {
  if (g_link) {
    g_link->SendSurely(what, std::move(words));
  }
}

void Closed(EngineTab tab) {
  if (g_link) {
    g_link->Closed(tab);
  }
  DropPlace(tab);
}

bool WasClosed(EngineTab tab) {
  return g_link && g_link->WasClosed(tab);
}

void SendLater(uint32_t what,
               Words words,
               base::OnceCallback<void(Reader)> done) {
  if (g_link) {
    g_link->SendLater(what, std::move(words), std::move(done));
  } else {
    std::move(done).Run(Reader());
  }
}

Reader AskBack(uint32_t what, Words words) {
  return g_link ? g_link->Ask(what, std::move(words)) : Reader();
}

bool KnownState(EngineTab tab, uint32_t& state) {
  return g_link && g_link->KnownState(tab, state);
}

bool FillsScreen(EngineTab tab) {
  return g_link && g_link->FillsScreen(tab);
}

bool KnownText(EngineTab tab, uint32_t what, std::string& text) {
  return g_link && g_link->KnownText(tab, what, text);
}

void Keep(uint32_t what,
          const Words& key,
          const Words& words,
          bool first,
          int32_t seconds) {
  static base::NoDestructor<
      std::map<std::pair<uint32_t, std::vector<uint8_t>>, size_t>>
      places;
  const bool fits = words.bytes().size() <= kLargestKept;
  const base::TimeTicks until =
      seconds > 0 && seconds < std::numeric_limits<int32_t>::max()
          ? base::TimeTicks::Now() + base::Seconds(seconds)
          : base::TimeTicks();
  auto [place, fresh] =
      places->try_emplace({what, key.bytes()}, Kept().size());
  if (fresh) {
    Kept().push_back({what, first, Words(), Words(), until});
  }
  Said& said = Kept()[place->second];
  said.words = fits ? words.Copy() : Words();
  said.key = key.Copy();
  said.until = until;
}

EngineRenewal RenewFront(const base::FilePath& folder, bool now) {
  return g_link && folder.IsAbsolute() ? g_link->Renew(ProgramIn(folder), now)
                                       : EngineRenewalNone;
}

bool RenewedFront() {
  return g_link && g_link->Renewed();
}

void GiveShot(EngineTab tab, void* context, EngineShotDone done) {
  if (g_link) {
    g_link->GiveShot(tab, context, done);
  } else {
    done(context, nullptr);
  }
}

std::string AskText(uint32_t what, Words words, bool keep) {
  return g_link ? g_link->AskText(what, std::move(words), keep)
                : std::string();
}

std::vector<uint8_t> Proof(std::string_view who,
                              base::span<const uint8_t> one,
                              base::span<const uint8_t> other) {
  std::vector<uint8_t> all;
  all.append_range(base::as_byte_span(who));
  all.append_range(one);
  all.append_range(other);
  return base::ToVector(crypto::hmac::SignSha256(FileKey(), all));
}

std::string LinkName() {
  const std::string folder = Folder().value();
#if BUILDFLAG(IS_MAC)
  return "engine." +
         base::HexEncodeLower(
             base::span(Proof("name", base::as_byte_span(folder), {}))
                 .first(16u));
#else
  return folder + "/Link";
#endif
}

uint32_t LinkVersion() {
#include "engine/version.inc"
}

}

#include "engine/opened.h"

extern "C" {

ENGINE_EXPORT void EngineQuit() {
  if (engine::InFront()) {
    engine::QuitFront();
  } else {
    NearEngineQuit();
  }
}

ENGINE_EXPORT EngineRenewal EngineRenew(EngineText folder, bool now) {
  return engine::RenewFront(base::FilePath(engine::View(folder)), now);
}

ENGINE_EXPORT bool EngineRenewed(void) {
  return engine::RenewedFront();
}

ENGINE_EXPORT void EngineShot(EngineTab tab,
                              void* context,
                              EngineShotDone done) {
  if (engine::InFront()) {
    engine::GiveShot(tab, context, done);
  } else {
    NearEngineShot(tab, context, done);
  }
}

ENGINE_EXPORT void* EngineView(EngineTab tab) {
  return engine::InFront() ? engine::FrontView(tab) : NearEngineView(tab);
}

}

#include "engine/front.inc"
