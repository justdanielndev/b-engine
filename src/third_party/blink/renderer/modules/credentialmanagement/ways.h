#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_CREDENTIALMANAGEMENT_WAYS_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_CREDENTIALMANAGEMENT_WAYS_H_

#include <array>
#include <string>
#include <utility>

#include "third_party/blink/renderer/bindings/core/v8/script_promise.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise_resolver.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/platform/bindings/trace_wrapper_v8_reference.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/supplementable.h"

namespace blink {

class AuthenticationCredentialsContainer;
class ContainerNode;
class Node;
class Credential;
class CredentialCreationOptions;
class CredentialRequestOptions;

class Ways final : public GarbageCollected<Ways>,
                   public Supplement<LocalDOMWindow> {
 public:
  static const char kSupplementName[];

  class Wish;
  class Refused;
  class Settled;
  class Try;
  class Tried;
  class Fine;

  static Ways* From(ScriptState* script_state);
  static Ways& Make(LocalDOMWindow& window);

  explicit Ways(LocalDOMWindow& window);

  void Before(ScriptState* script_state, const std::string& id);
  void After(ScriptState* script_state, const std::string& id);
  v8::Local<v8::Value> StandIn(ScriptState* script_state,
                               const std::string& id,
                               bool make,
                               v8::Local<v8::Value> options);
  void Inserted(ContainerNode& parent, Node& node);
  bool ready() const { return ready_; }
  bool Any() const { return !all_.empty(); }
  bool Offers(const CredentialCreationOptions* options) const;
  bool Offers(const CredentialRequestOptions* options) const;
  ScriptPromise<IDLNullable<Credential>> Ask(ScriptState* script_state,
                                             Wish* call,
                                             bool look);
  void Trace(Visitor* visitor) const override;

 private:
  enum Place { kMake, kUse, kOwnMake, kOwnUse, kReady, kPlaces };

  struct Way final : public GarbageCollected<Way> {
    void Trace(Visitor* visitor) const;

    std::string id;
    std::array<TraceWrapperV8Reference<v8::Value>, 2> does;
  };

  v8::Local<v8::Object> Holder(ScriptState* script_state, Place place);
  v8::Local<v8::Value> Read(ScriptState* script_state, Place place);
  bool Restore(ScriptState* script_state, Place place);
  bool Has(bool make) const;
  void Look(ScriptState* script_state, Wish* call);
  Try* Trying(const std::string& id) const;
  void Tell(ScriptState* script_state, Try* one, bool has);
  void Drop(ScriptState* script_state, Try* except);
  void Answered(ScriptState* script_state,
                Wish* call,
                Try* one,
                bool good,
                ScriptValue value);
  void Wait(ScriptState* script_state,
            Wish* call,
            ScriptPromiseResolver<IDLAny>* resolver,
            uint64_t turn);
  v8::MaybeLocal<v8::Value> Run(ScriptState* script_state,
                                Wish* call,
                                v8::Local<v8::Function> does);
  void Tell();

  ScriptValue Next(ScriptState* script_state, Wish* call, ScriptValue reason);
  void Picked(ScriptState* script_state,
              Wish* call,
              ScriptPromiseResolver<IDLAny>* resolver,
              ScriptValue reason,
              const std::string& id);
  void End(ScriptState* script_state,
           Wish* call,
           ScriptPromiseResolver<IDLAny>* resolver,
           uint64_t turn,
           bool good,
           ScriptValue value);
  void Late(ScriptState* script_state,
            Wish* call,
            ScriptPromiseResolver<IDLAny>* resolver,
            uint64_t turn);

  HeapVector<Member<Way>> all_;
  HeapVector<Member<Try>> tries_;
  std::array<TraceWrapperV8Reference<v8::Value>, 2> stands_;
  std::array<TraceWrapperV8Reference<v8::Value>, kPlaces> before_;
  bool ready_ = false;
  bool busy_ = false;
  uint64_t turn_ = 0;
};

}

#endif
