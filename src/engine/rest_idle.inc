#include <bit>
#include <utility>
#include <vector>

namespace blink {
namespace {
template <typename Tag, auto M>
struct RobI {
  friend auto Get(Tag) { return M; }
};
struct IdleHolder {
  friend auto Get(IdleHolder);
};
template struct RobI<IdleHolder,
                     &WindowIdleTasksManager::scripted_idle_task_controller_>;
struct IdleLast {
  friend auto Get(IdleLast);
};
template struct RobI<IdleLast,
                     &WindowIdleTasksManager::idle_callback_identifier_>;
struct IdleTasks {
  friend auto Get(IdleTasks);
};
template struct RobI<IdleTasks, &ScriptedIdleTaskController::idle_tasks_>;
struct IdleCall {
  friend auto Get(IdleCall);
};
template struct RobI<IdleCall, &WindowIdleTasksManager::V8IdleTask::callback_>;
struct IdleIds {
  friend auto Get(IdleIds);
};
template struct RobI<IdleIds,
                     &WindowIdleTasksManager::web_exposed_ids_to_callback_ids_>;
struct IdleAsk {
  friend auto Get(IdleAsk);
};
template struct RobI<IdleAsk, &WindowIdleTasksManager::RequestIdleCallback>;
template <typename C, typename M>
M& Of(IdleTask* task, M C::* member) {
  return static_cast<C*>(task)->*member;
}
template <typename R, typename K>
R Ask(WindowIdleTasksManager* manager,
      R (WindowIdleTasksManager::*ask)(V8IdleRequestCallback*,
                                       const IdleRequestOptions*,
                                       K),
      V8IdleRequestCallback* call,
      const IdleRequestOptions* options) {
  return (manager->*ask)(call, options, std::bit_cast<K>(char{0}));
}
}

int KeepIdle(LocalDOMWindow* window,
             std::vector<std::pair<int, v8::Local<v8::Object>>>& all) {
  auto& manager = WindowIdleTasksManager::From(*window);
  auto& tasks = (*(manager.*Get(IdleHolder()))).*Get(IdleTasks());
  for (auto& [id, place] : manager.*Get(IdleIds()))
    if (auto one = tasks.find(place); one != tasks.end() && one->value)
      all.emplace_back(id,
                       Of(one->value.Get(), Get(IdleCall()))->CallbackObject());
  return manager.*Get(IdleLast());
}

void OpenIdle(LocalDOMWindow* window, int id, v8::Local<v8::Function> call) {
  auto& manager = WindowIdleTasksManager::From(*window);
  manager.*Get(IdleLast()) = id - 1;
  Ask(&manager, Get(IdleAsk()), V8IdleRequestCallback::Create(call),
      IdleRequestOptions::Create());
}

void OpenIdleLast(LocalDOMWindow* window, int id) {
  WindowIdleTasksManager::From(*window).*Get(IdleLast()) = id;
}

}
