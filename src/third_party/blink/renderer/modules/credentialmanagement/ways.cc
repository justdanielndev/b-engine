#include "third_party/blink/renderer/modules/credentialmanagement/ways.h"

#include <cstdint>
#include <vector>

#include "base/time/time.h"
#include "services/network/public/mojom/permissions_policy/permissions_policy_feature.mojom-shared.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/public/web/web_ways.h"
#include "third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.h"
#include "third_party/blink/renderer/bindings/core/v8/script_value.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_script_runner.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_authenticator_selection_criteria.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_credential_creation_options.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_credential_request_options.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_credentials_container.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_public_key_credential.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_public_key_credential_creation_options.h"
#include "third_party/blink/renderer/core/css/css_primitive_value.h"
#include "third_party/blink/renderer/core/css_value_keywords.h"
#include "third_party/blink/renderer/core/dom/container_node.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/inserted.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/navigator.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/html/html_body_element.h"
#include "third_party/blink/renderer/core/html/html_element.h"
#include "third_party/blink/renderer/modules/credentialmanagement/authentication_credentials_container.h"
#include "third_party/blink/renderer/modules/credentialmanagement/credential.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_context_data.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"

namespace blink {
namespace {

constexpr base::TimeDelta kLongest = base::Minutes(3);
constexpr wtf_size_t kMostWays = 8;

const char* NameOf(int place) {
  static constexpr const char* kNames[] = {
      "create", "get", "create", "get",
      "isUserVerifyingPlatformAuthenticatorAvailable"};
  return kNames[place];
}

WebLocalFrame* FrameOf(ScriptState* script_state) {
  auto* window =
      DynamicTo<LocalDOMWindow>(ExecutionContext::From(script_state));
  return window && window->GetFrame()
             ? WebLocalFrameImpl::FromFrame(window->GetFrame())
             : nullptr;
}

ScriptState* StateOf(WebLocalFrame* frame) {
  LocalFrame* local = To<WebLocalFrameImpl>(frame)->GetFrame();
  return local && local->DomWindow() && local->DomWindow()->IsSecureContext()
             ? ToScriptStateForMainWorld(local)
             : nullptr;
}

std::string Plain(v8::Isolate* isolate, v8::Local<v8::Value> value) {
  return value->IsString()
             ? ToCoreString(isolate, value.As<v8::String>()).Utf8()
             : std::string();
}

std::string PasskeyOf(ScriptState* script_state, v8::Local<v8::Value> value) {
  v8::TryCatch caught(script_state->GetIsolate());
  v8::Local<v8::Value> id;
  return value->IsObject() &&
                 value.As<v8::Object>()
                     ->Get(script_state->GetContext(),
                           V8AtomicString(script_state->GetIsolate(), "id"))
                     .ToLocal(&id)
             ? Plain(script_state->GetIsolate(), id)
             : std::string();
}

void StandInCalled(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  ScriptState* script_state = ScriptState::ForCurrentRealm(isolate);
  auto* window =
      DynamicTo<LocalDOMWindow>(ExecutionContext::From(script_state));
  const std::string about = Plain(isolate, info.Data().As<v8::Value>());
  if (window && !about.empty()) {
    info.GetReturnValue().Set(Ways::Make(*window).StandIn(
        script_state, about.substr(1), about[0] == 'm', info[0]));
  }
}

void Seen(ContainerNode& parent, Node& node) {
  if (LocalDOMWindow* window = parent.GetDocument().domWindow()) {
    if (Ways* ways = Supplement<LocalDOMWindow>::From<Ways>(*window)) {
      ways->Inserted(parent, node);
    }
  }
}

}

const char Ways::kSupplementName[] = "Ways";

class Ways::Wish final : public GarbageCollected<Ways::Wish> {
 public:
  Wish(AuthenticationCredentialsContainer* container,
       const CredentialCreationOptions* make,
       const CredentialRequestOptions* use,
       ScriptState* script_state,
       const ScriptValue& raw)
      : container(container),
        make(make),
        use(use),
        raw(script_state->GetIsolate(), raw.V8Value()) {}

