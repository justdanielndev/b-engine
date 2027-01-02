#ifndef ENGINE_REST_MEMORY_H_
#define ENGINE_REST_MEMORY_H_

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "v8/include/v8-context.h"
#include "v8/include/v8-data.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-script.h"
#include "v8/include/v8-snapshot.h"

namespace v8 {

class MicrotaskQueue;

uintptr_t Shrink(uintptr_t address);
uintptr_t Grow(uintptr_t address);
uintptr_t Start();
void Left();
int LeftBehind();
void Waking(bool on);
bool IsWaking();
void GiveMemory(StartupData* memory);
StartupData* TakeMemory();
bool Grows();
uint64_t Kind();

std::vector<Local<Data>> HeldBesides(Isolate*, const std::vector<Local<Data>>&);
void Alive(Isolate*,
           std::vector<Local<Object>>*,
           int*,
           std::vector<std::pair<std::string, Local<Object>>>*);
void Hollow(Local<Object>);
void Refill(Local<Object>, Local<Object>);
bool OfScript(Local<Data>);
bool Cleaning(Isolate*);
std::vector<Local<Data>> Without(const std::vector<Local<Data>>&,
                                 const std::vector<Local<Data>>&);
Local<Object> InnerGlobal(Local<Context>);
const void* Whole(const void*);
Local<Value> DataOf(Local<Function>);
void Loaded(Isolate*, std::vector<std::pair<Local<Function>, Local<Value>>>*);
void Load(Local<Function>, Local<Value>);
Local<Value> MetaOf(Local<Module>);
std::string WhoHolds(Isolate*, Local<Data>);
std::vector<bool> HeldByKind(Isolate*,
                             const std::vector<Local<Data>>&,
                             std::string_view kind);
void HoldingAt(Isolate*,
               const std::vector<Local<Data>>&,
               size_t,
               std::vector<std::pair<const void*, size_t>>*);
std::vector<bool> Reach(Isolate*,
                        const std::vector<Local<Data>>&,
                        const std::vector<Local<Data>>&);
void HavingAt(Isolate*,
              const std::vector<const void*>&,
              size_t,
              std::vector<const void*>*);
void Alike(Isolate*, const void*, std::vector<const void*>*);
void AdoptWorld(Isolate*, Local<Context>, MicrotaskQueue*);
int DataCount(Local<Context>);
bool Unheard(Isolate*, Local<Promise>);
void Waits(Isolate*, std::vector<std::pair<Local<Promise>, Local<Function>>>*);
void Sweep(Isolate*);
bool IsTask(Isolate*, Local<Object>);
void MoveTask(Isolate*, Local<Object>, Local<Object>);
std::vector<const void*> Direct(Isolate*);
StartupData WriteMemory(Isolate*,
                        std::vector<Global<Context>>&,
                        std::vector<Local<Data>>&,
                        const std::vector<std::vector<Local<Data>>>&,
                        const std::vector<SerializeInternalFieldsCallback>&,
                        const std::vector<SerializeContextDataCallback>&,
                        const std::vector<SerializeAPIWrapperCallback>&,
                        int);

}

#endif
