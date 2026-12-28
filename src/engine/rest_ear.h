#ifndef ENGINE_REST_EAR_H_
#define ENGINE_REST_EAR_H_

#include "third_party/blink/renderer/core/dom/abort_signal.h"
#include "third_party/blink/renderer/core/dom/events/event_listener.h"
#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"

namespace blink {

struct SignalEar final : GarbageCollected<SignalEar> {
  SignalEar(AbortSignal* s,
            EventTarget* t,
            const AtomicString& y,
            const EventListener* l,
            bool c)
      : signal(s), target(t), type(y), listener(l), capture(c) {}
  void Trace(Visitor* visitor) const {
    visitor->Trace(signal);
    visitor->Trace(target);
    visitor->Trace(listener);
  }
  WeakMember<AbortSignal> signal;
  WeakMember<EventTarget> target;
  AtomicString type;
  WeakMember<const EventListener> listener;
  bool capture;
};
using SignalEars = GCedHeapVector<Member<SignalEar>>;
SignalEars& AllSignalEars();
void KeepSignalEar(AbortSignal*,
                   EventTarget*,
                   const AtomicString&,
                   const EventListener*,
                   bool);
}

#endif