  void Trace(Visitor* visitor) const {
    visitor->Trace(container);
    visitor->Trace(make);
    visitor->Trace(use);
    visitor->Trace(raw);
  }

  const Member<AuthenticationCredentialsContainer> container;
  const Member<const CredentialCreationOptions> make;
  const Member<const CredentialRequestOptions> use;
  const TraceWrapperV8Reference<v8::Value> raw;
};

class Ways::Refused final : public ThenCallable<IDLAny, Ways::Refused, IDLAny> {
 public:
  Refused(Ways* ways, Wish* call) : ways_(ways), call_(call) {}

  ScriptValue React(ScriptState* script_state, ScriptValue reason) {
    return ways_->Next(script_state, call_, reason);
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(ways_);
    visitor->Trace(call_);
    ThenCallable::Trace(visitor);
  }

 private:
  const Member<Ways> ways_;
  const Member<Wish> call_;
};

class Ways::Settled final : public ThenCallable<IDLAny, Ways::Settled> {
 public:
  Settled(Ways* ways,
          Wish* call,
          ScriptPromiseResolver<IDLAny>* resolver,
          uint64_t turn,
          bool good)
      : ways_(ways),
        call_(call),
        resolver_(resolver),
        turn_(turn),
        good_(good) {}

  void React(ScriptState* script_state, ScriptValue value) {
    ways_->End(script_state, call_, resolver_, turn_, good_, value);
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(ways_);
    visitor->Trace(call_);
    visitor->Trace(resolver_);
    ThenCallable::Trace(visitor);
  }

 private:
  const Member<Ways> ways_;
  const Member<Wish> call_;
  const Member<ScriptPromiseResolver<IDLAny>> resolver_;
  const uint64_t turn_;
  const bool good_;
};

class Ways::Try final : public GarbageCollected<Ways::Try> {
 public:
  explicit Try(const std::string& id) : id(id) {}

  void Trace(Visitor* visitor) const {
    visitor->Trace(value);
    visitor->Trace(resolver);
    visitor->Trace(aside);
    visitor->Trace(held);
  }

  const std::string id;
  TraceWrapperV8Reference<v8::Value> value;
  Member<ScriptPromiseResolver<IDLAny>> resolver;
  Member<ScriptPromiseResolver<IDLAny>> aside;
  HeapVector<Member<HTMLElement>> held;
  uint64_t turn = 0;
  bool none = false;
  bool settled = false;
  bool good = false;
};

class Ways::Tried final : public ThenCallable<IDLAny, Ways::Tried> {
 public:
  Tried(Ways* ways, Wish* call, Try* one, bool good)
      : ways_(ways), call_(call), one_(one), good_(good) {}

  void React(ScriptState* script_state, ScriptValue value) {
    ways_->Answered(script_state, call_, one_, good_, value);
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(ways_);
    visitor->Trace(call_);
    visitor->Trace(one_);
    ThenCallable::Trace(visitor);
  }

 private:
  const Member<Ways> ways_;
  const Member<Wish> call_;
  const Member<Try> one_;
  const bool good_;
};

class Ways::Fine final : public ThenCallable<IDLAny, Ways::Fine, IDLAny> {
 public:
  explicit Fine(Ways* ways) : ways_(ways) {}

  ScriptValue React(ScriptState* script_state, ScriptValue value) {
    ways_->Drop(script_state, nullptr);
    return value;
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(ways_);
    ThenCallable::Trace(visitor);
  }

