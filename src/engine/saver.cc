#include "engine/saver.h"

#include "base/time/time.h"
#include "content/public/browser/frame_rate_throttling.h"
#include "content/public/browser/render_process_host.h"

namespace engine {
namespace {

constexpr base::TimeDelta kSlow = base::Hertz(30);

bool& On() {
  static bool on = false;
  return on;
}

}

void SaveEnergy(bool on) {
  if (On() == on) {
    return;
  }
  On() = on;
  if (on) {
    content::StartThrottlingAllFrameSinks(kSlow);
  } else {
    content::StopThrottlingAllFrameSinks();
  }
  for (auto each = content::RenderProcessHost::AllHostsIterator();
       !each.IsAtEnd(); each.Advance()) {
    each.GetCurrentValue()->SetBatterySaverMode(on);
  }
}

bool Saving() {
  return On();
}

void SaveEnergyIn(content::RenderProcessHost* process) {
  if (On()) {
    process->SetBatterySaverMode(true);
  }
}

}
