#include "engine/rest_memory.h"

#if defined(__APPLE__)
#include <mach-o/loader.h>
#endif

#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_set.h"
#include "include/v8-cppgc.h"
#include "src/api/api-inl.h"
#include "src/base/numerics/safe_conversions.h"
#include "src/baseline/baseline-batch-compiler.h"
#include "src/common/assert-scope.h"
#include "src/deoptimizer/deoptimizer.h"
#include "src/execution/local-isolate-inl.h"
#include "src/flags/flags.h"
#include "src/handles/global-handles-inl.h"
#include "src/handles/traced-handles.h"
#include "src/heap/cppgc-internal/heap-page.h"
#include "src/heap/cppgc-internal/heap-visitor.h"
#include "src/heap/cppgc-internal/sweeper.h"
#include "src/heap/cppgc-js/cpp-heap.h"
#include "src/heap/local-heap-inl.h"
#include "src/heap/safepoint.h"
#include "src/heap/visit-object.h"
#include "src/init/bootstrapper.h"
#include "src/objects/call-site-info-inl.h"
#include "src/objects/dependent-code-inl.h"
#include "src/objects/js-array-buffer-inl.h"
#include "src/objects/js-break-iterator-inl.h"
#include "src/objects/js-collator-inl.h"
#include "src/objects/js-date-time-format-inl.h"
#include "src/objects/js-display-names-inl.h"
#include "src/objects/js-duration-format-inl.h"
#include "src/objects/js-list-format-inl.h"
#include "src/objects/js-locale-inl.h"
#include "src/objects/js-number-format-inl.h"
#include "src/objects/js-plural-rules-inl.h"
#include "src/objects/js-regexp-inl.h"
#include "src/objects/js-relative-time-format-inl.h"
#include "src/objects/js-segment-iterator-inl.h"
#include "src/objects/js-segmenter-inl.h"
#include "src/objects/js-segments-inl.h"
#include "src/objects/promise-inl.h"
#include "src/objects/visitors.h"
#include "src/snapshot/context-serializer.h"
#include "src/snapshot/snapshot-utils.h"
#include "src/snapshot/snapshot.h"
#include "src/snapshot/startup-serializer.h"
#include "src/utils/version.h"
#include "src/wasm/wasm-objects-inl.h"

#if defined(__APPLE__)
extern "C" const mach_header_64 __dso_handle
    __attribute__((visibility("hidden")));
#else
extern "C" {
extern const char __ehdr_start __attribute__((visibility("hidden")));
extern const char _end __attribute__((visibility("hidden")));
}
#endif

