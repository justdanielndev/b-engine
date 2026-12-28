#ifndef ENGINE_FRESH_H_
#define ENGINE_FRESH_H_

#include <stdint.h>

#include <array>
#include <map>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/power_monitor/power_observer.h"
#include "base/scoped_multi_source_observation.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "content/public/browser/browser_child_process_observer.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_process_host_observer.h"
#include "content/public/common/child_process_id.h"
#include "engine/fresh.mojom.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace engine {

inline constexpr char kNear[] = "near";

uint32_t NearVersion();

class Fresh : public content::RenderProcessHostObserver,
              public content::BrowserChildProcessObserver,
              public base::PowerSuspendObserver {
 public:
  using Mark = std::vector<std::array<int64_t, 5>>;

  static Fresh& Get();

  void Start();
  void Stop();
  uint32_t Mend(const base::FilePath& program, bool quiet);
  base::FilePath Program(int flags, content::ChildProcessId process);
  bool Stale(content::RenderProcessHost* host) const;
  bool StaleSpare() const;

  void RenderProcessReady(content::RenderProcessHost* host) override;
  void RenderProcessExited(
      content::RenderProcessHost* host,
      const content::ChildProcessTerminationInfo& info) override;
  void RenderProcessHostDestroyed(content::RenderProcessHost* host) override;
  void BrowserChildProcessLaunchedAndConnected(
      const content::ChildProcessData& data,
      const base::Process& process) override;
  void BrowserChildProcessHostDisconnected(
      const content::ChildProcessData& data) override;
  void BrowserChildProcessCrashed(
      const content::ChildProcessData& data,
      const content::ChildProcessTerminationInfo& info) override;
  void BrowserChildProcessLaunchFailed(
      const content::ChildProcessData& data,
      const content::ChildProcessTerminationInfo& info) override;
  void OnResume() override;

 private:
  using Held = std::pair<uint32_t, uint32_t>;
  using CountedCallback =
      base::OnceCallback<void(uint32_t drawings, uint32_t workers)>;

  struct Life {
    int round = 0;
    base::TimeTicks since;
  };

  uint32_t State() const;
  void LookAtPages();
  void Heard(bool near);
  void Prove();
  void Proved(content::ChildProcessId process, bool good);
  void Refuse();
  void Later(base::TimeDelta pause);
  void Forget();
  void Renew();
  void Take();
  void Leave();
  void Drop();
  void Rest();
  void Count(CountedCallback done);
  void CountedAll(const std::vector<Held>& all);
  void CutRoads();
  void WorkersCounted(bool flushed, uint32_t drawings, uint32_t workers);
  void RoadsCounted(bool flushed, uint32_t loads, uint32_t lines, bool known);
  void Flush();
  void CutPictures();
  void PicturesCounted(uint32_t drawings, uint32_t workers);
  void Release();
  void Failed(const content::ChildProcessData& data);
  bool Again() const;

  base::FilePath program_;
  base::FilePath asked_;
  base::FilePath trying_;
  Mark taken_;
  Mark asking_;
  Mark fitted_;
  Mark unfit_;
  base::TimeTicks unfit_until_;
  base::TimeTicks not_before_;
  content::ChildProcessId proof_;
  mojo::Remote<mojom::Drawings> prover_;
  int round_ = 0;
  int roads_ = 0;
  int pictures_ = 0;
  int early_ = 0;
  bool good_ = false;
  bool started_ = false;
  bool busy_ = false;
  bool pictures_first_ = false;
  base::TimeTicks cut_;
  base::TimeTicks released_;
  base::TimeDelta wait_;
  std::map<content::ChildProcessId, Life> lives_;
  base::OneShotTimer slow_;
  CountedCallback count_;
  std::vector<mojo::Remote<mojom::Drawings>> counters_;
  base::ScopedMultiSourceObservation<content::RenderProcessHost,
                                     content::RenderProcessHostObserver>
      watched_{this};
  base::WeakPtrFactory<Fresh> weak_{this};
  base::WeakPtrFactory<Fresh> counting_{this};
};

}

#endif