 private:
  const Member<Ways> ways_;
};

void Ways::Way::Trace(Visitor* visitor) const {
  for (const auto& one : does) {
    visitor->Trace(one);
  }
}

Ways::Ways(LocalDOMWindow& window) : Supplement<LocalDOMWindow>(window) {}

Ways& Ways::Make(LocalDOMWindow& window) {
  Ways* ways = Supplement<LocalDOMWindow>::From<Ways>(window);
  if (!ways) {
    ways = MakeGarbageCollected<Ways>(window);
    ProvideTo(window, ways);
  }
  return *ways;
}

Ways* Ways::From(ScriptState* script_state) {
  if (!g_ways || !script_state->ContextIsValid() ||
      !script_state->World().IsMainWorld()) {
    return nullptr;
  }
  auto* window =
      DynamicTo<LocalDOMWindow>(ExecutionContext::From(script_state));
  Ways* ways =
      window ? Supplement<LocalDOMWindow>::From<Ways>(*window) : nullptr;
  return ways && ways->Any() ? ways : nullptr;
}

void Ways::Trace(Visitor* visitor) const {
  visitor->Trace(all_);
  visitor->Trace(tries_);
  for (const auto& one : stands_) {
    visitor->Trace(one);
  }
  for (const auto& one : before_) {
    visitor->Trace(one);
  }
  Supplement<LocalDOMWindow>::Trace(visitor);
}

v8::Local<v8::Object> Ways::Holder(ScriptState* script_state, Place place) {
  V8PerContextData* data = script_state->PerContextData();
  if (!data) {
    return {};
  }
  switch (place) {
    case kMake:
    case kUse:
      return data->PrototypeForType(
          V8CredentialsContainer::GetWrapperTypeInfo());
    case kOwnMake:
    case kOwnUse: {
      v8::Local<v8::Value> own = ToV8Traits<CredentialsContainer>::ToV8(
          script_state, AuthenticationCredentialsContainer::credentials(
                            *GetSupplementable()->navigator()));
      return own->IsObject() ? own.As<v8::Object>() : v8::Local<v8::Object>();
    }
    default:
      return data->ConstructorForType(
          V8PublicKeyCredential::GetWrapperTypeInfo());
  }
}

v8::Local<v8::Value> Ways::Read(ScriptState* script_state, Place place) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Context> context = script_state->GetContext();
  v8::Local<v8::Value> nothing = v8::Undefined(isolate);
  v8::TryCatch caught(isolate);
  v8::Local<v8::Object> holder = Holder(script_state, place);
  v8::Local<v8::Value> about;
  if (holder.IsEmpty() || holder->IsProxy() ||
      !holder
           ->GetOwnPropertyDescriptor(context,
                                      V8AtomicString(isolate, NameOf(place)))
           .ToLocal(&about) ||
      !about->IsObject()) {
    return nothing;
  }
  v8::Local<v8::Value> value;
  return about.As<v8::Object>()
                 ->GetRealNamedProperty(context,
                                        V8AtomicString(isolate, "value"))
                 .ToLocal(&value)
             ? value
             : nothing;
}

bool Ways::Restore(ScriptState* script_state, Place place) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Context> context = script_state->GetContext();
  v8::TryCatch caught(isolate);
  v8::Local<v8::Object> holder = Holder(script_state, place);
  v8::Local<v8::String> name = V8AtomicString(isolate, NameOf(place));
  v8::Local<v8::Value> before = before_[place].Get(isolate);
  if (holder.IsEmpty() || before.IsEmpty()) {
    return false;
  }
  if (before->IsUndefined()) {
    return holder->Delete(context, name).FromMaybe(false);
  }
  v8::PropertyDescriptor old(before, true);
  old.set_enumerable(true);
  old.set_configurable(true);
  return holder->DefineProperty(context, name, old).FromMaybe(false);
}