namespace v8 {

namespace {
thread_local int t_left = 0;
thread_local bool t_waking = false;
thread_local bool t_grows = false;
thread_local StartupData* t_next = nullptr;

struct Image {
  uintptr_t start, stop;
};
const Image& Own() {
  static const Image own = [] {
#if defined(__APPLE__)
    uintptr_t stop = 0;
    const auto* head = &__dso_handle;
    const auto start = reinterpret_cast<uintptr_t>(head);
    const char* at = reinterpret_cast<const char*>(head + 1);
    uintptr_t text = 0;
    for (uint32_t n = 0; n < head->ncmds; ++n) {
      const auto* one = reinterpret_cast<const load_command*>(at);
      if (one->cmd == LC_SEGMENT_64) {
        const auto* part = reinterpret_cast<const segment_command_64*>(at);
        if (!strcmp(part->segname, SEG_TEXT))
          text = part->vmaddr;
        if (strcmp(part->segname, SEG_LINKEDIT) &&
            strcmp(part->segname, SEG_PAGEZERO))
          stop = std::max<uintptr_t>(stop, part->vmaddr + part->vmsize);
      }
      at += one->cmdsize;
    }
    return Image{start, stop - text + start};
#else
    return Image{reinterpret_cast<uintptr_t>(&__ehdr_start),
                 reinterpret_cast<uintptr_t>(&_end)};
#endif
  }();
  return own;
}
constexpr uintptr_t kInside = uintptr_t{1} << 62;
}

uintptr_t Shrink(uintptr_t address) {
  if (address >= Own().start && address < Own().stop)
    return (address - Own().start) | kInside;
  if (address) {
    ++t_left;
  }
  return 0;
}
uintptr_t Grow(uintptr_t address) {
  return address >> 62 == 1 ? (address & ~kInside) + Own().start : 0;
}
uintptr_t Start() {
  return Own().start;
}
void Left() {
  ++t_left;
}
int LeftBehind() {
  return t_left;
}
void Waking(bool on) {
  t_waking = on;
}
bool IsWaking() {
  return t_waking;
}

void GiveMemory(StartupData* memory) {
  t_next = memory;
  if (memory)
    t_grows = true;
}
StartupData* TakeMemory() {
  return std::exchange(t_next, nullptr);
}
bool Grows() {
  return t_grows;
}

uint64_t Kind() {
  uint64_t kind =
      base::hash_combine(internal::FlagList::Hash(), internal::Version::Hash(),
                         Own().stop - Own().start,
                         reinterpret_cast<uintptr_t>(&Own) - Own().start);
#if defined(__APPLE__)
  const auto* head = &__dso_handle;
  const char* at = reinterpret_cast<const char*>(head + 1);
  for (uint32_t n = 0; n < head->ncmds; ++n) {
    const auto* one = reinterpret_cast<const load_command*>(at);
    if (one->cmd == LC_UUID)
      for (uint8_t part : reinterpret_cast<const uuid_command*>(at)->uuid)
        kind = base::hash_combine(kind, part);
    at += one->cmdsize;
  }
#endif
  return kind;
}

namespace {
struct Seen final : internal::RootVisitor {
  std::vector<internal::Address> all;
  void VisitRootPointers(internal::Root,
                         const char*,
                         internal::FullObjectSlot from,
                         internal::FullObjectSlot to) final {
    for (auto at = from; at < to; ++at)
      all.push_back((*at).ptr());
  }
};
}

std::vector<Local<Data>> HeldBesides(Isolate* raw,
                                     const std::vector<Local<Data>>& known) {
  namespace i = internal;
  i::Isolate* isolate = reinterpret_cast<i::Isolate*>(raw);
  std::vector<Local<Data>> out;
  absl::flat_hash_set<i::Address> have;
  std::vector<i::DirectHandle<i::Object>> found;
  {
    i::DisallowGarbageCollection no_gc;
    for (auto one : known)
      have.insert((*Utils::OpenDirectHandle(*one)).ptr());
    Seen seen;
    isolate->traced_handles()->Iterate(&seen);
    for (i::Address one : seen.all)
      if (have.insert(one).second)
        found.push_back(i::direct_handle(i::Tagged<i::Object>(one), isolate));
  }
  for (auto one : found)
    if (i::IsHeapObject(*one))
      out.push_back(ToApiHandle<Data>(one));
  return out;
}

void Alive(Isolate* raw,
           std::vector<Local<Object>>* standins,
           int* strange,
           std::vector<std::pair<std::string, Local<Object>>>* formats) {
  namespace i = internal;
  i::Isolate* isolate = reinterpret_cast<i::Isolate*>(raw);
  std::vector<i::DirectHandle<i::JSObject>> found;
  std::vector<std::pair<std::string, i::DirectHandle<i::JSObject>>> kinds;
  {
    i::HeapObjectIterator it(isolate->heap());
    for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next()) {
      if (i::IsJSApiWrapperObject(o)) {
        found.push_back(i::direct_handle(i::Cast<i::JSObject>(o), isolate));
        continue;
      }
      const char* name = nullptr;
      if (i::IsJSCollator(o))
        name = "Intl.Collator";
      else if (i::IsJSDateTimeFormat(o))
        name = "Intl.DateTimeFormat";
      else if (i::IsJSNumberFormat(o))
        name = "Intl.NumberFormat";
      else if (i::IsJSPluralRules(o))
        name = "Intl.PluralRules";
      else if (i::IsJSRelativeTimeFormat(o))
        name = "Intl.RelativeTimeFormat";
      else if (i::IsJSListFormat(o))
        name = "Intl.ListFormat";
      else if (i::IsJSDisplayNames(o))
        name = "Intl.DisplayNames";
      else if (i::IsJSLocale(o))
        name = "Intl.Locale";
      else if (i::IsJSSegmenter(o))
        name = "Intl.Segmenter";
      else if (i::IsJSSegments(o) || i::IsJSSegmentIterator(o))
        name = "Segments";
      else if (i::IsJSDurationFormat(o))
        name = "Intl.DurationFormat";
      else if (i::IsJSV8BreakIterator(o))
        name = "Intl.v8BreakIterator";
      else if (i::IsWasmModuleObject(o) || i::IsWasmInstanceObject(o) ||
               i::IsWasmMemoryObject(o) || i::IsWasmTableObject(o) ||
               (i::IsJSFunction(o) &&
                i::Cast<i::JSFunction>(o)
                    ->shared()
                    ->HasWasmExportedFunctionData(isolate)))
        name = "WebAssembly";
      else if (i::IsJSArrayBuffer(o) &&
               i::Cast<i::JSArrayBuffer>(o)->is_shared())
        name = "SharedArrayBuffer";
      if (name && std::string_view(name).starts_with("Intl.") &&
          name[5] != 'v' && !i::IsJSDurationFormat(o))
        kinds.emplace_back(name + 5,
                           i::direct_handle(i::Cast<i::JSObject>(o), isolate));
      else if (name) {
        ++*strange;
      }
    }
  }
  for (auto one : found)
    standins->push_back(Utils::ToLocal(i::Cast<i::JSObject>(one)));
  for (auto& [name, one] : kinds)
    formats->emplace_back(name, Utils::ToLocal(i::Cast<i::JSObject>(one)));
}

Local<Object> InnerGlobal(Local<Context> one) {
  return Utils::ToLocal(internal::direct_handle(
      internal::Cast<internal::JSObject>(
          internal::Cast<internal::NativeContext>(Utils::OpenDirectHandle(*one))
              ->global_object()),
      internal::Isolate::Current()));
}

void AdoptWorld(Isolate* raw, Local<Context> one, MicrotaskQueue* queue) {
  auto* isolate = reinterpret_cast<internal::Isolate*>(raw);
  internal::Cast<internal::NativeContext>(Utils::OpenDirectHandle(*one))
      ->set_microtask_queue(
          isolate, queue ? static_cast<internal::MicrotaskQueue*>(queue)
                         : isolate->default_microtask_queue());
}

namespace {
class SameKind final : private cppgc::internal::HeapVisitor<SameKind> {
  friend class cppgc::internal::HeapVisitor<SameKind>;

