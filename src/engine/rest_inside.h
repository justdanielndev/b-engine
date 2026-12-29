#ifndef ENGINE_REST_INSIDE_H_
#define ENGINE_REST_INSIDE_H_

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "base/pickle.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-snapshot.h"

namespace blink {

class AbortSignal;
class Blob;
class Cache;
class DOMTask;
class Document;
class Element;
class Event;
class ExecutionContext;
class FontFace;
class LocalDOMWindow;
class MessageEvent;
class MutationObserver;
class Node;
class ScriptPromiseResolverBase;
class ScriptState;
class ScriptWrappable;
class SecurityOrigin;
class SourceBuffer;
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
bool StillWaking();
void WhenAwake(base::OnceClosure then);
void OnTheWay(int more);
void KeepLetter(LocalDOMWindow*, MessageEvent*, const SecurityOrigin* to);
void LetterArrived(MessageEvent*);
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
void KeepFeed(SourceBuffer*,
              int kind,
              double offset,
              double from,
              double to,
              int mode,
              base::span<const uint8_t> data,
              const String& type);
bool HoldsDrawing(LocalDOMWindow* window);
void SeeInserted(Node& root);
void Scrolled(Node* node);
void KeepAddress(ExecutionContext* of, const String& url, Blob* blob);
void DropAddress(ExecutionContext* of, const String& url);
void KeepCacheName(int64_t id, const String& name);
void KeepCache(int64_t id, Cache* cache);
void KeepFont(FontFace* font,
              const String& source,
              base::span<const uint8_t> data);
bool WasTimed(const Element* element);
bool Hushes(Node* node, const Event& event);
inline bool IsHushed(Node* node, const Event& event) {
  static const bool woken = RestsOn() && WasGiven();
  return woken && Hushes(node, event);
}
bool TakeAddress(const void* frame, std::string* address);

int KeepIdle(LocalDOMWindow*,
             std::vector<std::pair<int, v8::Local<v8::Object>>>&);
void OpenIdle(LocalDOMWindow*, int, v8::Local<v8::Function>);
void OpenIdleLast(LocalDOMWindow*, int);
v8::Local<v8::Object> WatchCall(MutationObserver*);
struct TaskKept {
  v8::Local<v8::Object> call;
  ScriptPromiseResolverBase* by;
  double later;
  int priority;
  AbortSignal* stop;
  AbortSignal* from;
};
void AddTask(DOMTask*);
std::vector<TaskKept> KeepTasks(LocalDOMWindow*);
int TasksStoppedBy(const AbortSignal*);
ScriptPromiseResolverBase* OpenTask(LocalDOMWindow*,
                                    ScriptState*,
                                    v8::Local<v8::Function>,
                                    double,
                                    int,
                                    AbortSignal*);
void KeepTimers(ExecutionContext*,
                base::Pickle&,
                std::vector<v8::Local<v8::Data>>&);
bool OpenTimers(ScriptState*,
                ExecutionContext*,
                base::PickleIterator&,
                const std::vector<v8::Local<v8::Value>>&);

}

#endif
