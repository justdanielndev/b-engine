#ifndef ENGINE_SAVER_H_
#define ENGINE_SAVER_H_

namespace content {
class RenderProcessHost;
}

namespace engine {

void SaveEnergy(bool on);
bool Saving();
void SaveEnergyIn(content::RenderProcessHost* process);

}

#endif