 public:
  SameKind(cppgc::internal::HeapBase& heap,
           cppgc::internal::GCInfoIndex kind,
           std::vector<const void*>* out)
      : kind_(kind), out_(out) {
    heap.sweeper().FinishIfRunning();
    heap.object_allocator().ResetLinearAllocationBuffers();
    Traverse(heap.raw_heap());
  }

 private:
  bool VisitHeapObjectHeader(cppgc::internal::HeapObjectHeader& header) {
    if (!header.IsFree() && header.GetGCInfoIndex() == kind_)
      out_->push_back(header.ObjectStart());
    return true;
  }
  const cppgc::internal::GCInfoIndex kind_;
  std::vector<const void*>* const out_;
};
}
namespace {

class Holders final : private cppgc::internal::HeapVisitor<Holders> {
  friend class cppgc::internal::HeapVisitor<Holders>;

 public:
  std::vector<cppgc::internal::HeapObjectHeader*> found;
  Holders(cppgc::internal::HeapBase& heap,
          const std::unordered_set<uint64_t>& wide,
          const std::unordered_set<uint32_t>& narrow)
      : wide_(wide), narrow_(narrow) {
    heap.sweeper().FinishIfRunning();
    heap.object_allocator().ResetLinearAllocationBuffers();
    Traverse(heap.raw_heap());
  }

 private:
  bool VisitHeapObjectHeader(cppgc::internal::HeapObjectHeader& header) {
    if (header.IsFree())
      return true;
    const auto* at = reinterpret_cast<const uint32_t*>(header.ObjectStart());
    const size_t count =
        (header.IsLargeObject()
             ? cppgc::internal::LargePage::From(
                   cppgc::internal::BasePage::FromPayload(&header))
                   ->PayloadSize()
             : header.ObjectSize()) /
        4;
    for (size_t n = 0; n < count; ++n) {
      if (narrow_.contains(at[n]) ||
          (n % 2 == 0 && n + 1 < count &&
           wide_.contains(*reinterpret_cast<const uint64_t*>(at + n)))) {
        found.push_back(&header);
        break;
      }
    }
    return true;
  }
  const std::unordered_set<uint64_t>& wide_;
  const std::unordered_set<uint32_t>& narrow_;
};
struct Places final : internal::RootVisitor {
  internal::Address wanted;
  std::unordered_set<uint64_t> at;
  void VisitRootPointers(internal::Root,
                         const char*,
                         internal::FullObjectSlot from,
                         internal::FullObjectSlot to) final {
    for (auto one = from; one < to; ++one)
      if ((*one).ptr() == wanted)
        at.insert(one.address());
  }
};
}
namespace {
class AtPlace final : private cppgc::internal::HeapVisitor<AtPlace> {
  friend class cppgc::internal::HeapVisitor<AtPlace>;

 public:
  AtPlace(cppgc::internal::HeapBase& heap,
          const std::unordered_set<uint32_t>& wanted,
          size_t offset,
          std::vector<const void*>* out)
      : wanted_(wanted), offset_(offset), out_(out) {
    heap.sweeper().FinishIfRunning();
    heap.object_allocator().ResetLinearAllocationBuffers();
    Traverse(heap.raw_heap());
  }

 private:
  bool VisitHeapObjectHeader(cppgc::internal::HeapObjectHeader& header) {
    if (!header.IsFree() &&
        (header.IsLargeObject() || header.ObjectSize() >= offset_ + 4) &&
        wanted_.contains(*reinterpret_cast<const uint32_t*>(
            reinterpret_cast<const char*>(header.ObjectStart()) + offset_)))
      out_->push_back(header.ObjectStart());
    return true;
  }
  const std::unordered_set<uint32_t>& wanted_;
  const size_t offset_;
  std::vector<const void*>* const out_;
};
}

void HavingAt(Isolate* raw,
              const std::vector<const void*>& these,
              size_t offset,
              std::vector<const void*>* out) {
  std::unordered_set<uint32_t> wanted;
  for (const void* one : these)
    wanted.insert(cppgc::internal::CompressedPointer::Compress(one));
  AtPlace(*internal::CppHeap::From(
              reinterpret_cast<internal::Isolate*>(raw)->heap()->cpp_heap()),
          wanted, offset, out);
}

void HoldingAt(Isolate* raw,
               const std::vector<Local<Data>>& these,
               size_t offset,
               std::vector<std::pair<const void*, size_t>>* out) {
  auto* isolate = reinterpret_cast<internal::Isolate*>(raw);
  struct Slots final : internal::RootVisitor {
    std::unordered_map<internal::Address, size_t> wanted;
    std::unordered_map<uint64_t, size_t> at;
    void VisitRootPointers(internal::Root,
                           const char*,
                           internal::FullObjectSlot from,
                           internal::FullObjectSlot to) final {
      for (auto one = from; one < to; ++one)
        if (auto found = wanted.find((*one).ptr()); found != wanted.end())
          at[one.address()] = found->second;
    }
  } slots;
  for (size_t n = 0; n < these.size(); ++n)
    slots.wanted[(*Utils::OpenDirectHandle(*these[n])).ptr()] = n;
  isolate->traced_handles()->Iterate(&slots);
  struct Look final : private cppgc::internal::HeapVisitor<Look> {
    friend class cppgc::internal::HeapVisitor<Look>;
    const std::unordered_map<uint64_t, size_t>& at;
    size_t offset;
    std::vector<std::pair<const void*, size_t>>* out;
    Look(cppgc::internal::HeapBase& heap,
         const std::unordered_map<uint64_t, size_t>& a,
         size_t o,
         std::vector<std::pair<const void*, size_t>>* to)
        : at(a), offset(o), out(to) {
      heap.sweeper().FinishIfRunning();
      heap.object_allocator().ResetLinearAllocationBuffers();
      Traverse(heap.raw_heap());
    }
    bool VisitHeapObjectHeader(cppgc::internal::HeapObjectHeader& header) {
      if (header.IsFree() || header.IsLargeObject() ||
          header.ObjectSize() < offset + 8)
        return true;
      if (auto found = at.find(*reinterpret_cast<const uint64_t*>(
              reinterpret_cast<const char*>(header.ObjectStart()) + offset));
          found != at.end())
        out->emplace_back(header.ObjectStart(), found->second);
      return true;
    }
  };
  Look(*internal::CppHeap::From(isolate->heap()->cpp_heap()), slots.at, offset,
       out);
}

