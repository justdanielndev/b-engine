#include "engine/back.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/path_service.h"
#include "base/base_paths.h"
#include "base/threading/platform_thread.h"
#include "base/time/time.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/posix/eintr_wrapper.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/single_thread_task_runner.h"
#include "base/timer/timer.h"
#include "build/build_config.h"
#include "crypto/random.h"
#include "engine/front.h"
#include "engine/host.h"
#include "engine/link.mojom.h"
#include "engine/pulse.h"
#include "engine/mirror.h"
#include "engine/profile.h"
#include "engine/screens.h"
#include "engine/sent.h"
#include "engine/serve.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/platform/named_platform_channel.h"
#include "mojo/public/cpp/system/isolated_connection.h"
#include "third_party/skia/include/core/SkColorSpace.h"
#include "third_party/skia/include/core/SkImageInfo.h"

namespace engine {
namespace {

constexpr int kHoldTries = 1500;
constexpr int kHoldPatience = 700;
constexpr base::TimeDelta kHoldPause = base::Milliseconds(10);
constexpr base::TimeDelta kLinger = base::Minutes(4);
constexpr uint32_t kLongestStart = 1 << 20;

struct Start {
  bool on = false;
  std::string folder;
  std::string languages;
  std::string key;
};

Start& Began() {
  static base::NoDestructor<Start> start;
  return *start;
}

base::ScopedFD& HeldFile() {
  static base::NoDestructor<base::ScopedFD> held;
  return *held;
}

void MarkHolder(int app) {
  if (!HeldFile().is_valid()) {
    return;
  }
  const std::string text =
      base::StrCat({base::NumberToString(getpid()), " ",
                    base::NumberToString(app), "\n"});
  if (ftruncate(HeldFile().get(), 0) == 0) {
    std::ignore = HANDLE_EINTR(
        pwrite(HeldFile().get(), text.data(), text.size(), 0));
  }
}

bool Lives(int pid) {
  return pid > 1 && (kill(pid, 0) == 0 || errno != ESRCH);
}

class Door : public mojom::Back {
 public:
  void Listen() {
    mojo::NamedPlatformChannel::Options options;
    options.server_name = LinkName();
    mojo::NamedPlatformChannel channel(options);
    connection_ = std::make_unique<mojo::IsolatedConnection>();
    receiver_.Bind(mojo::PendingReceiver<mojom::Back>(
        connection_->Connect(channel.TakeServerEndpoint())));
    receiver_.set_disconnect_handler(
        base::BindOnce(&Door::Left, base::Unretained(this)));
    crypto::RandBytes(nonce_);
    StartPulse();
    if (!end_.IsRunning()) {
      end_.Start(FROM_HERE, kLinger, base::BindOnce(&EngineQuit));
    }
  }

  void Tell(uint32_t what, Words words) {
    if (front_) {
      const uint64_t number = sent_.Add(what, words);
      front_->Deliver(number, what, words.Take(),
                      base::BindOnce(&Sent::Seen, base::Unretained(&sent_),
                                     number));
    }
  }

  void Shot(EngineTab tab, const SkBitmap& bitmap) {
#if BUILDFLAG(IS_MAC)
    if (front_) {
      front_->Picture(tab, SurfacePort(bitmap));
    }
    return;
#else
    const SkImageInfo info =
        SkImageInfo::MakeN32Premul(bitmap.dimensions(),
                                   SkColorSpace::MakeSRGB());
    const size_t size = info.computeMinByteSize();
    if (!front_) {
      return;
    }
    if (bitmap.drawsNothing() || SkImageInfo::ByteSizeOverflowed(size)) {
      front_->Shot(tab, 0, 0, mojo_base::BigBuffer());
      return;
    }
    mojo_base::BigBuffer pixels(size);
    if (bitmap.readPixels(info, pixels.data(), info.minRowBytes(), 0, 0)) {
      front_->Shot(tab, info.width(), info.height(), std::move(pixels));
    }
#endif
  }

  bool Hook(uint32_t what, Words words) {
    bool yes = false;
    std::vector<mojom::CallPtr> calls;
    base::AutoReset<bool> hold(&hooked_, true);
    HoldPulse(true);
    const bool heard = front_ && front_->Hook(sent_.TakeAll(), what,
                                              words.Take(), &yes, &calls);
    HoldPulse(false);
    if (!heard) {
      return false;
    }
    for (const mojom::CallPtr& call : calls) {
      Take(call->number, call->what, base::span<const uint8_t>(call->words));
    }
    return yes;
  }

