#include <vector>

namespace blink {
ReadRequest* NewRead(ScriptPromiseResolver<ReadableStreamReadResult>*);
ScriptPromiseResolverBase* ReadOwes(ReadRequest*);
const void* ReadKind();
namespace {
template <typename Tag, auto M>
struct RobR {
  friend auto Get(Tag) { return M; }
};
struct ReadAll {
  friend auto Get(ReadAll);
};
template struct RobR<ReadAll, &ReadableStreamDefaultReader::read_requests_>;
struct ReadPromise {
  friend auto Get(ReadPromise);
};
template struct RobR<
    ReadPromise,
    &ReadableStreamDefaultReader::DefaultReaderReadRequest::resolver_>;
template <typename T>
const void* KindOf(const T* one) {
  return *reinterpret_cast<const void* const*>(one);
}
}
template <typename T>
struct Reads {
  friend ReadRequest* NewRead(
      ScriptPromiseResolver<ReadableStreamReadResult>* by) {
    return MakeGarbageCollected<T>(by);
  }
  friend ScriptPromiseResolverBase* ReadOwes(ReadRequest* one) {
    return static_cast<T*>(one)->*Get(ReadPromise());
  }
  friend const void* ReadKind() {
    return KindOf<ReadRequest>(MakeGarbageCollected<T>(nullptr));
  }
};
template struct Reads<ReadableStreamDefaultReader::DefaultReaderReadRequest>;

bool FlowOwes(ReadableStreamDefaultReader* reader,
              std::vector<ScriptPromiseResolverBase*>& all) {
  static const void* const own = ReadKind();
  for (auto& one : reader->*Get(ReadAll())) {
    if (KindOf(one.Get()) != own)
      return false;
    all.push_back(ReadOwes(one));
  }
  return true;
}
void FlowOwe(ReadableStreamDefaultReader* reader,
             ScriptPromiseResolver<ReadableStreamReadResult>* by) {
  (reader->*Get(ReadAll())).push_back(NewRead(by));
}
}