std::vector<bool> HeldByKind(Isolate* raw,
                             const std::vector<Local<Data>>& these,
                             std::string_view kind) {
  std::vector<bool> out(these.size());
  if (these.empty())
    return out;
  auto* isolate = reinterpret_cast<internal::Isolate*>(raw);
  struct Slots final : internal::RootVisitor {
    std::unordered_map<internal::Address, size_t> wanted;
    std::unordered_map<uint64_t, size_t> at;
    void VisitRootPointers(internal::Root,
                           const char*,
                           internal::FullObjectSlot from,
                           internal::FullObjectSlot to) final {
      for (auto one = from; one < to; ++one)
        if (auto found = wanted.find((*one).ptr()); found != wanted.end())
          at[one.address()] = found->second;
    }
  } slots;
  for (size_t n = 0; n < these.size(); ++n)
    slots.wanted[(*Utils::OpenDirectHandle(*these[n])).ptr()] = n;
  isolate->traced_handles()->Iterate(&slots);
  struct Look final : private cppgc::internal::HeapVisitor<Look> {
    friend class cppgc::internal::HeapVisitor<Look>;
    const std::unordered_map<uint64_t, size_t>& at;
    std::string_view kind;
    std::vector<bool>* out;
    Look(cppgc::internal::HeapBase& heap,
         const std::unordered_map<uint64_t, size_t>& a,
         std::string_view k,
         std::vector<bool>* to)
        : at(a), kind(k), out(to) {
      heap.sweeper().FinishIfRunning();
      heap.object_allocator().ResetLinearAllocationBuffers();
      Traverse(heap.raw_heap());
    }
    bool VisitHeapObjectHeader(cppgc::internal::HeapObjectHeader& header) {
      if (header.IsFree() || header.IsLargeObject() ||
          !std::string_view(header.GetName().value).starts_with(kind))
        return true;
      const auto* words =
          reinterpret_cast<const uint64_t*>(header.ObjectStart());
      for (size_t n = 0; n < header.ObjectSize() / 8; ++n)
        if (auto found = at.find(words[n]); found != at.end())
          (*out)[found->second] = true;
      return true;
    }
  };
  Look(*internal::CppHeap::From(isolate->heap()->cpp_heap()), slots.at, kind,
       &out);
  return out;
}

std::string WhoHolds(Isolate* raw, Local<Data> one) {
  auto* isolate = reinterpret_cast<internal::Isolate*>(raw);
  auto& heap = *internal::CppHeap::From(isolate->heap()->cpp_heap());
  Places places;
  places.wanted = (*Utils::OpenDirectHandle(*one)).ptr();
  isolate->traced_handles()->Iterate(&places);
  std::string out;
  std::unordered_set<uint32_t> narrow;
  std::unordered_set<uint64_t> wide = places.at;
  for (int level = 0; level < 4; ++level) {
    Holders holders(heap, wide, narrow);
    wide.clear();
    narrow.clear();
    if (holders.found.empty())
      break;
    out += level ? " < " : "";
    for (size_t n = 0; n < holders.found.size() && n < 3; ++n) {
      out += (n ? "," : "") + std::string(holders.found[n]->GetName().value);
      const void* start = holders.found[n]->ObjectStart();
      wide.insert(reinterpret_cast<uint64_t>(start));
      narrow.insert(cppgc::internal::CompressedPointer::Compress(start));
    }
  }
  return out;
}

void Loaded(Isolate* raw,
            std::vector<std::pair<Local<Function>, Local<Value>>>* out) {
  namespace i = internal;
  auto* isolate = reinterpret_cast<i::Isolate*>(raw);
  std::vector<
      std::pair<i::DirectHandle<i::JSFunction>, i::DirectHandle<i::Object>>>
      found;
  {
    i::HeapObjectIterator it(isolate->heap());
    for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next()) {
      if (!i::IsJSFunction(o) ||
          !i::Cast<i::JSFunction>(o)->shared()->IsApiFunction())
        continue;
      auto data =
          i::Cast<i::JSFunction>(o)->shared()->api_func_data()->callback_data(
              kAcquireLoad);
      if (i::IsJSReceiver(data))
        found.emplace_back(i::direct_handle(i::Cast<i::JSFunction>(o), isolate),
                           i::direct_handle(i::Cast<i::Object>(data), isolate));
    }
  }
  for (auto& [f, d] : found)
    out->emplace_back(Utils::ToLocal(f), Utils::ToLocal(d));
}
void Load(Local<Function> one, Local<Value> data) {
  namespace i = internal;
  auto f = i::Cast<i::JSFunction>(*Utils::OpenDirectHandle(*one));
  auto plan = f->shared()->api_func_data();
  plan->set_callback_data(
      data.IsEmpty()
          ? i::Tagged<i::Object>(
                i::ReadOnlyRoots(i::Isolate::Current()).undefined_value())
          : *Utils::OpenDirectHandle(*data),
      kReleaseStore);
}