 private:
  void Left() {
    MarkHolder(0);
    DetachViews();
    DropScripts();
    Screens::Drop();
    DropMirrors();
    front_.reset();
    receiver_.reset();
    connection_.reset();
    weak_.InvalidateWeakPtrs();
    LeaveReplies();
    ServeNothing();
    Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
      EngineDo(Tab::IdOf(contents), EngineHide);
      EngineDo(Tab::IdOf(contents), EngineFreeze);
    }));
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Door::Listen, base::Unretained(this)));
  }

  void Greet(const std::vector<uint8_t>& nonce,
             GreetCallback callback) override {
    theirs_ = nonce;
    std::move(callback).Run(nonce_, Proof("back", nonce, nonce_));
  }

  void Enter(uint32_t version,
             const std::vector<uint8_t>& proof,
             int32_t pid,
             mojo::PendingAssociatedRemote<mojom::Front> front,
             EnterCallback callback) override {
    if (proof != Proof("front", nonce_, theirs_)) {
      Left();
      return;
    }
    if (version != LinkVersion()) {
      refused_ = std::move(callback);
      EngineQuit();
      return;
    }
    end_.Stop();
    MarkHolder(pid);
    front_.Bind(std::move(front));
    seen_ = 0;
    sent_.Clear();
    const bool fresh = !std::exchange(used_, true);
    base::FilePath program;
    base::PathService::Get(base::FILE_EXE, &program);
    std::move(callback).Run(fresh, getpid(), program.value());
    if (!fresh) {
      LeaveReplies();
      for (const EngineTab tab : Tab::Ids()) {
        TellFacts(tab, 0);
      }
      AskAll();
      Downloads::TellAll();
    }
  }

  void Send(uint64_t number,
            uint32_t what,
            mojo_base::BigBuffer words,
            SendCallback callback) override {
    if (front_) {
      Take(number, what, base::span<const uint8_t>(words));
    }
    std::move(callback).Run();
  }

  void Take(uint64_t number, uint32_t what, base::span<const uint8_t> words) {
    if (number <= seen_) {
      return;
    }
    seen_ = number;
    Reader in(words);
    if (what == kRaw) {
      RunRaw(in.Text());
      return;
    }
    if (what == kFloatSize || what == kVoice || what == kPaneHere ||
        what == kEars) {
      TakeNative(what, in);
      return;
    }
    if (what == kAttach) {
      const EngineTab tab = static_cast<EngineTab>(in.Int());
      const uint64_t place = static_cast<uint64_t>(in.Int());
      const int width = static_cast<int>(in.Int());
      const int height = static_cast<int>(in.Int());
      if (in.good()) {
        AttachView(tab, place, width, height);
      }
      return;
    }
    if (what == kPlace) {
      const EngineTab tab = static_cast<EngineTab>(in.Int());
      const int width = static_cast<int>(in.Int());
      const int height = static_cast<int>(in.Int());
      if (in.good()) {
        PlaceView(tab, width, height);
      }
      return;
    }
    Words out;
    Dispatch(what, in, out, engine::Later());
  }

#if BUILDFLAG(IS_MAC)
  void Cocoa(mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application>
                 remote) override {
    if (front_) {
      TakeCocoa(std::move(remote));
    }
  }
#endif

  void Later(uint32_t what,
             uint64_t ticket,
             mojo_base::BigBuffer words) override {
    if (!front_) {
      return;
    }
    Reader in{base::span<const uint8_t>(words)};
    Words out;
    Dispatch(what, in, out,
             base::BindOnce(&Door::Done, weak_.GetWeakPtr(), ticket));
  }

  void Ask(std::vector<mojom::CallPtr> before,
           bool whole,
           uint32_t what,
           mojo_base::BigBuffer words,
           AskCallback callback) override {
    Words out;
    if (front_) {
      if (hooked_ && !whole) {
        std::move(callback).Run(out.Take(), true);
        return;
      }
      for (const mojom::CallPtr& call : before) {
        Take(call->number, call->what, base::span<const uint8_t>(call->words));
      }
      Reader in{base::span<const uint8_t>(words)};
      Dispatch(what, in, out, engine::Later());
    }
    std::move(callback).Run(out.Take(), false);
  }

  void Quit() override {
    if (front_) {
      EngineQuit();
    }
  }

  void Done(uint64_t ticket, Words words) {
    if (front_) {
      front_->Done(ticket, words.Take());
    }
  }

  std::unique_ptr<mojo::IsolatedConnection> connection_;
  mojo::Receiver<mojom::Back> receiver_{this};
  EnterCallback refused_;
  mojo::AssociatedRemote<mojom::Front> front_;
  std::vector<uint8_t> nonce_ = std::vector<uint8_t>(32);
  std::vector<uint8_t> theirs_;
  base::OneShotTimer end_;
  uint64_t seen_ = 0;
  Sent sent_;
  bool used_ = false;
  bool hooked_ = false;
  base::WeakPtrFactory<Door> weak_{this};
};

