#ifndef ENGINE_FRESH_H_
#define ENGINE_FRESH_H_

#include <stdint.h>
#include <sys/stat.h>

#include <optional>
#include <vector>

#include "base/files/file_path.h"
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
  static Fresh& Get();

  void Start();
  void Stop();
  uint32_t Mend(const base::FilePath& program, bool quiet);
  base::FilePath Program(int flags, content::ChildProcessId process);
  bool Stale(content::RenderProcessHost* host) const;

  void RenderProcessReady(content::RenderProcessHost* host) override;
  void RenderProcessExited(
      content::RenderProcessHost* host,
      const content::ChildProcessTerminationInfo& info) override;
  void RenderProcessHostDestroyed(content::RenderProcessHost* host) override;
  void BrowserChildProcessLaunchedAndConnected(
      const content::ChildProcessData& data,
      const base::Process& process) override;
  void BrowserChildProcessCrashed(
      const content::ChildProcessData& data,
      const content::ChildProcessTerminationInfo& info) override;
  void BrowserChildProcessLaunchFailed(
      const content::ChildProcessData& data,
      const content::ChildProcessTerminationInfo& info) override;
  void OnResume() override;

 private:
  uint32_t State() const;
  void Heard(bool near);
  void Refuse();
  void Take();
  bool Same() const;
  void Leave();
  void Drop();
  void Rest();
  void CutRoads();
  void RoadsCounted(bool flushed, uint32_t loads, uint32_t lines);
  void Flush();
  void CutPictures();
  void PicturesCounted(const std::vector<uint32_t>& all);
  void Failed(const content::ChildProcessData& data);

  base::FilePath program_;
  base::FilePath asked_;
  base::FilePath trying_;
  base::FilePath unfit_;
  std::optional<struct stat> mark_;
  std::optional<struct stat> taken_;
  content::ChildProcessId proof_;
  int round_ = 0;
  int roads_ = 0;
  int pictures_ = 0;
  int early_ = 0;
  bool started_ = false;
  bool busy_ = false;
  base::TimeTicks cut_;
  base::OneShotTimer slow_;
  std::vector<mojo::Remote<mojom::Drawings>> counters_;
  base::ScopedMultiSourceObservation<content::RenderProcessHost,
                                     content::RenderProcessHostObserver>
      watched_{this};
  base::WeakPtrFactory<Fresh> weak_{this};
  base::WeakPtrFactory<Fresh> counting_{this};
};

}

#endif