Local<Value> DataOf(Local<Function> one) {
  namespace i = internal;
  auto o = Utils::OpenDirectHandle(*one);
  if (!i::IsJSFunction(*o))
    return Local<Value>();
  auto shared = i::Cast<i::JSFunction>(*o)->shared();
  if (!shared->IsApiFunction())
    return Local<Value>();
  auto data = shared->api_func_data()->callback_data(kAcquireLoad);
  if (!i::IsJSReceiver(data))
    return Local<Value>();
  return Utils::ToLocal(
      i::direct_handle(i::Cast<i::Object>(data), i::Isolate::Current()));
}
Local<Value> MetaOf(Local<Module> one) {
  namespace i = internal;
  auto o = Utils::OpenDirectHandle(*one);
  if (!i::IsSourceTextModule(*o))
    return Local<Value>();
  auto meta = i::Cast<i::SourceTextModule>(*o)->import_meta(kAcquireLoad);
  if (!i::IsJSReceiver(meta))
    return Local<Value>();
  return Utils::ToLocal(
      i::direct_handle(i::Cast<i::Object>(meta), i::Isolate::Current()));
}

namespace {
struct Walking final : internal::ObjectVisitor {
  absl::flat_hash_set<internal::Address> seen;
  std::vector<internal::Address> todo;
  void Meet(internal::Tagged<internal::HeapObject> one) {
    if (internal::IsAnyHole(one) || internal::IsWasmNull(one))
      return;
    if (seen.insert(one.ptr()).second)
      todo.push_back(one.ptr());
  }
  void VisitPointers(internal::Tagged<internal::HeapObject>,
                     internal::ObjectSlot from,
                     internal::ObjectSlot to) final {
    for (auto at = from; at < to; ++at) {
      auto one = at.load(internal::Isolate::Current());
      if (internal::IsHeapObject(one))
        Meet(internal::Cast<internal::HeapObject>(one));
    }
  }
  void VisitPointers(internal::Tagged<internal::HeapObject>,
                     internal::MaybeObjectSlot from,
                     internal::MaybeObjectSlot to) final {
    for (auto at = from; at < to; ++at) {
      internal::Tagged<internal::HeapObject> one;
      if (at.load(internal::Isolate::Current()).GetHeapObject(&one))
        Meet(one);
    }
  }
  void VisitCustomWeakPointers(internal::Tagged<internal::HeapObject>,
                               internal::ObjectSlot,
                               internal::ObjectSlot) final {}
  void VisitMapPointer(internal::Tagged<internal::HeapObject>) final {}
  void VisitInstructionStreamPointer(internal::Tagged<internal::Code>,
                                     internal::InstructionStreamSlot) final {}
  void VisitCodeTarget(internal::Tagged<internal::InstructionStream>,
                       internal::RelocInfo*) final {}
  void VisitEmbeddedPointer(internal::Tagged<internal::InstructionStream>,
                            internal::RelocInfo*) final {}
};
}

std::vector<bool> Reach(Isolate* raw,
                        const std::vector<Local<Data>>& from,
                        const std::vector<Local<Data>>& to) {
  auto* isolate = reinterpret_cast<internal::Isolate*>(raw);
  internal::DisallowGarbageCollection no_gc;
  Walking walk;
  auto start = [&](Local<Data> one) {
    auto o = *Utils::OpenDirectHandle(*one);
    if (internal::IsHeapObject(o))
      walk.Meet(internal::Cast<internal::HeapObject>(o));
  };
  for (auto one : from)
    start(one);
  while (!walk.todo.empty()) {
    auto o = internal::Cast<internal::HeapObject>(
        internal::Tagged<internal::Object>(walk.todo.back()));
    walk.todo.pop_back();
    if (internal::IsTemplateInfo(o))
      continue;
    walk.Meet(o->map());
    internal::VisitObjectBody(isolate, o, &walk);
  }
  std::vector<bool> out;
  for (auto one : to)
    out.push_back(walk.seen.contains((*Utils::OpenDirectHandle(*one)).ptr()));
  return out;
}

void Alike(Isolate* raw, const void* sample, std::vector<const void*>* out) {
  auto& heap = *internal::CppHeap::From(
      reinterpret_cast<internal::Isolate*>(raw)->heap()->cpp_heap());
  SameKind(
      heap,
      cppgc::internal::HeapObjectHeader::FromObject(sample).GetGCInfoIndex(),
      out);
}

const void* Whole(const void* inner) {
  return cppgc::internal::BasePage::FromPayload(const_cast<void*>(inner))
      ->ObjectHeaderFromInnerAddress(inner)
      .ObjectStart();
}

bool OfScript(Local<Data> one) {
  auto o = *Utils::OpenDirectHandle(*one);
  return internal::IsTemplateInfo(o) || internal::IsScript(o) ||
         internal::IsSharedFunctionInfo(o);
}

namespace {
bool FromLibrary(internal::Tagged<internal::Object> one) {
  return internal::IsForeign(one) ||
         (internal::IsHeapObject(one) && internal::IsCppGCManagedBase(one));
}
}

