#include "engine/room.h"

#include <algorithm>
#include <memory>
#include <optional>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "engine/engine.h"
#include "engine/host.h"

namespace engine {
namespace {

constexpr int64_t kLow = 512 << 20;
constexpr base::TimeDelta kOften = base::Minutes(1);

bool Low(const base::FilePath& folder) {
  const std::optional<base::SysInfo::DiskSpaceInfo> space =
      base::SysInfo::AmountOfDiskSpace(folder);
  return space &&
         static_cast<int64_t>(space->available.InBytes()) <
             std::min(kLow,
                      static_cast<int64_t>(space->total.InBytes()) / 20);
}

class Watch {
 public:
  Watch() {
    timer_.Start(FROM_HERE, kOften,
                 base::BindRepeating(&Watch::Look, base::Unretained(this)));
  }

 private:
  void Look() {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
        base::BindOnce(&Low, Folder()),
        base::BindOnce(&Watch::Seen, weak_.GetWeakPtr()));
  }

  void Seen(bool low) {
    if (low && !low_) {
      EngineClear({}, false, true, 0);
    }
    low_ = low;
  }

  bool low_ = false;
  base::RepeatingTimer timer_;
  base::WeakPtrFactory<Watch> weak_{this};
};

std::unique_ptr<Watch>& Watching() {
  static base::NoDestructor<std::unique_ptr<Watch>> watch;
  return *watch;
}

}

void MakeRoom() {
  if (!Low(Folder())) {
    return;
  }
  const base::FilePath web = Folder().Append("Web");
  base::DeletePathRecursively(web.Append("Cache"));
  base::DeletePathRecursively(web.Append("Sealed"));
  base::DeletePathRecursively(Folder().Append("Default").Append("Code Cache"));
  base::DeletePathRecursively(Folder().Append("Default").Append("Code"));
  base::DeletePathRecursively(Folder().Append("Graphics"));
}

void WatchRoom() {
  Watching() = std::make_unique<Watch>();
}

void LeaveRoom() {
  Watching().reset();
}

}
