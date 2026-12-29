#include "base/pickle.h"
#include "third_party/blink/renderer/bindings/core/v8/script_value.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_function.h"

namespace blink {
namespace {
template <typename Tag, auto M>
struct RobT {
  friend auto Get(Tag) { return M; }
};
struct TimersAll {
  friend auto Get(TimersAll);
};
template struct RobT<TimersAll, &DOMTimerCoordinator::timers_>;
struct TimersLast {
  friend auto Get(TimersLast);
};
template struct RobT<TimersLast, &DOMTimerCoordinator::circular_sequential_id_>;
struct TimerNest {
  friend auto Get(TimerNest);
};
template struct RobT<TimerNest, &DOMTimer::nesting_level_>;
struct TimerAction {
  friend auto Get(TimerAction);
};
template struct RobT<TimerAction, &DOMTimer::action_>;
struct ActionFunction {
  friend auto Get(ActionFunction);
};
template struct RobT<ActionFunction, &ScheduledAction::function_>;
struct ActionValues {
  friend auto Get(ActionValues);
};
template struct RobT<ActionValues, &ScheduledAction::arguments_>;
struct ActionCode {
  friend auto Get(ActionCode);
};
template struct RobT<ActionCode, &ScheduledAction::code_>;
}

void KeepTimers(ExecutionContext* window,
                base::Pickle& out,
                std::vector<v8::Local<v8::Data>>& values) {
  auto& coordinator = DOMTimerCoordinator::From(*window);
  auto& all = coordinator.*Get(TimersAll());
  Vector<int> ids;
  for (const auto& one : all) {
    V8Function* function =
        (one.value->*Get(TimerAction()))->*Get(ActionFunction());
    ScriptState* its =
        function ? function->CallbackRelevantScriptState() : nullptr;
    if (!IsMainThread() || !its || its->World().IsMainWorld())
      ids.push_back(one.key);
  }
  std::ranges::sort(ids);
  out.WriteInt(coordinator.*Get(TimersLast()));
  out.WriteInt(ids.size());
  for (int id : ids) {
    DOMTimer* timer = all.at(id);
    ScheduledAction* action = timer->*Get(TimerAction());
    out.WriteInt(id);
    out.WriteInt(timer->*Get(TimerNest()));
    out.WriteDouble(std::max(0., timer->NextFireInterval().InMillisecondsF()));
    out.WriteDouble(timer->RepeatInterval()
                        ? timer->RepeatInterval()->InMillisecondsF()
                        : -1);
    V8Function* function = action->*Get(ActionFunction());
    out.WriteInt(function ? static_cast<int>(values.size()) : -1);
    if (function)
      values.push_back(function->CallbackObject());
    std::u16string code;
    const String& text = action->*Get(ActionCode());
    for (unsigned n = 0; n < text.length(); ++n)
      code.push_back(text[n]);
    out.WriteString16(code);
    const auto& given = action->*Get(ActionValues());
    out.WriteInt(given.size());
    for (const auto& one : given) {
      out.WriteInt(static_cast<int>(values.size()));
      values.push_back(one.V8Value());
    }
  }
}

bool OpenTimers(ScriptState* state,
                ExecutionContext* window,
                base::PickleIterator& in,
                const std::vector<v8::Local<v8::Value>>& values) {
  auto& coordinator = DOMTimerCoordinator::From(*window);
  int last, count;
  if (!in.ReadInt(&last) || !in.ReadInt(&count))
    return false;
  for (int n = 0; n < count; ++n) {
    int id, nest, function, given;
    double next, repeat;
    std::u16string code;
    if (!in.ReadInt(&id) || !in.ReadInt(&nest) || !in.ReadDouble(&next) ||
        !in.ReadDouble(&repeat) || !in.ReadInt(&function) ||
        !in.ReadString16(&code) || !in.ReadInt(&given))
      return false;
    HeapVector<ScriptValue> arguments;
    for (int m = 0; m < given; ++m) {
      int at;
      if (!in.ReadInt(&at))
        return false;
      arguments.push_back(ScriptValue(state->GetIsolate(), values[at]));
    }

    ScheduledAction* action =
        function >= 0
            ? MakeGarbageCollected<ScheduledAction>(
                  state, *window,
                  V8Function::Create(values[function].As<v8::Function>()),
                  arguments)
            : MakeGarbageCollected<ScheduledAction>(
                  state, *window, String(base::span<const UChar>(code)));
    coordinator.*Get(TimersLast()) = id - 1;
    coordinator.SetTimerNestingLevel(std::max(0, nest - 1));
    DOMTimer* timer = MakeGarbageCollected<DOMTimer>(
        *window, action, base::Milliseconds(repeat >= 0 ? repeat : next),
        repeat < 0, probe::AsyncTaskContext::StackOptions::kDoNotScan);
    if (repeat >= 0)
      timer->Start(base::Milliseconds(next), base::Milliseconds(repeat),
                   FROM_HERE);
  }
  coordinator.SetTimerNestingLevel(0);
  coordinator.*Get(TimersLast()) = last;
  return true;
}

}