void Hollow(Local<Object> one) {
  namespace i = internal;
  auto o = *Utils::OpenDirectHandle(*one);
  for (int at = i::JSObject::kHeaderSize;
       at < i::JSObject::GetHeaderSize(o->map()); at += i::kTaggedSize) {
    auto slot = o->RawField(at);
    if (FromLibrary(slot.load(i::Isolate::Current())))
      slot.store(i::Smi::zero());
  }
}

void Refill(Local<Object> one, Local<Object> from) {
  namespace i = internal;
  auto o = *Utils::OpenDirectHandle(*one);
  auto f = *Utils::OpenDirectHandle(*from);
  if (o->map()->instance_type() != f->map()->instance_type())
    return;
  for (int at = i::JSObject::kHeaderSize;
       at < i::JSObject::GetHeaderSize(o->map()); at += i::kTaggedSize) {
    auto value = f->RawField(at).load(i::Isolate::Current());
    if (!FromLibrary(value))
      continue;
    o->RawField(at).store(value);
    i::WriteBarrier::ForValue(o, o->RawMaybeWeakField(at), value,
                              i::UPDATE_WRITE_BARRIER);
  }
}

std::vector<Local<Data>> Without(const std::vector<Local<Data>>& these,
                                 const std::vector<Local<Data>>& those) {
  absl::flat_hash_set<internal::Address> have;
  std::vector<Local<Data>> out;
  for (auto one : those)
    have.insert((*Utils::OpenDirectHandle(*one)).ptr());
  for (auto one : these)
    if (!have.contains((*Utils::OpenDirectHandle(*one)).ptr()))
      out.push_back(one);
  return out;
}
bool Cleaning(Isolate* raw) {
  return !internal::IsUndefined(reinterpret_cast<internal::Isolate*>(raw)
                                    ->heap()
                                    ->dirty_js_finalization_registries_list());
}

std::vector<const void*> Direct(Isolate* raw) {
  namespace i = internal;
  static_assert(sizeof(CFunction) == 2 * sizeof(void*));
  std::vector<const void*> all;
  auto look = [&](i::Tagged<i::HeapObject> o) {
    if (!i::IsFunctionTemplateInfo(o))
      return;
    auto one = i::Cast<i::FunctionTemplateInfo>(o);
    if (!i::IsFixedArray(one->GetCFunctionOverloads()))
      return;
    for (uint32_t n = 0; n < one->GetCFunctionsCount(); ++n)
      all.push_back(reinterpret_cast<const void*>(
          i::Cast<i::Foreign>(
              i::Cast<i::FixedArray>(one->GetCFunctionOverloads())->get(n))
              ->template foreign_address<i::kCFunctionTag>()));
  };
  auto* isolate = reinterpret_cast<i::Isolate*>(raw);
  {
    i::HeapObjectIterator it(isolate->heap());
    for (auto o = it.Next(); !o.is_null(); o = it.Next()) {
      look(o);
      if (i::IsSharedFunctionInfo(o) &&
          i::Cast<i::SharedFunctionInfo>(o)->IsApiFunction())
        look(i::Cast<i::SharedFunctionInfo>(o)->api_func_data());
    }
  }
  std::ranges::sort(all);
  all.erase(std::unique(all.begin(), all.end()), all.end());
  return all;
}

bool IsTask(Isolate* raw, Local<Object> one) {
  return Object::Unwrap<static_cast<CppHeapPointerTag>(
                            internal::kInspectorTaskInfoTag),
                        Object::Wrappable>(raw, one) != nullptr;
}
void MoveTask(Isolate* raw, Local<Object> from, Local<Object> to) {
  if (auto* task = Object::Unwrap<static_cast<CppHeapPointerTag>(
                                      internal::kInspectorTaskInfoTag),
                                  Object::Wrappable>(raw, from))
    Object::Wrap<static_cast<CppHeapPointerTag>(
        internal::kInspectorTaskInfoTag)>(raw, to, task);
}

int DataCount(Local<Context> one) {
  auto list =
      internal::Cast<internal::NativeContext>(Utils::OpenDirectHandle(*one))
          ->serialized_objects();
  return internal::IsFixedArray(list)
             ? static_cast<int>(
                   internal::Cast<internal::FixedArray>(list)->length().value())
             : 0;
}

void Sweep(Isolate* raw) {
  auto* heap = reinterpret_cast<internal::Isolate*>(raw)->heap();
  internal::EmbedderStackStateScope clean(
      heap, internal::EmbedderStackStateOrigin::kExplicitInvocation,
      cppgc::EmbedderStackState::kNoHeapPointers);
  heap->CollectAllAvailableGarbage(
      internal::GarbageCollectionReason::kLowMemoryNotification);
}

bool Unheard(Isolate* raw, Local<Promise> one) {
  auto p = Utils::OpenDirectHandle(*one);
  return p->status() == Promise::kPending && internal::IsSmi(p->reactions());
}

