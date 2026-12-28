namespace blink {
namespace {
template <typename Tag, auto M>
struct RobW {
  friend auto Get(Tag) { return M; }
};
struct WatchCallTag {
  friend auto Get(WatchCallTag);
};
template struct RobW<WatchCallTag,
                     &MutationObserver::V8DelegateImpl::callback_>;
struct WatchDelegateTag {
  friend auto Get(WatchDelegateTag);
};
template struct RobW<WatchDelegateTag, &MutationObserver::delegate_>;
template <typename C, typename M>
v8::Local<v8::Object> CallOf(MutationObserver::Delegate* one, M C::* member) {
  static const void* const kind = *reinterpret_cast<const void* const*>(
      static_cast<MutationObserver::Delegate*>(
          MakeGarbageCollected<C>(nullptr, nullptr)));
  if (*reinterpret_cast<const void* const*>(one) != kind)
    return v8::Local<v8::Object>();
  return (static_cast<C*>(one)->*member)->CallbackObject();
}
}

v8::Local<v8::Object> WatchCall(MutationObserver* one) {
  return CallOf((one->*Get(WatchDelegateTag())).Get(), Get(WatchCallTag()));
}

}