void Ways::Before(ScriptState* script_state, const std::string& id) {
  for (int place = 0; place < kPlaces; ++place) {
    before_[place].Reset(script_state->GetIsolate(),
                         Read(script_state, static_cast<Place>(place)));
  }
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Context> context = script_state->GetContext();
  for (Place place : {kMake, kUse}) {
    v8::TryCatch caught(isolate);
    v8::Local<v8::Value> before = before_[place].Get(isolate);
    v8::Local<v8::Object> holder = Holder(script_state, place);
    v8::Local<v8::Function> stand;
    stands_[place].Reset();
    if (holder.IsEmpty() || !before->IsFunction() ||
        before.As<v8::Function>()->ScriptId() !=
            v8::UnboundScript::kNoScriptId ||
        !v8::Function::New(
             context, &StandInCalled,
             V8String(isolate,
                      String::FromUtf8((place == kMake ? "m" : "u") + id)),
             0, v8::ConstructorBehavior::kThrow)
             .ToLocal(&stand)) {
      continue;
    }
    v8::Local<v8::String> name = V8AtomicString(isolate, NameOf(place));
    stand->SetName(name);
    v8::PropertyDescriptor now(stand, true);
    now.set_enumerable(true);
    now.set_configurable(true);
    if (holder->DefineProperty(context, name, now).FromMaybe(false)) {
      stands_[place].Reset(isolate, stand);
    }
  }
}

void Ways::After(ScriptState* script_state, const std::string& id) {
  v8::Isolate* isolate = script_state->GetIsolate();
  std::array<v8::Local<v8::Value>, kPlaces> now;
  std::array<bool, kPlaces> fresh;
  for (int place = 0; place < kPlaces; ++place) {
    now[place] = Read(script_state, static_cast<Place>(place));
    v8::Local<v8::Value> before = before_[place].Get(isolate);
    fresh[place] = !before.IsEmpty() && now[place]->IsFunction() &&
                   !now[place]->StrictEquals(before);
  }
  for (Place place : {kMake, kUse}) {
    v8::Local<v8::Value> stand = stands_[place].Get(isolate);
    if (!stand.IsEmpty() && now[place]->StrictEquals(stand)) {
      Restore(script_state, place);
      fresh[place] = false;
    }
    stands_[place].Reset();
  }
  auto* way = MakeGarbageCollected<Way>();
  way->id = id;
  for (Place place : {kMake, kUse, kOwnMake, kOwnUse}) {
    if (fresh[place] && all_.size() < kMostWays &&
        Restore(script_state, place)) {
      way->does[place % 2].Reset(isolate, now[place]);
    }
  }
  const bool any = !way->does[0].IsEmpty() || !way->does[1].IsEmpty();
  if (any) {
    if (fresh[kReady] && Restore(script_state, kReady)) {
      ready_ = true;
    }
    for (const auto& one : all_) {
      if (one->id == id) {
        for (int kind : {0, 1}) {
          if (!way->does[kind].IsEmpty()) {
            one->does[kind].Reset(isolate, way->does[kind].Get(isolate));
          }
        }
        way = nullptr;
        break;
      }
    }
    if (way) {
      all_.push_back(way);
    }
    Tell();
  }
  for (auto& one : before_) {
    one.Reset();
  }
}

void Ways::Tell() {
  LocalFrame* frame = GetSupplementable()->GetFrame();
  if (!frame) {
    return;
  }
  std::vector<std::string> make;
  std::vector<std::string> use;
  for (const auto& one : all_) {
    if (!one->does[0].IsEmpty()) {
      make.push_back(one->id);
    }
    if (!one->does[1].IsEmpty()) {
      use.push_back(one->id);
    }
  }
  g_ways->here(WebLocalFrameImpl::FromFrame(frame), make, use);
}

bool Ways::Has(bool make) const {
  for (const auto& one : all_) {
    if (!one->does[make ? 0 : 1].IsEmpty()) {
      return true;
    }
  }
  return false;
}

bool Ways::Offers(const CredentialCreationOptions* options) const {
  if (busy_ || !tries_.empty() || !options->hasPublicKey() || !Has(true)) {
    return false;
  }
  if (options->publicKey()->hasAuthenticatorSelection()) {
    const auto* selection = options->publicKey()->authenticatorSelection();
    if (selection->hasAuthenticatorAttachment() &&
        selection->authenticatorAttachment() == "cross-platform") {
      return false;
    }
  }
  return true;
}

