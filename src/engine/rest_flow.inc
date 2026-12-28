#include <array>

namespace blink {
namespace {
template <typename Tag, auto M>
struct RobF {
  friend auto Get(Tag) { return M; }
};
#define ROBF(Tag, Class, member) \
  struct Tag {                   \
    friend auto Get(Tag);        \
  };                             \
  template struct RobF<Tag, &Class::member>;
ROBF(FlowOn, JavaScriptStreamAlgorithmWithoutExtraArg, recv_)
ROBF(FlowCall, JavaScriptStreamAlgorithmWithoutExtraArg, callback_)
ROBF(FlowOn2, JavaScriptStreamAlgorithmWithExtraArg, recv_)
ROBF(FlowCall2, JavaScriptStreamAlgorithmWithExtraArg, callback_)
ROBF(FlowWith, JavaScriptStreamAlgorithmWithExtraArg, extra_arg_)
ROBF(FlowSize, JavaScriptSizeAlgorithm, callback_)
#undef ROBF
template <typename T>
const void* KindOf(const T* one) {
  return *reinterpret_cast<const void* const*>(one);
}
}

int FlowAsks(v8::Isolate* isolate,
             StreamAlgorithm* one,
             std::array<v8::Local<v8::Value>, 3>& parts) {
  static const void* const none =
      KindOf<StreamAlgorithm>(MakeGarbageCollected<TrivialStreamAlgorithm>());
  static const void* const plain = KindOf<StreamAlgorithm>(
      MakeGarbageCollected<JavaScriptStreamAlgorithmWithoutExtraArg>(
          isolate, v8::Local<v8::Function>(), v8::Local<v8::Object>(), nullptr,
          nullptr));
  static const void* const more = KindOf<StreamAlgorithm>(
      MakeGarbageCollected<JavaScriptStreamAlgorithmWithExtraArg>(
          isolate, v8::Local<v8::Function>(), v8::Local<v8::Value>(),
          v8::Local<v8::Object>(), nullptr, nullptr));
  if (KindOf(one) == none)
    return 0;
  if (KindOf(one) == plain) {
    auto* its = static_cast<JavaScriptStreamAlgorithmWithoutExtraArg*>(one);
    parts = {(its->*Get(FlowOn())).Get(isolate),
             (its->*Get(FlowCall())).GetFunction(isolate)};
    return 1;
  }
  if (KindOf(one) == more) {
    auto* its = static_cast<JavaScriptStreamAlgorithmWithExtraArg*>(one);
    parts = {(its->*Get(FlowOn2())).Get(isolate),
             (its->*Get(FlowCall2())).GetFunction(isolate),
             (its->*Get(FlowWith())).Get(isolate)};
    return 2;
  }
  return -1;
}

int FlowMeasures(v8::Isolate* isolate,
                 StrategySizeAlgorithm* one,
                 v8::Local<v8::Value>& call) {
  static const void* const none = KindOf<StrategySizeAlgorithm>(
      MakeGarbageCollected<DefaultSizeAlgorithm>());
  static const void* const page = KindOf<StrategySizeAlgorithm>(
      MakeGarbageCollected<JavaScriptSizeAlgorithm>(
          isolate, v8::Local<v8::Function>(), nullptr, nullptr));
  if (KindOf(one) == none)
    return 0;
  if (KindOf(one) != page)
    return -1;
  call = (static_cast<JavaScriptSizeAlgorithm*>(one)->*Get(FlowSize()))
             .GetFunction(isolate);
  return 1;
}
}
