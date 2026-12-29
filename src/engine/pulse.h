#ifndef ENGINE_PULSE_H_
#define ENGINE_PULSE_H_

namespace engine {

void BeginAsk(int pid);
void EndAsk();

void StartPulse();
void HoldPulse(bool on);
void EndPulse();

}

#endif
