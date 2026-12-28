#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"

namespace blink {

SignalEars& AllSignalEars() {
  static auto* const all =
      new Persistent<SignalEars>(MakeGarbageCollected<SignalEars>());
  return **all;
}

void KeepSignalEar(AbortSignal* signal,
                   EventTarget* target,
                   const AtomicString& type,
                   const EventListener* listener,
                   bool capture) {
  if (!RestsOn() || !IsMainThread())
    return;
  auto& all = AllSignalEars();
  if (all.size() > 64 && all.size() % 64 == 0)
    EraseIf(all, [](const Member<SignalEar>& one) {
      return !one->signal || !one->target || !one->listener;
    });
  all.push_back(
      MakeGarbageCollected<SignalEar>(signal, target, type, listener, capture));
}

}
