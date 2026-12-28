#include <algorithm>

#include "base/no_destructor.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_scheduler_post_task_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_scheduler_post_task_options.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"

namespace blink {
namespace {
template <typename Tag, auto M>
struct RobD {
  friend auto Get(Tag) { return M; }
};
#define ROBD(Tag, Class, member) \
  struct Tag {                   \
    friend auto Get(Tag);        \
  };                             \
  template struct RobD<Tag, &Class::member>;
ROBD(TaskCall, DOMTask, callback_)
ROBD(TaskBy, DOMTask, resolver_)
ROBD(TaskIn, DOMTask, web_scheduling_task_state_)
ROBD(TaskQueue, DOMTask, task_queue_)
ROBD(TaskLater, DOMTask, delay_)
ROBD(TaskAt, DOMTask, execution_state_)
ROBD(TaskStop, DOMTask, abort_handle_)
#undef ROBD
using TaskList = GCedHeapHashMap<WeakMember<DOMTask>, base::TimeTicks>;
TaskList& Tasks() {
  static base::NoDestructor<Persistent<TaskList>> all(
      MakeGarbageCollected<TaskList>());
  return **all;
}
DOMTask* g_last_task = nullptr;
}

void AddTask(DOMTask* one) {
  if (!RestsOn() || !IsMainThread())
    return;
  Tasks().insert(one, base::TimeTicks::Now());
  g_last_task = one;
}

std::vector<TaskKept> KeepTasks(LocalDOMWindow* window) {
  std::vector<std::pair<base::TimeTicks, DOMTask*>> order;
  for (auto& one : Tasks())
    if (one.key && static_cast<int>(one.key->*Get(TaskAt())) == 0 &&
        (one.key->*Get(TaskBy()))->GetExecutionContext() == window)
      order.emplace_back(one.value, one.key.Get());
  std::ranges::sort(order, {}, &std::pair<base::TimeTicks, DOMTask*>::first);
  std::vector<TaskKept> all;
  for (auto& [when, one] : order) {
    auto* how = (one->*Get(TaskIn()))->GetSchedulerTaskContext();
    auto* from = how->PrioritySource();
    const bool own = from && !from->HasFixedPriority();
    all.push_back(
        {(one->*Get(TaskCall()))->CallbackObject(), (one->*Get(TaskBy())).Get(),
         std::max(0., (when + one->*Get(TaskLater()) - base::TimeTicks::Now())
                          .InMillisecondsF()),
         own ? -1 : static_cast<int>((one->*Get(TaskQueue()))->GetPriority()),
         how->AbortSource(), own ? from : nullptr});
  }
  return all;
}

int TasksStoppedBy(const AbortSignal* signal) {
  int all = 0;
  for (auto& one : Tasks())
    if (one.key && one.key->*Get(TaskStop()) &&
        (one.key->*Get(TaskIn()))->GetSchedulerTaskContext()->AbortSource() ==
            signal)
      ++all;
  return all;
}

ScriptPromiseResolverBase* OpenTask(LocalDOMWindow* window,
                                    ScriptState* state,
                                    v8::Local<v8::Function> call,
                                    double later,
                                    int priority,
                                    AbortSignal* stop) {
  auto* how = SchedulerPostTaskOptions::Create();
  how->setDelay(later);
  if (priority >= 0)
    how->setPriority(V8TaskPriority(
        priority ==
                static_cast<int>(WebSchedulingPriority::kUserBlockingPriority)
            ? V8TaskPriority::Enum::kUserBlocking
        : priority ==
                static_cast<int>(WebSchedulingPriority::kBackgroundPriority)
            ? V8TaskPriority::Enum::kBackground
            : V8TaskPriority::Enum::kUserVisible));
  if (stop)
    how->setSignal(stop);
  g_last_task = nullptr;
  DOMScheduler::scheduler(*window)->postTask(
      state, V8SchedulerPostTaskCallback::Create(call), how, IGNORE_EXCEPTION);
  return g_last_task ? (g_last_task->*Get(TaskBy())).Get() : nullptr;
}
}