void Waits(Isolate* raw,
           std::vector<std::pair<Local<Promise>, Local<Function>>>* out) {
  namespace i = internal;
  auto* isolate = reinterpret_cast<i::Isolate*>(raw);
  std::vector<
      std::pair<i::DirectHandle<i::JSPromise>, i::DirectHandle<i::JSReceiver>>>
      found;
  {
    i::HeapObjectIterator it(isolate->heap());
    for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next()) {
      if (!i::IsJSPromise(o) ||
          i::Cast<i::JSPromise>(o)->status() != Promise::kPending)
        continue;
      for (i::Tagged<i::Object> at = i::Cast<i::JSPromise>(o)->reactions();
           i::IsPromiseReaction(at);
           at = i::Cast<i::PromiseReaction>(at)->next()) {
        auto one = i::Cast<i::PromiseReaction>(at);
        const i::Tagged<i::Object> ends[] = {one->fulfill_handler(),
                                             one->reject_handler()};
        for (i::Tagged<i::Object> end : ends)
          if (i::IsJSFunction(end) &&
              i::Cast<i::JSFunction>(end)->shared()->IsApiFunction())
            found.emplace_back(
                i::direct_handle(i::Cast<i::JSPromise>(o), isolate),
                i::direct_handle(i::Cast<i::JSReceiver>(end), isolate));
      }
    }
  }
  for (auto& [p, f] : found)
    out->emplace_back(Utils::ToLocal(i::Cast<i::JSObject>(p)).As<Promise>(),
                      Utils::ToLocal(i::Cast<i::JSObject>(f)).As<Function>());
}

