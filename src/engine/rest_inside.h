#ifndef ENGINE_REST_INSIDE_H_
#define ENGINE_REST_INSIDE_H_

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/functional/callback.h"
#include "base/pickle.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-snapshot.h"

namespace blink {

class Document;
class ExecutionContext;
class LocalDOMWindow;
class MutationObserver;
class ScriptState;
class ScriptWrappable;
class String;
class WebLocalFrame;
class WorkerGlobalScope;

inline bool RestsOn() {
  static const bool on =
      base::CommandLine::ForCurrentProcess()->HasSwitch("rests");
  return on;
}

void StartRests();
void RestPage(WebLocalFrame* frame,
              base::OnceCallback<void(std::string, bool spent)> done);
bool WasGiven();
bool CanWake();
void WhenWoken(base::OnceCallback<void(bool)> done);

bool IsWaking(LocalDOMWindow* window);
bool WakingNow();
v8::StartupData* WakeMemory();
void OpenPage(LocalDOMWindow* window);
void OpenTemplates(v8::Isolate* isolate);
v8::Local<v8::Context> OpenContext(v8::Isolate* isolate,
                                   v8::Local<v8::Object> proxy,
                                   Document* document);
void OpenMakers(ScriptState* state);
void TakeWorker();
v8::Local<v8::Context> OpenWorkerContext(v8::Isolate* isolate,
                                         v8::MicrotaskQueue* queue,
                                         ScriptWrappable* scope);
void OpenWorkerRest(WorkerGlobalScope* global);
bool TakeAddress(const void* frame, std::string* address);

int KeepIdle(LocalDOMWindow*,
             std::vector<std::pair<int, v8::Local<v8::Object>>>&);
void OpenIdle(LocalDOMWindow*, int, v8::Local<v8::Function>);
void OpenIdleLast(LocalDOMWindow*, int);
v8::Local<v8::Object> WatchCall(MutationObserver*);
void KeepTimers(ExecutionContext*,
                base::Pickle&,
                std::vector<v8::Local<v8::Data>>&);
bool OpenTimers(ScriptState*,
                ExecutionContext*,
                base::PickleIterator&,
                const std::vector<v8::Local<v8::Value>>&);

}

#endif