Door& Entrance() {
  static base::NoDestructor<Door> door;
  return *door;
}

}

namespace {

bool Fill(base::span<uint8_t> out) {
  const pid_t parent = getppid();
  while (!out.empty()) {
    pollfd wait = {STDIN_FILENO, POLLIN, 0};
    if (HANDLE_EINTR(poll(&wait, 1, 1000)) == 0) {
      if (getppid() != parent || parent == 1) {
        return false;
      }
      continue;
    }
    const ssize_t got = HANDLE_EINTR(read(STDIN_FILENO, out.data(), out.size()));
    if (got <= 0) {
      return false;
    }
    out = out.subspan(static_cast<size_t>(got));
  }
  return true;
}

}

bool Told(int milliseconds) {
  pollfd wait = {STDIN_FILENO, POLLIN, 0};
  return HANDLE_EINTR(poll(&wait, 1, milliseconds)) > 0;
}

Holder HolderOf(const base::FilePath& folder) {
  std::string text;
  base::ReadFileToStringWithMaxSize(folder.Append("Held"), &text, 64);
  Holder holder;
  const std::vector<std::string_view> both = base::SplitStringPiece(
      text, " \n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (both.size() != 2 || !base::StringToInt(both[0], &holder.engine) ||
      !base::StringToInt(both[1], &holder.app)) {
    return {};
  }
  return holder;
}

bool HoldFolder(const base::FilePath& folder) {
  base::ScopedFD& held = HeldFile();
  base::CreateDirectory(folder);
  held.reset(HANDLE_EINTR(open(folder.Append("Held").value().c_str(),
                               O_RDWR | O_CREAT | O_CLOEXEC, 0600)));
  if (!held.is_valid()) {
    return true;
  }
  for (int tries = 0; tries < kHoldTries; ++tries) {
    if (flock(held.get(), LOCK_EX | LOCK_NB) == 0) {
      MarkHolder(getppid());
      return true;
    }
    if (tries == kHoldPatience) {
      const Holder other = HolderOf(folder);
      if (other.engine > 1 && !Lives(other.app) && Trusted(other.engine)) {
        kill(other.engine, SIGKILL);
      }
    }
    base::PlatformThread::Sleep(kHoldPause);
  }
  return false;
}

bool ReadStart(EngineHost& host) {
  Start& start = Began();
  std::array<uint8_t, 4> size;
  if (!Fill(size)) {
    return false;
  }
  const uint32_t length = base::U32FromLittleEndian(size);
  if (length > kLongestStart) {
    return false;
  }
  std::vector<uint8_t> all(length);
  if (!Fill(all)) {
    return false;
  }
  Reader in(all);
  start.folder = in.Text();
  start.languages = in.Text();
  start.key = in.Text();
  start.on = in.good() && HoldFolder(base::FilePath(start.folder));
  host = MakeBackHost();
  host.folder = Text(start.folder);
  host.languages = Text(start.languages);
  host.key = Text(start.key);
  host.ready = &OpenBack;
  return start.on;
}

bool InBack() {
  return Began().on;
}

void OpenBack() {
  Entrance().Listen();
}

void Tell(uint32_t what, Words words) {
  Entrance().Tell(what, std::move(words));
}

void TellShot(EngineTab tab, const SkBitmap& bitmap) {
  Entrance().Shot(tab, bitmap);
}

bool Hook(uint32_t what, Words words) {
  return Entrance().Hook(what, std::move(words));
}

void TellFacts(EngineTab tab, uint32_t changes) {
  Tab* found = Tab::Find(tab);
  if (!found) {
    return;
  }
  Words words;
  words.Int(static_cast<int64_t>(tab));
  words.Int(EngineGet(tab));
  changes |= EngineAddress | EngineTitle;
  for (uint32_t bit = 1; bit; bit <<= 1) {
    if (changes & bit & ~static_cast<uint32_t>(EngineHistory)) {
      words.Int(bit);
      words.Text(found->Read(static_cast<EngineChange>(bit)));
    }
  }
  words.Int(0);
  Tell(kFacts, std::move(words));
}

#include "engine/back.inc"

}