bool Ways::Offers(const CredentialRequestOptions* options) const {
  return !busy_ && tries_.empty() && options->hasPublicKey() && Has(false) &&
         !(options->hasMediation() &&
           options->mediation() ==
               V8CredentialMediationRequirement::Enum::kConditional);
}

ScriptPromise<IDLNullable<Credential>> Ways::Ask(ScriptState* script_state,
                                                 Wish* call,
                                                 bool look) {
  ScriptPromise<IDLNullable<Credential>> own =
      call->make ? call->container->CreateOwn(script_state, call->make,
                                              ASSERT_NO_EXCEPTION)
                 : call->container->GetOwn(script_state, call->use,
                                           ASSERT_NO_EXCEPTION);
  if (own.IsEmpty()) {
    return own;
  }
  ScriptPromise<IDLNullable<Credential>> promise =
      ScriptPromise<IDLNullable<Credential>>::FromV8Promise(
          script_state->GetIsolate(),
          bindings::PromiseThen(script_state, own.V8Promise(),
                                MakeGarbageCollected<Fine>(this),
                                MakeGarbageCollected<Refused>(this, call)));
  if (look && call->use &&
      ExecutionContext::From(script_state)
          ->IsFeatureEnabled(network::mojom::PermissionsPolicyFeature::
                                 kPublicKeyCredentialsGet)) {
    Look(script_state, call);
  }
  return promise;
}

void Ways::Look(ScriptState* script_state, Wish* call) {
  WebLocalFrame* frame = FrameOf(script_state);
  if (!frame) {
    return;
  }
  v8::Isolate* isolate = script_state->GetIsolate();
  g_inserted = &Seen;
  g_ways->look(frame);
  const HeapVector<Member<Way>> all = all_;
  for (const auto& way : all) {
    if (!way->does[1].IsEmpty()) {
      tries_.push_back(MakeGarbageCollected<Try>(way->id));
    }
  }
  const HeapVector<Member<Try>> tries = tries_;
  wtf_size_t at = 0;
  for (const auto& way : all) {
    v8::Local<v8::Value> does = way->does[1].Get(isolate);
    if (does.IsEmpty()) {
      continue;
    }
    Try* one = tries[at++];
    v8::TryCatch caught(isolate);
    v8::Local<v8::Value> result;
    if (!Run(script_state, call, does.As<v8::Function>()).ToLocal(&result)) {
      if (!script_state->ContextIsValid()) {
        return;
      }
      Answered(
          script_state, call, one, false,
          ScriptValue(isolate, caught.HasCaught()
                                   ? caught.Exception()
                                   : v8::Undefined(isolate).As<v8::Value>()));
      continue;
    }
    if (!script_state->ContextIsValid()) {
      return;
    }
    bindings::PromiseThen(script_state,
                          bindings::PromiseResolve(script_state, result),
                          MakeGarbageCollected<Tried>(this, call, one, true),
                          MakeGarbageCollected<Tried>(this, call, one, false));
  }
}

v8::MaybeLocal<v8::Value> Ways::Run(ScriptState* script_state,
                                    Wish* call,
                                    v8::Local<v8::Function> does) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Value> arguments[] = {call->raw.Get(isolate)};
  return V8ScriptRunner::CallFunction(
      does, ExecutionContext::From(script_state),
      Holder(script_state, kOwnMake), 1, arguments, isolate);
}

Ways::Try* Ways::Trying(const std::string& id) const {
  for (const auto& one : tries_) {
    if (one->id == id) {
      return one.Get();
    }
  }
  return nullptr;
}

void Ways::Tell(ScriptState* script_state, Try* one, bool has) {
  if (one->none || one->resolver) {
    return;
  }
  one->none = !has;
  if (WebLocalFrame* frame = FrameOf(script_state)) {
    g_ways->told(frame, one->id, has);
  }
}

