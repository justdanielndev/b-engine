#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_COURSE_NOTE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_COURSE_NOTE_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/core_probe_sink.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace v8_inspector {
class V8Inspector;
}

namespace blink {

class Event;
class EventTarget;
class ExecutionContext;

class CORE_EXPORT CourseNote {
  STACK_ALLOCATED();

 public:
  CourseNote(ExecutionContext* context,
             const Event& event,
             EventTarget& target) {
    if (CoreProbeSink::HasAgentsGlobal(CoreProbeSink::kDevToolsSession))
        [[unlikely]] {
      Begin(context, event, target);
    }
  }
  CourseNote(const CourseNote&) = delete;
  CourseNote& operator=(const CourseNote&) = delete;
  ~CourseNote() {
    if (inspector_) [[unlikely]] {
      End();
    }
  }

 private:
  void Begin(ExecutionContext*, const Event&, EventTarget&);
  void End();

  v8_inspector::V8Inspector* inspector_ = nullptr;
};

}

#endif
