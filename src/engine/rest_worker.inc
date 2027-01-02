struct WorkerNext {
  std::string_view bytes;
  std::atomic<int> state{0};
};
WorkerNext& NextWorker() {
  static WorkerNext next;
  return next;
}

bool IsWorkerReady() {
  return NextWorker().state == 3;
}
void SetNextWorker(int n) {
  auto& next = NextWorker();
  next.bytes = n + 1 < static_cast<int>(Given().size()) ? Given()[n + 1]
                                                        : std::string_view();
  next.state = next.bytes.empty() ? 0 : 1;
}

void KeepInside(WorkerThread* thread, WorkerKept* kept) {
  auto& strange = kept->strange;
  v8::Isolate* isolate = thread->GetIsolate();
  auto* mine = V8PerIsolateData::From(isolate);
  v8::Sweep(isolate);
  Keeping keeping;
  base::Pickle out;
  {
    v8::HandleScope scope(isolate);
    auto* global = To<WorkerGlobalScope>(thread->GlobalScope());
    ScriptState* state = global->ScriptController()->GetScriptState();
    ScriptState::Scope inside(state);
    v8::Local<v8::Context> context = state->GetContext();
    std::vector<v8::Local<v8::Data>> kept_plans, values, plates, wrappers;
    out.WriteString(global->Url().GetString().Utf8());
    out.WriteInt(0);
    auto& plans = mine->*Get(OtherPlans());
    KeepDirect(isolate, out);
    out.WriteInt(plans.size());
    for (const auto& one : plans) {
      out.WriteInt64(Away(one.key));
      kept_plans.push_back(one.value.Get(isolate));
      out.WriteBool(kept_plans.back()->IsFunctionTemplate());
    }
    auto& names = (*(mine->*Get(Names()))).*Get(NameMap());
    out.WriteInt(names.size());
    for (const auto& one : names) {
      out.WriteInt64(Away(one.key));
      kept_plans.push_back(one.value.Get(isolate));
    }
    out.WriteInt(1);
    out.WriteInt(0);
    values.push_back(context);
    auto& makers = state->PerContextData()->*Get(Constructors());
    out.WriteInt(makers.size());
    for (const auto& one : makers) {
      out.WriteInt64(Away(one.key));
      values.push_back(one.value.Get(isolate));
    }
    for (const auto& one : state->PerContextData()->*Get(Plates()))
      plates.push_back(one.value.Get(isolate));
    Performance* performance =
        WorkerGlobalScopePerformance::performance(*global);
    auto* rules = GlobalTrustedTypes::trustedTypes(state, *global);
    keeping
        .ids[static_cast<ScriptWrappable*>(static_cast<EventTarget*>(global))] =
        kWindow;
    keeping.ids[static_cast<ScriptWrappable*>(global->location())] = kSingle;
    keeping.ids[static_cast<ScriptWrappable*>(global->navigator())] =
        kSingle + 1;
    keeping.ids[static_cast<ScriptWrappable*>(
        static_cast<EventTarget*>(performance))] = kSingle + 4;
    keeping.ids[rules] = kSingle + 8;
    std::vector<v8::Local<v8::Object>> alive;
    std::vector<std::pair<std::string, v8::Local<v8::Object>>> formats;
    v8::Alive(isolate, &alive, &strange.count, &formats);
    const auto held = v8::HeldBesides(isolate, {});
    Realm realm{nullptr, state, {}, {}};
    for (auto one : alive) {
      const WrapperTypeInfo* kind = ToWrapperTypeInfo(one);
      if (!kind || one->IsArrayBuffer() || one->IsArrayBufferView() ||
          std::string_view(kind->interface_name) == "ScriptFunctionHolder")
        continue;
      ScriptWrappable* native = ToAnyScriptWrappable(isolate, one);
      if (!native)
        continue;
      wrappers.push_back(one);
      values.push_back(one);
      if (!keeping.ids.contains(native)) {
        keeping.ids[native] = kMade + realm.made.size();
        realm.made.push_back(native);
      }
      if (std::string_view name = kind->interface_name;
          name == "XMLHttpRequest" || name == "XMLHttpRequestUpload" ||
          name == "WebSocket")
        strange.Add();
      else if (name == "MessagePort")
        if (const auto& pipe =
                static_cast<MessagePort*>(static_cast<EventTarget*>(native))
                    ->*Get(PortPipe());
            pipe && pipe->is_valid() &&
            pipe->handle().QuerySignalsState().readable())
          strange.Add();
    }

    std::vector<const void*> stores, every;
    v8::Alike(isolate, MakeGarbageCollected<EventTargetData>(), &stores);
    v8::HavingAt(
        isolate, stores,
        reinterpret_cast<const char*>(
            &(static_cast<EventTarget*>(global)->*Get(EarsOf()))) -
            static_cast<const char*>(v8::Whole(static_cast<ScriptWrappable*>(
                static_cast<EventTarget*>(global)))),
        &every);
    for (const void* at : every) {
      auto* native =
          const_cast<ScriptWrappable*>(static_cast<const ScriptWrappable*>(at));
      if (!keeping.ids.contains(native)) {
        keeping.ids[native] = kMade + realm.made.size();
        realm.made.push_back(native);
      }
    }
    g_keeping = &keeping;
    auto ask = [&](const char* what, v8::LocalVector<v8::Value>& list) {
      v8::MicrotasksScope quiet(context,
                                v8::MicrotasksScope::kDoNotRunMicrotasks);
      v8::TryCatch caught(isolate);
      v8::Local<v8::Object> table = Table(state, 0);
      v8::Local<v8::Value> with[] = {v8::Array::New(isolate, list.data(),
                                                    list.size())},
                           said, call;
      if (table.IsEmpty() ||
          !table->Get(context, V8AtomicString(isolate, what)).ToLocal(&call) ||
          !call.As<v8::Function>()
               ->Call(context, table, 1, with)
               .ToLocal(&said)) {
        strange.Add();
        return String("[]");
      }
      return ToCoreString(isolate, said.As<v8::String>());
    };
    v8::LocalVector<v8::Value> list(isolate), shapes(isolate);
    for (auto* one : realm.made) {
      v8::Local<v8::Value> pair[] = {
          V8AtomicString(isolate, ToWrapperTypeInfo(one)->interface_name),
          one->ToV8(state)};
      list.push_back(v8::Array::New(isolate, pair, 2));
    }
    for (auto& [name, one] : formats) {
      v8::Local<v8::Value> pair[] = {V8String(isolate, String::FromUtf8(name)),
                                     one};
      shapes.push_back(v8::Array::New(isolate, pair, 2));
    }
    const String text = realm.made.empty() ? String("[]") : ask("keep", list),
                 shape =
                     formats.empty() ? String("[]") : ask("formats", shapes);
    g_keeping = nullptr;
    if (!realm.made.empty()) {
      auto parsed = v8::JSON::Parse(context, V8String(isolate, text))
                        .ToLocalChecked()
                        .As<v8::Array>();
      for (uint32_t n = 0; n < realm.made.size(); ++n)
        if (parsed->Get(context, n).ToLocalChecked()->IsNull())
          strange.Add();
    }
    Put(out, text);
    Put(out, shape);
    out.WriteInt(values.size());
    out.WriteInt(formats.size());
    for (auto& [name, one] : formats)
      values.push_back(one);
    base::Pickle ears;
    int heard = 0;
    auto listen = [&](EventTarget* target, int id) {
      EventTargetData* data = target->GetEventTargetData();
      if (data)
        for (const AtomicString& type : data->event_listener_map.EventTypes())
          for (const auto& one : *data->event_listener_map.Find(type)) {
            auto* listener = DynamicTo<JSEventListener>(one->Callback());
            auto* handler = DynamicTo<JSEventHandler>(one->Callback());
            if (!listener && !handler)
              continue;
            ears.WriteInt(id);
            Put(ears, type);
            ears.WriteInt(listener ? 0 : 1);
            ears.WriteInt((one->Capture() ? 1 : 0) | (one->Passive() ? 2 : 0) |
                          (one->Once() ? 4 : 0) |
                          (one->PassiveSpecified() ? 8 : 0));
            ears.WriteInt(values.size());
            values.push_back(listener ? listener->GetListenerObject(*target)
                                      : handler->GetListenerObject(*target));
            ++heard;
          }
    };
    listen(global, kWindow);
    for (size_t n = 0; n < realm.made.size(); ++n)
      if (IsKind(realm.made[n], V8EventTarget::GetWrapperTypeInfo()))
        listen(static_cast<EventTarget*>(realm.made[n]), kMade + n);
    LateOut late{keeping, {}, values, {}};
    late.out.WriteDouble(
        (base::TimeTicks::Now() - performance->*Get(TimeZero()))
            .InMicrosecondsF());
    KeepRules(rules, realm.made, late);
    KeepTimers(global, late.out, values);
    if (auto* modulator = Modulator::From(state);
        modulator && !(static_cast<ModuleRecordResolverImpl*>(
                           modulator->GetModuleRecordResolver())
                           ->*Get(ModuleAll()))
                          .empty())
      strange.Add();
    std::vector<std::pair<v8::Local<v8::Function>, v8::Local<v8::Value>>>
        loaded;
    v8::Loaded(isolate, &loaded);
    {
      std::vector<v8::Local<v8::Data>> calls;
      for (auto& one : loaded)
        calls.push_back(one.first);
      for (bool met : v8::Reach(isolate, values, calls))
        if (met)
          strange.Add();
    }
    {
      std::vector<std::pair<v8::Local<v8::Promise>, v8::Local<v8::Function>>>
          waits;
      v8::Waits(isolate, &waits);
      if (!waits.empty())
        strange.Add();
    }
    std::vector<int> dropped;
    std::vector<v8::Local<v8::Data>> known = values;
    known.insert(known.end(), plates.begin(), plates.end());
    for (auto& one : Awaited(isolate, state)) {
      known.push_back(one.promise);
      if (one.name.empty())
        continue;
      if (one.name == "WorkerGlobalScope.fetch") {
        dropped.push_back(values.size());
        values.push_back(one.promise);
      } else
        strange.Add();
    }
    for (auto one : v8::Without(held, known)) {
      if (v8::OfScript(one) ||
          (one->IsValue() && !one.As<v8::Value>()->IsObject()))
        continue;
      if (one->IsValue()) {
        auto o = one.As<v8::Object>();
        if (o->IsArrayBuffer() || o->IsArrayBufferView() ||
            (o->IsPromise() &&
             o.As<v8::Promise>()->State() != v8::Promise::kPending) ||
            (o->IsNativeError() && !dropped.empty()))
          continue;
        if (o->IsApiWrapper()) {
          const WrapperTypeInfo* kind = ToWrapperTypeInfo(o);
          if (!kind ||
              std::string_view(kind->interface_name) == "ScriptFunctionHolder")
            continue;
        }
      }
      strange.Add();
    }
    if (!AddressesHere().empty())
      strange.Add();
    if (HasLocks(global->navigator()))
      strange.Add();
    if (v8::Cleaning(isolate))
      strange.Add();
    out.WriteInt(values.size());
    out.WriteInt(heard);
    out.WriteBytes(ears.payload_bytes());
    out.WriteBytes(late.out.payload_bytes());
    out.WriteInt(dropped.size());
    for (int at : dropped)
      out.WriteInt(at);
    if (!strange.empty()) {
      kept->done.Signal();
      return;
    }
    for (auto& [name, one] : formats)
      v8::Hollow(one);
    for (auto& [call, data] : loaded)
      v8::Load(call, v8::Local<v8::Value>());
    std::vector<v8::Global<v8::Context>> worlds;
    worlds.emplace_back(isolate, context);
    v8::StartupData blob = v8::WriteMemory(
        isolate, worlds, kept_plans, {values}, {{}, {KeepField, &keeping}},
        {{}, {KeepData, &keeping}},
        {v8::SerializeAPIWrapperCallback(),
         v8::SerializeAPIWrapperCallback(KeepWrapper, &keeping)},
        7);
    if (v8::LeftBehind())
      keeping.strange.Add();
    strange = keeping.strange;
    kept->bytes = Part(out, blob);
  }
  kept->done.Signal();
  base::PlatformThread::Sleep(base::Seconds(600));
}
}