void Ways::Answered(ScriptState* script_state,
                    Wish* call,
                    Try* one,
                    bool good,
                    ScriptValue value) {
  if (one->resolver) {
    End(script_state, call, one->resolver, one->turn, good, value);
    return;
  }
  if (!tries_.Contains(one)) {
    return;
  }
  one->settled = true;
  one->good = good;
  one->value.Reset(script_state->GetIsolate(), value.V8Value());
  Tell(script_state, one, good && value.V8Value()->IsObject());
}

void Ways::Drop(ScriptState* script_state, Try* except) {
  if (tries_.empty()) {
    return;
  }
  const HeapVector<Member<Try>> tries = std::exchange(tries_, {});
  if (!except) {
    if (WebLocalFrame* frame = FrameOf(script_state)) {
      g_ways->drop(frame);
    }
  }
  for (const auto& one : tries) {
    for (const auto& element : one->held) {
      if (one == except) {
        element->RemoveInlineStyleProperty(CSSPropertyID::kDisplay);
      } else {
        element->remove(IGNORE_EXCEPTION);
      }
    }
  }
}

void Ways::Inserted(ContainerNode& parent, Node& node) {
  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();
  auto* element = DynamicTo<HTMLElement>(node);
  Document& document = parent.GetDocument();
  if (tries_.empty() || !element || !isolate || !isolate->InContext() ||
      (&parent != document.body() && &parent != document.documentElement())) {
    return;
  }
  const DOMWrapperWorld& world = DOMWrapperWorld::Current(isolate);
  Try* one = world.IsIsolatedWorld()
                 ? Trying(world.NonMainWorldStableId().Utf8())
                 : nullptr;
  ScriptState* script_state =
      one && !one->none ? ToScriptStateForMainWorld(document.GetFrame())
                        : nullptr;
  if (script_state) {
    element->SetInlineStyleProperty(CSSPropertyID::kDisplay, CSSValueID::kNone,
                                    true);
    one->held.push_back(element);
    Tell(script_state, one, true);
  }
}

v8::Local<v8::Value> Ways::StandIn(ScriptState* script_state,
                                   const std::string& id,
                                   bool make,
                                   v8::Local<v8::Value> options) {
  v8::Isolate* isolate = script_state->GetIsolate();
  Try* one = make ? nullptr : Trying(id);
  if (one && !one->settled && !one->aside) {
    one->aside =
        MakeGarbageCollected<ScriptPromiseResolver<IDLAny>>(script_state);
    one->aside->SuppressDetachCheck();
    Tell(script_state, one, false);
    return one->aside->Promise().V8Promise();
  }
  v8::TryCatch caught(isolate);
  ExceptionState exception_state(isolate);
  auto* container = static_cast<AuthenticationCredentialsContainer*>(
      AuthenticationCredentialsContainer::credentials(
          *GetSupplementable()->navigator()));
  ScriptPromise<IDLNullable<Credential>> own;
  if (make) {
    const auto* wish =
        NativeValueTraits<CredentialCreationOptions>::NativeValue(
            isolate, options, exception_state);
    if (!caught.HasCaught()) {
      own = container->CreateOwn(script_state, wish, exception_state);
    }
  } else {
    const auto* wish = NativeValueTraits<CredentialRequestOptions>::NativeValue(
        isolate, options, exception_state);
    if (!caught.HasCaught()) {
      own = container->GetOwn(script_state, wish, exception_state);
    }
  }
  if (caught.HasCaught()) {
    return bindings::PromiseReject(script_state, caught.Exception());
  }
  return own.V8Promise();
}

