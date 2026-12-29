#include "engine/pulse.h"

#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/platform_thread.h"
#include "base/time/time.h"

namespace engine {
namespace {

constexpr base::TimeDelta kLook = base::Seconds(2);
constexpr base::TimeDelta kBeat = base::Seconds(5);
constexpr int kLongestAsk = 6;
constexpr int kLongestStill = 5;
constexpr int kLongestEnd = 9;
constexpr int kIdle = 5;

class Guard : public base::PlatformThread::Delegate {
 public:
  static Guard& Get() {
    static base::NoDestructor<Guard> guard;
    return *guard;
  }

  void Begin(int pid) {
    pid_ = pid;
    ++turn_;
    asking_ = true;
    if (parked_.exchange(false)) {
      if (!std::exchange(started_, true)) {
        base::PlatformThread::CreateNonJoinable(0, this);
      }
      wake_.Signal();
    }
  }

  void End() { asking_ = false; }

 private:
  void ThreadMain() override {
    base::PlatformThread::SetName("guard");
    uint64_t last = 0;
    int late = 0;
    int idle = 0;
    while (true) {
      base::PlatformThread::Sleep(kLook);
      const uint64_t turn = turn_;
      const bool same = turn == last;
      last = turn;
      late = same && asking_ ? late + 1 : 0;
      idle = same && !asking_ ? idle + 1 : 0;
      if (late >= kLongestAsk) {
        late = 0;
        if (pid_ > 1) {
          kill(pid_, SIGKILL);
        }
      }
      if (idle >= kIdle) {
        idle = 0;
        parked_ = true;
        if (!asking_) {
          wake_.Wait();
        }
      }
    }
  }

  std::atomic<int> pid_ = 0;
  std::atomic<uint64_t> turn_ = 0;
  std::atomic<bool> asking_ = false;
  std::atomic<bool> parked_ = true;
  bool started_ = false;
  base::WaitableEvent wake_{base::WaitableEvent::ResetPolicy::AUTOMATIC};
};

class Pulse : public base::PlatformThread::Delegate {
 public:
  static Pulse& Get() {
    static base::NoDestructor<Pulse> pulse;
    return *pulse;
  }

  void Start() {
    if (!main_) {
      main_ = base::SingleThreadTaskRunner::GetCurrentDefault();
      base::PlatformThread::CreateNonJoinable(0, this);
    }
  }

  void Hold(bool on) { held_ = on; }
  void End() { ending_ = true; }

 private:
  void ThreadMain() override {
    base::PlatformThread::SetName("pulse");
    uint64_t asked = 0;
    int still = 0;
    while (true) {
      base::PlatformThread::Sleep(kBeat);
      if (answered_ == asked) {
        still = 0;
        ++asked;
        main_->PostTask(FROM_HERE,
                        base::BindOnce(&Pulse::Answer, base::Unretained(this),
                                       asked));
      } else if (held_) {
        still = 0;
      } else if (++still >= (ending_ ? kLongestEnd : kLongestStill)) {
        kill(getpid(), SIGKILL);
      }
    }
  }

  void Answer(uint64_t number) { answered_ = number; }

  scoped_refptr<base::SingleThreadTaskRunner> main_;
  std::atomic<uint64_t> answered_ = 0;
  std::atomic<bool> held_ = false;
  std::atomic<bool> ending_ = false;
};

}

void BeginAsk(int pid) {
  Guard::Get().Begin(pid);
}

void EndAsk() {
  Guard::Get().End();
}

void StartPulse() {
  Pulse::Get().Start();
}

void HoldPulse(bool on) {
  Pulse::Get().Hold(on);
}

void EndPulse() {
  Pulse::Get().End();
}

}