void TakeWorker() {
  auto& next = NextWorker();
  int waiting = 1;
  if (!next.state.compare_exchange_strong(waiting, 2))
    return;
  auto* own = new Opened(ReadSaved(next.bytes));
  t_saved = own;
}

v8::Local<v8::Context> OpenWorkerContext(v8::Isolate* isolate,
                                         v8::MicrotaskQueue* queue,
                                         ScriptWrappable* scope) {
  auto& page = Saved();
  page.scope = scope;
  page.opening = 0;
  const WakingHere here;
  return v8::Context::FromSnapshot(
             isolate, 0, v8::DeserializeInternalFieldsCallback(), nullptr,
             v8::MaybeLocal<v8::Value>(), queue,
             v8::DeserializeContextDataCallback(),
             v8::DeserializeAPIWrapperCallback(OpenWrapper, nullptr))
      .ToLocalChecked();
}

void FinishWorker(WorkerGlobalScope* global) {
  auto& page = Saved();
  auto& in = page.in;
  v8::Isolate* isolate = global->GetIsolate();
  v8::HandleScope scope(isolate);
  ScriptState* state = global->ScriptController()->GetScriptState();
  ScriptState::Scope inside(state);
  std::vector<v8::Local<v8::Value>> values;
  for (auto& one : page.values) {
    v8::Local<v8::Data> data = one.Get(isolate);
    values.push_back(data->IsValue() ? data.As<v8::Value>()
                                     : v8::Undefined(isolate).As<v8::Value>());
  }
  for (size_t n = 0; n < page.built[0]->size(); ++n)
    if (ScriptWrappable* one = page.built[0]->at(n))
      Bind(isolate, kMade + n, one);
  if (page.formats_count) {
    v8::MicrotasksScope quiet(state->GetContext(),
                              v8::MicrotasksScope::kDoNotRunMicrotasks);
    v8::Local<v8::Object> table = Table(state, 0);
    v8::Local<v8::Value> with[] = {V8String(isolate, page.formats)}, made;
    if (table->Get(state->GetContext(), V8AtomicString(isolate, "reformat"))
            .ToLocalChecked()
            .As<v8::Function>()
            ->Call(state->GetContext(), table, 1, with)
            .ToLocal(&made))
      for (int n = 0; n < page.formats_count; ++n)
        if (auto one = made.As<v8::Array>()
                           ->Get(state->GetContext(), n)
                           .ToLocalChecked();
            one->IsObject())
          v8::Refill(values[page.formats_at + n].As<v8::Object>(),
                     one.As<v8::Object>());
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    String name;
    CHECK(Take(in, name));
    const int kind = TakeInt(in), how_ = TakeInt(in), at = TakeInt(in);
    EventTarget* target = id == kWindow
                              ? static_cast<EventTarget*>(global)
                              : static_cast<EventTarget*>(NativeOf(id));
    if (!target)
      continue;
    const AtomicString type(name);
    if (kind == 1) {
      target->SetAttributeEventListener(
          type, JSEventHandler::CreateOrNull(
                    values[at],
                    type == event_type_names::kError
                        ? JSEventHandler::HandlerType::kOnErrorEventHandler
                        : JSEventHandler::HandlerType::kEventHandler));
      continue;
    }
    AddEventListenerOptionsResolved how;
    how.SetCapture(how_ & 1);
    if (how_ & 8)
      how.SetPassive(how_ & 2);
    how.SetOnce(how_ & 4);
    target->addEventListener(
        type,
        JSEventListener::CreateOrNull(
            V8EventListener::Create(values[at].As<v8::Object>())),
        how);
  }
  double age;
  CHECK(in.ReadDouble(&age));
  WorkerGlobalScopePerformance::performance(*global)->*Get(TimeZero()) =
      base::TimeTicks::Now() - base::Microseconds(age);
  OpenRules(state, GlobalTrustedTypes::trustedTypes(state, *global), in,
            values);
  CHECK(OpenTimers(state, global, in, values));
  for (int n = TakeInt(in); n > 0; --n) {
    v8::MicrotasksScope after(state->GetContext(),
                              v8::MicrotasksScope::kRunMicrotasks);
    std::ignore = values[TakeInt(in)].As<v8::Promise::Resolver>()->Reject(
        state->GetContext(),
        v8::Exception::TypeError(V8String(isolate, "Failed to fetch")));
  }
  if (!page.waiting.empty())
    g_broken = true;

  page.finished = true;
  if (!Later().empty())
    global->GetTaskRunner(TaskType::kInternalDefault)
        ->PostTask(FROM_HERE, BindOnce(&Awake));
  NextWorker().state = 3;
}