ScriptValue Ways::Next(ScriptState* script_state,
                       Wish* call,
                       ScriptValue reason) {
  WebLocalFrame* frame = FrameOf(script_state);
  auto* resolver =
      MakeGarbageCollected<ScriptPromiseResolver<IDLAny>>(script_state);
  ScriptPromise<IDLAny> promise = resolver->Promise();
  if (!frame || (!tries_.empty() && busy_)) {
    resolver->Reject(reason);
    return ScriptValue(script_state->GetIsolate(), promise.V8Promise());
  }
  const auto* signal = call->make ? call->make->getSignalOr(nullptr)
                                  : call->use->getSignalOr(nullptr);
  if (!frame || busy_ || (signal && signal->aborted())) {
    Drop(script_state, nullptr);
    resolver->Reject(reason);
  } else {
    g_ways->picked(
        frame, base::BindOnce(
                   [](Ways* ways, ScriptState* script_state, Wish* call,
                      ScriptPromiseResolver<IDLAny>* resolver,
                      ScriptValue reason, const std::string& id) {
                     if (script_state->ContextIsValid()) {
                       ScriptState::Scope scope(script_state);
                       ways->Picked(script_state, call, resolver, reason, id);
                     }
                   },
                   WrapPersistent(this), WrapPersistent(script_state),
                   WrapPersistent(call), WrapPersistent(resolver), reason));
  }
  return ScriptValue(script_state->GetIsolate(), promise.V8Promise());
}

void Ways::Picked(ScriptState* script_state,
                  Wish* call,
                  ScriptPromiseResolver<IDLAny>* resolver,
                  ScriptValue reason,
                  const std::string& id) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Value> does;
  for (const auto& one : all_) {
    if (!id.empty() && one->id == id) {
      does = one->does[call->make ? 0 : 1].Get(isolate);
    }
  }
  if (does.IsEmpty() || !does->IsFunction()) {
    Drop(script_state, nullptr);
    resolver->Reject(reason);
    return;
  }
  busy_ = true;
  const uint64_t turn = ++turn_;
  if (Try* one = Trying(id)) {
    one->resolver = resolver;
    one->turn = turn;
    Drop(script_state, one);
    if (one->settled) {
      End(script_state, call, resolver, turn, one->good,
          ScriptValue(isolate, one->value.Get(isolate)));
    } else {
      Wait(script_state, call, resolver, turn);
    }
    return;
  }
  Drop(script_state, nullptr);
  v8::TryCatch caught(isolate);
  v8::Local<v8::Value> result;
  const bool good =
      Run(script_state, call, does.As<v8::Function>()).ToLocal(&result);
  if (!script_state->ContextIsValid()) {
    return;
  }
  if (!good) {
    End(script_state, call, resolver, turn, false,
        ScriptValue(isolate, caught.HasCaught()
                                 ? caught.Exception()
                                 : v8::Undefined(isolate).As<v8::Value>()));
    return;
  }
  bindings::PromiseThen(
      script_state, bindings::PromiseResolve(script_state, result),
      MakeGarbageCollected<Settled>(this, call, resolver, turn, true),
      MakeGarbageCollected<Settled>(this, call, resolver, turn, false));
  Wait(script_state, call, resolver, turn);
}

void Ways::Wait(ScriptState* script_state,
                Wish* call,
                ScriptPromiseResolver<IDLAny>* resolver,
                uint64_t turn) {
  ExecutionContext::From(script_state)
      ->GetTaskRunner(TaskType::kMiscPlatformAPI)
      ->PostDelayedTask(
          FROM_HERE,
          BindOnce(
              [](Ways* ways, ScriptState* script_state, Wish* call,
                 ScriptPromiseResolver<IDLAny>* resolver, uint64_t turn) {
                if (script_state->ContextIsValid()) {
                  ScriptState::Scope scope(script_state);
                  ways->Late(script_state, call, resolver, turn);
                }
              },
              WrapPersistent(this), WrapPersistent(script_state),
              WrapPersistent(call), WrapPersistent(resolver), turn),
          kLongest);
}