StartupData WriteMemory(
    Isolate* raw,
    std::vector<Global<Context>>& worlds,
    std::vector<Local<Data>>& kept,
    const std::vector<std::vector<Local<Data>>>& inner,
    const std::vector<SerializeInternalFieldsCallback>& fields,
    const std::vector<SerializeContextDataCallback>& datas,
    const std::vector<SerializeAPIWrapperCallback>& wrappers,
    int more) {
  namespace i = internal;
  i::Isolate* isolate = reinterpret_cast<i::Isolate*>(raw);

  isolate->AbortConcurrentOptimization(i::BlockingBehavior::kBlock);
  isolate->enable_serializer();
  isolate->baseline_batch_compiler()->set_enabled(false);
  i::Deoptimizer::DeoptimizeAll(isolate);
  {
    HandleScope scope(raw);
    worlds.emplace(worlds.begin(), raw, Context::New(raw));
  }
  {
    i::HandleScope scope(isolate);
    i::DirectHandle<i::FixedArray> list = isolate->factory()->NewFixedArray(
        static_cast<int>(kept.size()), i::AllocationType::kOld);
    for (size_t n = 0; n < kept.size(); ++n)
      list->set(static_cast<int>(n), *Utils::OpenDirectHandle(*kept[n]));
    isolate->heap()->SetSerializedObjects(*list);
    i::DirectHandle<i::FixedArray> sizes = isolate->factory()->NewFixedArray(
        static_cast<int>(worlds.size()) - 1, i::AllocationType::kOld);
    for (size_t n = 0; n < worlds.size(); ++n) {
      i::DirectHandle<i::NativeContext> one = i::Cast<i::NativeContext>(
          Utils::OpenDirectHandle(*worlds[n].Get(raw)));
      one->set_serialized_objects(
          i::ReadOnlyRoots(isolate).empty_fixed_array());
      if (!n)
        continue;
      sizes->set(static_cast<int>(n) - 1,
                 i::Smi::FromInt(one->global_proxy()->Size()));
      const auto& mine = inner[n - 1];
      i::DirectHandle<i::FixedArray> values = isolate->factory()->NewFixedArray(
          static_cast<int>(mine.size()), i::AllocationType::kOld);
      for (size_t m = 0; m < mine.size(); ++m)
        values->set(static_cast<int>(m), *Utils::OpenDirectHandle(*mine[m]));
      one->set_serialized_objects(*values);
    }
    isolate->heap()->SetSerializedGlobalProxySizes(*sizes);
  }

  isolate->descriptor_lookup_cache()->Clear();
  isolate->heap()->CollectAllAvailableGarbage(
      i::GarbageCollectionReason::kSnapshotCreator);
  {
    i::HandleScope scope(isolate);
    isolate->heap()->CompactWeakArrayLists();
  }

  {
    i::HandleScope scope(isolate);
    std::vector<i::Handle<i::JSGlobalObject>> windows;
    {
      i::HeapObjectIterator it(isolate->heap());
      for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next())
        if (i::IsJSGlobalObject(o))
          windows.push_back(i::handle(i::Cast<i::JSGlobalObject>(o), isolate));
    }
    for (const char* name : {"module_system", "modules"}) {
      auto field = Utils::OpenHandle(
          *Private::ForApi(raw, String::NewFromUtf8(raw, name).ToLocalChecked())
               .As<Data>()
               .As<Name>());
      for (auto window : windows) {
        i::LookupIterator at(isolate, window, i::Cast<i::Name>(field), window,
                             i::LookupIterator::OWN);
        if (at.IsFound())
          (void)i::JSReceiver::DeleteProperty(&at, i::LanguageMode::kSloppy);
      }
    }
  }

  {
    i::HandleScope scope(isolate);
    std::vector<i::DirectHandle<i::CallSiteInfo>> lines;
    {
      i::HeapObjectIterator it(isolate->heap());
      for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next())
        if (i::IsCallSiteInfo(o))
          lines.push_back(
              i::direct_handle(i::Cast<i::CallSiteInfo>(o), isolate));
    }
    for (auto line : lines)
      if (!line->IsPromiseAll() && !line->IsPromiseAllSettled() &&
          !line->IsPromiseAny())
        i::CallSiteInfo::GetSourcePosition(line);
    for (auto line : lines)
      *reinterpret_cast<uint32_t*>(line->address() + i::kTaggedSize) = 0;

    using F = i::CallSiteInfo::Fields;
    std::vector<i::Handle<i::FixedArray>> stacks;
    {
      i::HeapObjectIterator it(isolate->heap());
      for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null();
           o = it.Next()) {
        if (!i::IsFixedArrayExact(o))
          continue;
        auto a = i::Cast<i::FixedArray>(o);
        const int size = a->length().value();
        for (int n = 0; n + F::kCount <= size; n += F::kCount)
          if (i::IsCodeWrapper(a->get(n + F::kCode)) &&
              i::IsSmi(a->get(n + F::kOffset)) &&
              i::IsSmi(a->get(n + F::kFlags))) {
            stacks.push_back(i::handle(a, isolate));
            break;
          }
      }
    }
    for (auto stack : stacks) {
      const int size = stack->length().value();
      for (int n = 0; n + F::kCount <= size; n += F::kCount) {
        if (!i::IsCodeWrapper(stack->get(n + F::kCode)))
          continue;
        i::HandleScope inside(isolate);
        if (i::Smi::ToInt(stack->get(n + F::kFlags)) &
            i::CallSiteInfo::kDeferredFlagsMask)
          i::CallSiteInfo::ExpandDeferredFrames(isolate, stack);
        if (!i::IsCodeWrapper(stack->get(n + F::kCode)))
          continue;
        auto line = i::CallSiteInfo::ConstructFromRawData(isolate, stack,
                                                          n / F::kCount);
        if (!line->IsPromiseAll() && !line->IsPromiseAllSettled() &&
            !line->IsPromiseAny()) {
          stack->set(n + F::kOffset,
                     i::Smi::FromInt(i::CallSiteInfo::GetSourcePosition(line)));
          stack->set(
              n + F::kFlags,
              i::Smi::FromInt(i::Smi::ToInt(stack->get(n + F::kFlags)) |
                              i::CallSiteInfo::kIsSourcePositionComputed));
        }
        stack->set(n + F::kCode, i::ReadOnlyRoots(isolate).undefined_value());
      }
    }
    i::HeapObjectIterator it(isolate->heap());
    for (i::Tagged<i::HeapObject> o = it.Next(); !o.is_null(); o = it.Next()) {
      if (i::IsSharedFunctionInfo(o)) {
        auto f = i::Cast<i::SharedFunctionInfo>(o);
        if (f->HasBaselineCode())
          f->FlushBaselineCode();
      } else if (i::IsRegExpData(o)) {
        auto d = i::TrustedCast<i::RegExpData>(o);
        if (d->HasCompiledCode())
          i::TrustedCast<i::IrRegExpData>(d)
              ->DiscardCompiledCodeForSerialization();
      } else if (i::IsJSFunction(o)) {
        auto f = i::Cast<i::JSFunction>(o);
        f->CompleteInobjectSlackTrackingIfActive(isolate);
        if (i::IsScript(f->shared()->script()) &&
            i::Cast<i::Script>(f->shared()->script())->type() ==
                i::Script::Type::kExtension)
          continue;
        if (f->CanDiscardCompiled(isolate))
          f->UpdateCode(isolate, *BUILTIN_CODE(isolate, CompileLazy));
        if (!i::IsUndefined(f->raw_feedback_cell()->value()))
          f->raw_feedback_cell()->set_value(
              i::ReadOnlyRoots(isolate).undefined_value());
      } else if (i::IsMap(o) && !i::HeapLayout::InReadOnlySpace(o))
        i::Cast<i::Map>(o)->set_dependent_code(
            i::DependentCode::empty_dependent_code(i::ReadOnlyRoots(isolate)));
    }
  }

  isolate->heap()->SetJSToWasmWrappers(
      isolate->heap()->empty_protected_weak_fixed_array());
  isolate->heap()->SetFunctionsMarkedForManualOptimization(
      i::ReadOnlyRoots(isolate).undefined_value());
  isolate->heap()->SetFunctionsMarkedForDisabledEagerInlining(
      i::ReadOnlyRoots(isolate).undefined_value());

  i::SafepointScope safe(isolate, isolate->has_shared_space()
                                      ? i::SafepointKind::kGlobal
                                      : i::SafepointKind::kIsolate);
  i::DisallowGarbageCollection no_gc;
  std::vector<i::Tagged<i::Context>> all;
  {
    i::HandleScope scope(isolate);
    for (auto& one : worlds)
      all.push_back(*Utils::OpenDirectHandle(*one.Get(raw)));
  }
  t_left = 0;
  for (auto& one : worlds)
    one.Reset();
  std::vector<i::SerializeEmbedderFieldsCallback> calls;
  for (size_t n = 0; n < fields.size(); ++n)
    calls.push_back(
        i::SerializeEmbedderFieldsCallback(fields[n], datas[n], wrappers[n]));
  i::Snapshot::SerializerFlags how;
  if (more & 1)
    how |= i::Snapshot::kAllowUnknownExternalReferencesForTesting;
  if (more & 2)
    how |= i::Snapshot::kAllowActiveIsolateForTesting;
  if (more & 4)
    how |= i::Snapshot::kReconstructReadOnlyAndSharedObjectCachesForTesting;

  StartupData out = i::Snapshot::Create(isolate, &all, calls, safe, no_gc, how);

  return out;
}

}