void OpenWorkerRest(WorkerGlobalScope* global) {
  if (!t_saved || t_saved->done)
    return;
  auto& page = Saved();
  page.done = true;
  v8::Isolate* isolate = global->GetIsolate();
  v8::HandleScope scope(isolate);
  ScriptState* state = global->ScriptController()->GetScriptState();
  ScriptState::Scope inside(state);
  Bind(isolate, kSingle, global->location());
  Bind(isolate, kSingle + 1, global->navigator());
  Bind(isolate, kSingle + 4,
       static_cast<ScriptWrappable*>(static_cast<EventTarget*>(
           WorkerGlobalScopePerformance::performance(*global))));
  Bind(isolate, kSingle + 8, GlobalTrustedTypes::trustedTypes(state, *global));
  global->location()->*Get(WorkerPlace()) = KURL(String::FromUtf8(page.url));
  page.built.push_back(
      MakeGarbageCollected<GCedHeapVector<Member<ScriptWrappable>>>());
  auto& in = page.in;
  String text;
  CHECK(Take(in, text) && Take(in, page.formats));
  page.formats_at = TakeInt(in);
  page.formats_count = TakeInt(in);
  if (text == "[]") {
    CHECK_GE(TakeInt(in), 0);
    return FinishWorker(global);
  }
  CHECK_GE(TakeInt(in), 0);
  v8::Local<v8::Context> there = state->GetContext();
  v8::MicrotasksScope soon(there, v8::MicrotasksScope::kRunMicrotasks);
  v8::Local<v8::Object> table = Table(state, 0);
  v8::Local<v8::Value> with[] = {V8String(isolate, text)}, said;
  if (!table->Get(there, V8AtomicString(isolate, "open"))
           .ToLocalChecked()
           .As<v8::Function>()
           ->Call(there, table, 1, with)
           .ToLocal(&said))
    return;
  std::ignore = said.As<v8::Promise>()->Then(
      there,
      v8::Function::New(there, [](const v8::FunctionCallbackInfo<v8::Value>&
                                      info) {
        v8::Isolate* isolate = info.GetIsolate();
        auto there = isolate->GetCurrentContext();
        auto all = info[0].As<v8::Array>();
        for (uint32_t n = 0; n < all->Length(); ++n)
          Saved().built[0]->push_back(
              Behind(isolate, all->Get(there, n).ToLocalChecked()));
        auto* global = To<WorkerGlobalScope>(
            ExecutionContext::From(ScriptState::ForCurrentRealm(isolate)));
        global->GetTaskRunner(TaskType::kInternalDefault)
            ->PostTask(FROM_HERE,
                       BindOnce(&FinishWorker, WrapPersistent(global)));
      }).ToLocalChecked());
}