void Ways::End(ScriptState* script_state,
               Wish* call,
               ScriptPromiseResolver<IDLAny>* resolver,
               uint64_t turn,
               bool good,
               ScriptValue value) {
  if (turn != turn_ || !busy_) {
    return;
  }
  ++turn_;
  auto finish = [](Ways* ways, ScriptState* script_state,
                   ScriptPromiseResolver<IDLAny>* resolver, bool good,
                   ScriptValue value) {
    ways->busy_ = false;
    if (!script_state->ContextIsValid()) {
      return;
    }
    ScriptState::Scope scope(script_state);
    if (good) {
      resolver->Resolve(value);
    } else {
      resolver->Reject(value);
    }
  };
  if (WebLocalFrame* frame = FrameOf(script_state)) {
    g_ways->over(
        frame, false,
        good ? PasskeyOf(script_state, value.V8Value()) : std::string(),
        base::BindOnce(finish, WrapPersistent(this),
                       WrapPersistent(script_state), WrapPersistent(resolver),
                       good, value));
  }
}

void Ways::Late(ScriptState* script_state,
                Wish* call,
                ScriptPromiseResolver<IDLAny>* resolver,
                uint64_t turn) {
  if (turn != turn_ || !busy_) {
    return;
  }
  ++turn_;
  if (WebLocalFrame* frame = FrameOf(script_state)) {
    g_ways->over(frame, true, std::string(),
                 base::BindOnce(
                     [](Ways* ways, ScriptState* script_state, Wish* call,
                        ScriptPromiseResolver<IDLAny>* resolver) {
                       ways->busy_ = false;
                       if (!script_state->ContextIsValid()) {
                         return;
                       }
                       ScriptState::Scope scope(script_state);
                       resolver->Resolve(ScriptValue(
                           script_state->GetIsolate(),
                           ways->Ask(script_state, call, false).V8Promise()));
                     },
                     WrapPersistent(this), WrapPersistent(script_state),
                     WrapPersistent(call), WrapPersistent(resolver)));
  }
}

ScriptPromise<IDLNullable<Credential>> AuthenticationCredentialsContainer::get(
    ScriptState* script_state,
    const ScriptValue& raw,
    ExceptionState& exception_state) {
  const auto* options =
      NativeValueTraits<CredentialRequestOptions>::NativeValue(
          script_state->GetIsolate(), raw.V8Value(), exception_state);
  if (exception_state.HadException()) {
    return {};
  }
  Ways* ways = Ways::From(script_state);
  return ways && ways->Offers(options)
             ? ways->Ask(script_state,
                         MakeGarbageCollected<Ways::Wish>(
                             this, nullptr, options, script_state, raw),
                         true)
             : GetOwn(script_state, options, exception_state);
}

ScriptPromise<IDLNullable<Credential>>
AuthenticationCredentialsContainer::create(ScriptState* script_state,
                                           const ScriptValue& raw,
                                           ExceptionState& exception_state) {
  const auto* options =
      NativeValueTraits<CredentialCreationOptions>::NativeValue(
          script_state->GetIsolate(), raw.V8Value(), exception_state);
  if (exception_state.HadException()) {
    return {};
  }
  Ways* ways = Ways::From(script_state);
  return ways && ways->Offers(options)
             ? ways->Ask(script_state,
                         MakeGarbageCollected<Ways::Wish>(
                             this, options, nullptr, script_state, raw),
                         true)
             : CreateOwn(script_state, options, exception_state);
}

void WaysBefore(WebLocalFrame* frame, const std::string& id) {
  v8::HandleScope handles(frame->GetAgentGroupScheduler()->Isolate());
  if (ScriptState* script_state = g_ways ? StateOf(frame) : nullptr) {
    ScriptState::Scope scope(script_state);
    Ways::Make(*To<LocalDOMWindow>(ExecutionContext::From(script_state)))
        .Before(script_state, id);
  }
}

void WaysAfter(WebLocalFrame* frame, const std::string& id) {
  v8::HandleScope handles(frame->GetAgentGroupScheduler()->Isolate());
  if (ScriptState* script_state = g_ways ? StateOf(frame) : nullptr) {
    ScriptState::Scope scope(script_state);
    Ways::Make(*To<LocalDOMWindow>(ExecutionContext::From(script_state)))
        .After(script_state, id);
  }
}

}
