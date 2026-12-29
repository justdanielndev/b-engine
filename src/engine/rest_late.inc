ROB(FrameCalls, ScriptedAnimationController, callback_collection_)
ROB(FrameList, FrameRequestCallbackCollection, frame_callbacks_)
ROB(FrameNext, FrameRequestCallbackCollection, next_callback_id_)
ROB(FrameCall, V8FrameCallback, callback_)
ROB(WatchList, MutationObserver, registrations_)
ROB(WatchHere, Node, MutationObserverRegistry)
ROB(WatchHow, MutationObserverRegistration, options_)
ROB(WatchFilter, MutationObserverRegistration, attribute_filter_)
ROB(SeeTracked,
    IntersectionObserverController,
    tracked_explicit_root_observers_)
ROB(SeeTracked2,
    IntersectionObserverController,
    tracked_implicit_root_observations_)
ROB(SeeDelegate, IntersectionObserver, delegate_)
ROB(SeeCall, V8IntersectionObserverDelegate, callback_)
ROB(SeeList, IntersectionObserver, observations_)
ROB(SeeRoot, IntersectionObserver, root_)
ROB(SeeLevels, IntersectionObserver, thresholds_)
ROB(SeeDelay, IntersectionObserver, delay_)
ROB(SeeMargin, IntersectionObserver, margin_)
ROB(SeeScrollMargin, IntersectionObserver, scroll_margin_)
ROB(SeenLevel, IntersectionObservation, last_threshold_index_)
ROB(SeenVisible, IntersectionObservation, last_is_visible_)
ROB(SizeAll, ResizeObserverController, observers_)
ROB(SizeCall, ResizeObserver, callback_)
ROB(SizeList, ResizeObserver, observations_)
ROB(SizeSeen, ResizeObservation, observation_size_)
ROB(TimeAll, Performance, observers_)
ROB(TimeCall, PerformanceObserver, callback_)
ROB(TimeWhat, PerformanceObserver, filter_options_)
ROB(TimeType, PerformanceObserver, type_)
ROB(TimeLeast, PerformanceObserver, duration_threshold_)
ROB(TimeOn, PerformanceObserver, is_registered_)
ROB(TimeZero, Performance, time_origin_)
ROB(TimeUnix, Performance, unix_at_zero_monotonic_)
ROB(TrustAll, TrustedTypePolicyFactory, policy_map_)
ROB(TrustHow, TrustedTypePolicy, policy_options_)
ROB(EventWhen, Event, platform_time_stamp_)
ROB(EventTo, Event, target_)
ROB(MessageSaid, MessageEvent, data_as_v8_value_)
ROB(MessageKind, MessageEvent, data_type_)
ROB(MessageNew, MessageEvent, is_data_dirty_)
ROB(LoadTimes, DocumentLoadTiming, document_load_timing_values_)
ROB(LoadZero, DocumentLoadTiming, reference_monotonic_time_)
ROB(LoadWall, DocumentLoadTiming, reference_wall_time_)
ROB(LoadKind, DocumentLoader, navigation_type_)
ROB(DocTimes, DocumentTiming, document_timing_values_)
ROB(ModuleAll, ModuleRecordResolverImpl, record_to_module_script_map_)
ROB(ModuleLong, JSModuleScript, source_text_length_)
ROB(StopWhy, AbortSignal, SetAbortReason)
ROB(ErrorSaid, ErrorEvent, error_)
ROB(StateSaid, PopStateEvent, state_)
ROB(ToldAll, ReportingContext, observers_)
ROB(ToldCall, ReportingObserver, callback_)
ROB(ToldHow, ReportingObserver, options_)
ROB(ToldOn, ReportingObserver, registered_)
ROB(TimedFiles, Performance, resource_timing_buffer_)
ROB(TimedShifts, Performance, layout_shift_buffer_)
ROB(TimedLargest, Performance, largest_contentful_paint_buffer_)
ROB(TimedLong, Performance, longtask_buffer_)
ROB(TimedSeen, Performance, visibility_state_buffer_)
ROB(TimedFrames, Performance, long_animation_frame_buffer_)
ROB(TimedOwn, Performance, user_timing_)
ROB(TimedPaint, Performance, first_paint_timing_)
ROB(TimedWords, Performance, first_contentful_paint_timing_)
ROB(TimedInsert, UserTiming, InsertPerformanceEntry)
ROB(TimedMarks, UserTiming, marks_map_)
ROB(TimedMeasures, UserTiming, measures_map_)
ROB(TimedMarkList, UserTiming, marks_buffer_)
ROB(TimedMeasureList, UserTiming, measures_buffer_)
ROB(MarkSaid, PerformanceMark, deserialized_detail_map_)
ROB(MeasureSaid, PerformanceMeasure, deserialized_detail_map_)
ROB(CustomSaid, CustomEvent, detail_)

bool IsKind(ScriptWrappable* one, const WrapperTypeInfo* what) {
  for (const WrapperTypeInfo* kind = ToWrapperTypeInfo(one); kind;
       kind = kind->parent_class)
    if (kind == what)
      return true;
  return false;
}

struct LateOut {
  Keeping& keeping;
  base::Pickle out;
  std::vector<v8::Local<v8::Data>>& values;
  std::set<const void*> solvers;
  void Value(v8::Local<v8::Data> one) {
    out.WriteInt(static_cast<int>(values.size()));
    values.push_back(one);
  }
  void Id(const void* one) {
    auto at = keeping.ids.find(one);
    out.WriteInt(at == keeping.ids.end() ? -1 : at->second);
  }
  bool Place(Node* one) {
    return keeping.ids.contains(static_cast<ScriptWrappable*>(one));
  }
};

#include "engine/rest_parts.inc"
#include "engine/rest_stream.inc"

void WriteLengths(base::Pickle& out, const Vector<Length>& all) {
  out.WriteInt(all.size());
  for (const Length& one : all) {
    out.WriteBool(one.IsPercent());
    out.WriteDouble(one.IsPercent() ? one.Percent()
                    : one.IsFixed() ? one.Pixels()
                                    : 0);
  }
}
Vector<Length> ReadLengths(base::PickleIterator& in) {
  Vector<Length> all;
  for (int n = TakeInt(in); n > 0; --n) {
    bool percent;
    double much;
    CHECK(in.ReadBool(&percent) && in.ReadDouble(&much));
    all.push_back(percent ? Length::Percent(much) : Length::Fixed(much));
  }
  return all;
}

void KeepRules(TrustedTypePolicyFactory* factory,
               const std::vector<ScriptWrappable*>& made,
               LateOut& to) {
  auto& out = to.out;

  std::vector<std::pair<TrustedTypePolicy*, bool>> rules;
  for (auto& one : factory->*Get(TrustAll()))
    rules.emplace_back(one.value, true);
  for (auto* one : made)
    if (IsKind(one, V8TrustedTypePolicy::GetWrapperTypeInfo()) &&
        std::ranges::find(rules, static_cast<TrustedTypePolicy*>(one),
                          &std::pair<TrustedTypePolicy*, bool>::first) ==
            rules.end())
      rules.emplace_back(static_cast<TrustedTypePolicy*>(one), false);
  out.WriteInt(rules.size());
  for (auto& [one, listed] : rules) {
    to.Id(one);
    Put(out, one->name());
    out.WriteBool(listed);
    auto* how = (one->*Get(TrustHow())).Get();
    const bool a = how && how->hasCreateHTML() && how->createHTML(),
               b = how && how->hasCreateScript() && how->createScript(),
               c = how && how->hasCreateScriptURL() && how->createScriptURL();
    out.WriteBool(a);
    if (a)
      to.Value(how->createHTML()->CallbackObject());
    out.WriteBool(b);
    if (b)
      to.Value(how->createScript()->CallbackObject());
    out.WriteBool(c);
    if (c)
      to.Value(how->createScriptURL()->CallbackObject());
  }
}

bool OfPage(IntersectionObserver* one, ScriptState* state) {
  static const void* const kind = *reinterpret_cast<const void* const*>(
      static_cast<IntersectionObserverDelegate*>(
          MakeGarbageCollected<V8IntersectionObserverDelegate>(nullptr,
                                                               state)));
  return *reinterpret_cast<const void* const*>(
             (one->*Get(SeeDelegate())).Get()) == kind;
}

std::vector<PerformanceEntryVector*> Timed(Performance* one) {
  return {&(one->*Get(TimedFiles())),   &(one->*Get(TimedShifts())),
          &(one->*Get(TimedLargest())), &(one->*Get(TimedLong())),
          &(one->*Get(TimedSeen())),    &(one->*Get(TimedFrames()))};
}

std::vector<base::TimeTicks*> Times(Document& document) {
  auto* a = const_cast<DocumentTimingValues*>(
      (const_cast<DocumentTiming&>(document.GetTiming()).*Get(DocTimes()))
          .Get());
  auto* b = const_cast<DocumentLoadTimingValues*>(
      (document.Loader()->GetTiming().*Get(LoadTimes())).Get());
  return {&a->dom_loading,
          &a->dom_interactive,
          &a->dom_content_loaded_event_start,
          &a->dom_content_loaded_event_end,
          &a->dom_complete,
          &b->unload_event_start,
          &b->unload_event_end,
          &b->redirect_start,
          &b->redirect_end,
          &b->fetch_start,
          &b->response_end,
          &b->load_event_start,
          &b->load_event_end,
          &b->activation_start,
          &b->critical_ch_restart};
}

ROB(WalkerAt, NodeIterator, reference_node_)
void PutWalker(NodeIterator* one, Node* node, bool before) {
  auto& at = one->*Get(WalkerAt());
  at.node = node;
  at.is_pointer_before_node = before;
}

ROB(PictureCalls, VideoFrameCallbackRequesterImpl, callback_collection_)
ROB(PictureList, VideoFrameRequestCallbackCollection, frame_callbacks_)
ROB(PictureNext, VideoFrameRequestCallbackCollection, next_callback_id_)
ROB(PictureCall,
    VideoFrameRequestCallbackCollection::V8VideoFrameCallback,
    callback_)
VideoFrameRequestCallbackCollection* PicturesOf(HTMLVideoElement* one) {
  auto* its =
      Supplement<HTMLVideoElement>::From<VideoFrameCallbackRequester>(one);
  return its ? (static_cast<VideoFrameCallbackRequesterImpl*>(its)
                    ->*Get(PictureCalls()))
                   .Get()
             : nullptr;
}

using MovePromise = ScriptPromiseProperty<Animation, DOMException>;
ROB(MoveDone, Animation, finished_promise_)
ROB(MoveReady, Animation, ready_promise_)
ROB(PromiseAll, MovePromise, promises_)
ROB(PromiseBy, MovePromise, resolvers_)
int PromiseAt(MovePromise* one, ScriptState* state) {
  auto& all = one->*Get(PromiseAll());
  for (unsigned n = 0; n < all.size(); ++n)
    if (all[n].second == state)
      return n;
  return -1;
}

ROB(PlaceOnce, Geolocation, one_shots_)
ROB(PlaceAlways, Geolocation, watchers_)
ROB(PlaceGood, GeoNotifierV8, success_callback_)
ROB(PlaceBad, GeoNotifierV8, error_callback_)
ROB(PlaceIds, GeolocationWatchers, id_to_notifier_map_)

void KeepPlaces(LocalDOMWindow* window, LateOut& to) {
  auto& out = to.out;
  auto* where = Supplement<Navigator>::From<Geolocation>(*window->navigator());
  std::vector<std::pair<int, GeoNotifier*>> all;
  if (where) {
    for (auto& one : *(where->*Get(PlaceOnce())))
      all.emplace_back(0, one.Get());
    for (auto& one : (where->*Get(PlaceAlways()))->*Get(PlaceIds()))
      all.emplace_back(one.key, one.value.Get());
  }
  out.WriteInt(all.size());
  if (all.empty())
    return;
  auto kind = [](GeoNotifier* one) {
    return *reinterpret_cast<const void* const*>(one);
  };
  static const void* const own = kind(MakeGarbageCollected<GeoNotifierV8>(
      where, PositionOptions::Create(), nullptr, nullptr));
  for (auto& [id, one] : all) {
    const bool page = kind(one) == own;
    out.WriteInt(page ? id : -1);
    if (!page) {
      to.keeping.strange.Add();
      continue;
    }
    auto* its = static_cast<GeoNotifierV8*>(one);
    to.Value((its->*Get(PlaceGood()))->CallbackObject());
    auto* bad = (its->*Get(PlaceBad())).Get();
    out.WriteBool(bad);
    if (bad)
      to.Value(bad->CallbackObject());
    out.WriteBool(one->Options()->enableHighAccuracy());
    out.WriteInt64(one->Options()->timeout());
    out.WriteInt64(one->Options()->maximumAge());
  }
}

void OpenPlaces(LocalDOMWindow* window,
                base::PickleIterator& in,
                const std::vector<v8::Local<v8::Value>>& values) {
  auto call = [&] { return values[TakeInt(in)].As<v8::Function>(); };
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    if (id < 0)
      continue;
    auto* good = V8PositionCallback::Create(call());
    V8PositionErrorCallback* bad = nullptr;
    bool has, exact;
    int64_t wait, old;
    CHECK(in.ReadBool(&has));
    if (has)
      bad = V8PositionErrorCallback::Create(call());
    CHECK(in.ReadBool(&exact) && in.ReadInt64(&wait) && in.ReadInt64(&old));
    auto* how = PositionOptions::Create();
    how->setEnableHighAccuracy(exact);
    how->setTimeout(wait);
    how->setMaximumAge(old);
    auto* where = Geolocation::geolocation(*window->navigator());
    if (!id) {
      where->getCurrentPositionForBindings(good, bad, how);
      continue;
    }
    const int now = where->watchPositionForBindings(good, bad, how);
    auto* list = (where->*Get(PlaceAlways())).Get();
    if (GeoNotifier* one = list->Find(now)) {
      list->Remove(now);
      list->Add(id, one);
    }
  }
}

void KeepLate(const Realm& realm,
              const std::vector<Node*>& nodes,
              LateOut& to) {
  LocalDOMWindow* window = realm.window;
  const auto& made = realm.made;
  v8::Isolate* isolate = window->GetIsolate();
  Document& document = *window->document();
  auto& out = to.out;
  ScriptState* state = ToScriptStateForMainWorld(window->GetFrame());

  Performance* performance = DOMWindowPerformance::performance(*window);
  out.WriteDouble((base::TimeTicks::Now() - performance->*Get(TimeZero()))
                      .InMicrosecondsF());

  auto& loading = document.Loader()->GetTiming();
  for (base::TimeTicks* one : Times(document))
    out.WriteInt64(one->since_origin().InMicroseconds());
  out.WriteInt64((loading.*Get(LoadZero())).since_origin().InMicroseconds());
  out.WriteInt64((loading.*Get(LoadWall())).InMicroseconds());
  out.WriteInt(
      static_cast<int>(window->document()->Loader()->GetNavigationType()));

  std::vector<const ModuleScript*> modules;
  if (auto* modulator = Modulator::From(state))
    for (auto& one : static_cast<ModuleRecordResolverImpl*>(
                         modulator->GetModuleRecordResolver())
                             ->*Get(ModuleAll()))
      modules.push_back(one.value.Get());
  out.WriteInt(modules.size());
  for (const auto* one : modules) {
    v8::Local<v8::Module> record = one->V8Module();
    if (record.IsEmpty() || !record->IsSourceTextModule() ||
        one->HasErrorToRethrow() ||
        (record->GetStatus() != v8::Module::kEvaluated &&
         record->GetStatus() != v8::Module::kInstantiated)) {
      to.keeping.strange.Soon();
    }
    Put(out, one->SourceUrl().GetString());
    Put(out, one->BaseUrl().GetString());
    out.WriteBool(one->SourceUrl().IsValid() &&
                  Modulator::From(state)->GetFetchedModuleScript(
                      one->SourceUrl(), ModuleType::kJavaScriptOrWasm) == one);
    out.WriteInt(static_cast<const JSModuleScript*>(one)->*Get(ModuleLong()));
    out.WriteInt(one->StartPosition().line_.ZeroBasedInt());
    out.WriteInt(one->StartPosition().column_.ZeroBasedInt());
    Put(out, one->FetchOptions().Nonce());
    to.Value(record);

    v8::Local<v8::Value> meta = v8::MetaOf(record), call;
    ScriptWrappable* native = nullptr;
    if (!meta.IsEmpty() &&
        meta.As<v8::Object>()
            ->Get(state->GetContext(), V8AtomicString(isolate, "resolve"))
            .ToLocal(&call) &&
        call->IsFunction())
      if (auto data = v8::DataOf(call.As<v8::Function>());
          !data.IsEmpty() && data.As<v8::Object>()->IsApiWrapper())
        native = ToAnyScriptWrappable(isolate, data.As<v8::Object>());
    static int metas = 0;
    out.WriteInt(native ? ++metas : 0);
    if (native)
      to.keeping.ids[native] = kMeta + metas;
  }

  auto ids = [&](const auto& all) {
    std::vector<int> found;
    for (auto& one : all)
      if (auto at = to.keeping.ids.find(static_cast<ScriptWrappable*>(
              static_cast<PerformanceEntry*>(one)));
          at != to.keeping.ids.end())
        found.push_back(at->second);
    out.WriteInt(found.size());
    for (int id : found)
      out.WriteInt(id);
  };
  for (auto* all : Timed(performance))
    ids(*all);
  ids((performance->*Get(TimedOwn()))->GetMarks());
  ids((performance->*Get(TimedOwn()))->GetMeasures());
  to.Id(static_cast<ScriptWrappable*>((performance->*Get(TimedPaint())).Get()));
  to.Id(static_cast<ScriptWrappable*>((performance->*Get(TimedWords())).Get()));

  auto pages = [&](v8::Local<v8::Object> call) {
    v8::Local<v8::Context> its;
    if (call.IsEmpty() || !call->GetCreationContext(isolate).ToLocal(&its))
      return true;
    ScriptState* of = ScriptState::MaybeFrom(isolate, its);
    return !of || of->World().IsMainWorld();
  };

  auto& frames = document.GetScriptedAnimationController().*Get(FrameCalls());
  out.WriteInt(frames.*Get(FrameNext()));
  std::vector<V8FrameCallback*> calls;
  for (auto& one : frames.*Get(FrameList()))
    if (!one->IsCancelled())
      if (auto* call = static_cast<V8FrameCallback*>(one.Get());
          pages((call->*Get(FrameCall()))->CallbackObject()))
        calls.push_back(call);
  out.WriteInt(calls.size());
  for (auto* one : calls) {
    out.WriteInt(one->Id());
    out.WriteBool(one->GetUseLegacyTimeBase());
    to.Value((one->*Get(FrameCall()))->CallbackObject());
  }
  std::vector<std::pair<int, v8::Local<v8::Object>>> tasks;
  out.WriteInt(KeepIdle(window, tasks));
  std::erase_if(tasks, [&](const auto& one) { return !pages(one.second); });
  std::ranges::sort(tasks, {}, &std::pair<int, v8::Local<v8::Object>>::first);
  out.WriteInt(tasks.size());
  for (auto& [id, call] : tasks) {
    out.WriteInt(id);
    to.Value(call);
  }
  KeepCustom(realm, nodes, to);

  std::vector<MutationObserver*> watchers;
  auto watch = [&](MutationObserver* one) {
    if (std::ranges::find(watchers, one) == watchers.end() &&
        !WatchCall(one).IsEmpty() && pages(WatchCall(one)))
      watchers.push_back(one);
  };
  for (Node* node : nodes)
    if (&node->GetDocument() == &document)
      if (auto* all = (node->*Get(WatchHere()))())
        for (auto& one : *all)
          watch(&one->Observer());
  for (auto* one : made)
    if (IsKind(one, V8MutationObserver::GetWrapperTypeInfo()))
      watch(static_cast<MutationObserver*>(one));
  out.WriteInt(watchers.size());
  for (auto* one : watchers) {
    to.Id(one);
    to.Value(WatchCall(one));
    std::vector<MutationObserverRegistration*> places;
    for (auto& place : one->*Get(WatchList()))
      if (Node* node = place->RegistrationNode(); node && to.Place(node))
        places.push_back(place);
    out.WriteInt(places.size());
    for (auto* place : places) {
      to.Id(static_cast<ScriptWrappable*>(place->RegistrationNode()));
      out.WriteInt(place->*Get(WatchHow()));
      auto& names = place->*Get(WatchFilter());
      out.WriteInt(names.size());
      for (const auto& name : names)
        Put(out, name);
    }
  }

  std::vector<IntersectionObserver*> seers;
  auto see = [&](IntersectionObserver* one) {
    if (std::ranges::find(seers, one) == seers.end() && OfPage(one, state) &&
        pages((static_cast<V8IntersectionObserverDelegate*>(
                   (one->*Get(SeeDelegate())).Get())
                   ->*Get(SeeCall()))
                  ->CallbackObject()))
      seers.push_back(one);
  };
  if (auto* all = document.GetIntersectionObserverController()) {
    for (auto& one : all->*Get(SeeTracked()))
      see(one);
    for (auto& one : all->*Get(SeeTracked2()))
      see(one.key);
  }
  for (auto* one : made)
    if (IsKind(one, V8IntersectionObserver::GetWrapperTypeInfo()))
      see(static_cast<IntersectionObserver*>(one));
  out.WriteInt(seers.size());
  for (auto* one : seers) {
    to.Id(one);
    to.Value((static_cast<V8IntersectionObserverDelegate*>(
                  (one->*Get(SeeDelegate())).Get())
                  ->*Get(SeeCall()))
                 ->CallbackObject());
    Node* root = one->*Get(SeeRoot());
    if (root)
      to.Id(static_cast<ScriptWrappable*>(root));
    else
      out.WriteInt(-1);
    out.WriteBool(one->trackVisibility());
    out.WriteDouble((one->*Get(SeeDelay())).InMillisecondsF());
    WriteLengths(out, one->*Get(SeeMargin()));
    WriteLengths(out, one->*Get(SeeScrollMargin()));
    out.WriteInt((one->*Get(SeeLevels())).size());
    for (float level : one->*Get(SeeLevels()))
      out.WriteDouble(level);
    std::vector<IntersectionObservation*> places;
    for (auto& place : one->*Get(SeeList()))
      if (place && place->Target() && to.Place(place->Target()))
        places.push_back(place);
    out.WriteInt(places.size());
    for (auto* place : places) {
      to.Id(static_cast<ScriptWrappable*>(static_cast<Node*>(place->Target())));
      out.WriteInt(place->*Get(SeenLevel()));
      out.WriteBool(place->*Get(SeenVisible()));
    }
  }

  std::vector<ResizeObserver*> sizers;
  auto size = [&](ResizeObserver* one) {
    if (std::ranges::find(sizers, one) == sizers.end() &&
        one->*Get(SizeCall()) &&
        pages((one->*Get(SizeCall()))->CallbackObject()))
      sizers.push_back(one);
  };
  if (auto* all = ResizeObserverController::FromIfExists(*window))
    for (auto& one : all->*Get(SizeAll()))
      size(one);
  for (auto* one : made)
    if (IsKind(one, V8ResizeObserver::GetWrapperTypeInfo()))
      size(static_cast<ResizeObserver*>(one));
  out.WriteInt(sizers.size());
  for (auto* one : sizers) {
    to.Id(one);
    to.Value((one->*Get(SizeCall()))->CallbackObject());
    std::vector<ResizeObservation*> places;
    for (auto& place : one->*Get(SizeList()))
      if (place && place->Target() && to.Place(place->Target()))
        places.push_back(place);
    out.WriteInt(places.size());
    for (auto* place : places) {
      to.Id(static_cast<ScriptWrappable*>(static_cast<Node*>(place->Target())));
      out.WriteInt(static_cast<int>(place->ObservedBox()));
      auto& seen = place->*Get(SizeSeen());
      out.WriteBool(seen.has_value());
      out.WriteDouble(seen ? seen->width() : 0);
      out.WriteDouble(seen ? seen->height() : 0);
    }
  }

  std::vector<PerformanceObserver*> timers;
  for (auto& one : performance->*Get(TimeAll()))
    timers.push_back(one);
  for (auto* one : made)
    if (IsKind(one, V8PerformanceObserver::GetWrapperTypeInfo()) &&
        std::ranges::find(timers, one) == timers.end())
      timers.push_back(static_cast<PerformanceObserver*>(one));
  std::erase_if(timers, [&](PerformanceObserver* one) {
    return !pages((one->*Get(TimeCall()))->CallbackObject());
  });
  out.WriteInt(timers.size());
  for (auto* one : timers) {
    to.Id(one);
    to.Value((one->*Get(TimeCall()))->CallbackObject());
    out.WriteInt(one->*Get(TimeWhat()));
    out.WriteInt(static_cast<int>(one->*Get(TimeType())));
    out.WriteDouble(one->*Get(TimeLeast()));
    out.WriteBool(one->*Get(TimeOn()));
  }

  std::vector<ReportingObserver*> told;
  if (auto* reports = ReportingContext::From(window))
    for (auto& one : reports->*Get(ToldAll()))
      told.push_back(one);
  for (auto* one : made)
    if (IsKind(one, V8ReportingObserver::GetWrapperTypeInfo()) &&
        std::ranges::find(told, one) == told.end())
      told.push_back(static_cast<ReportingObserver*>(one));
  std::erase_if(told, [&](ReportingObserver* one) {
    return !pages((one->*Get(ToldCall()))->CallbackObject());
  });
  out.WriteInt(told.size());
  for (auto* one : told) {
    to.Id(one);
    to.Value((one->*Get(ToldCall()))->CallbackObject());
    auto* how = (one->*Get(ToldHow())).Get();
    const bool some = how && how->hasTypes();
    out.WriteInt(some ? static_cast<int>(how->types()->size()) : -1);
    if (some)
      for (const auto& type : *how->types())
        Put(out, type);
    out.WriteBool(one->*Get(ToldOn()));
  }

  auto* keys = MediaSession::mediaSession(*window->navigator());
  auto& calls_ = keys->*Get(MediaCalls());
  out.WriteInt(calls_.size());
  for (auto& one : calls_) {
    Put(out, V8MediaSessionAction(one.key).AsString());
    to.Value(one.value->CallbackObject());
  }
  out.WriteInt(static_cast<int>(keys->*Get(MediaPlays())));
  to.Id(static_cast<ScriptWrappable*>((keys->*Get(MediaWhat())).Get()));
  KeepRules(GlobalTrustedTypes::trustedTypes(state, *window), made, to);

  std::vector<Event*> events;
  for (auto* one : made)
    if (IsKind(one, V8Event::GetWrapperTypeInfo()))
      events.push_back(static_cast<Event*>(one));
  out.WriteInt(events.size());
  for (auto* one : events) {
    to.Id(one);
    EventTarget* target = one->target();
    if (target) {
      if (!to.keeping.ids.contains(static_cast<ScriptWrappable*>(target)))
        to.keeping.strange.Add();
      to.Id(static_cast<ScriptWrappable*>(target));
    } else
      out.WriteInt(-1);
    out.WriteBool(one->isTrusted());
    out.WriteDouble(
        (base::TimeTicks::Now() - one->PlatformTimeStamp()).InMicrosecondsF());
    const int says = IsKind(one, V8CustomEvent::GetWrapperTypeInfo())     ? 1
                     : IsKind(one, V8MessageEvent::GetWrapperTypeInfo())  ? 2
                     : IsKind(one, V8ErrorEvent::GetWrapperTypeInfo())    ? 3
                     : IsKind(one, V8PopStateEvent::GetWrapperTypeInfo()) ? 4
                                                                          : 0;
    out.WriteInt(says);
    if (says == 3)
      to.Value(static_cast<ErrorEvent*>(one)->error(state).V8Value());
    if (says == 4)
      to.Value(static_cast<PopStateEvent*>(one)
                   ->state(state, ASSERT_NO_EXCEPTION)
                   .V8Value());
    if (says == 1)
      to.Value(static_cast<CustomEvent*>(one)->detail(state).V8Value());
    if (says == 2)
      to.Value(static_cast<MessageEvent*>(one)->data(state).V8Value());
  }

  std::vector<Response*> replies;
  for (auto* one : made)
    if (IsKind(one, V8Response::GetWrapperTypeInfo()))
      replies.push_back(static_cast<Response*>(one));
  out.WriteInt(replies.size());
  for (auto* one : replies) {
    auto* data = one->GetResponse();
    to.Id(one);
    out.WriteInt(static_cast<int>(data->*Get(ReplyKind())));
    out.WriteInt(data->*Get(ReplyStatus()));
    Put(out, data->StatusMessage());
    out.WriteInt(data->UrlList().size());
    for (const KURL& url : data->UrlList())
      Put(out, url.GetString());
    const auto heads = data->HeaderList()->SortAndCombine();
    out.WriteInt(heads.size());
    for (const auto& head : heads) {
      Put(out, head.first);
      Put(out, head.second);
    }
    const bool used = one->IsBodyUsed();
    out.WriteBool(used);
    auto at = Read().find(one);
    Put(out, used || at == Read().end() ? String() : at->second);
  }

  std::vector<std::pair<ScriptWrappable*, AbortSignal*>> stopped;
  for (auto* one : made) {
    AbortSignal* signal = IsKind(one, V8AbortSignal::GetWrapperTypeInfo())
                              ? static_cast<AbortSignal*>(one)
                          : IsKind(one, V8AbortController::GetWrapperTypeInfo())
                              ? static_cast<AbortController*>(one)->signal()
                              : nullptr;
    if (signal && signal->aborted())
      stopped.emplace_back(one, signal);
  }
  out.WriteInt(stopped.size());
  for (auto& [one, signal] : stopped) {
    to.Id(one);
    to.Value(signal->reason(state).V8Value());
  }

  std::vector<std::pair<ScriptWrappable*, v8::Local<v8::Value>>> details;
  auto detail = [&](ScriptWrappable* one, auto& all) {
    if (auto at = all.find(state); at != all.end())
      details.emplace_back(one, at->value.Get(isolate));
  };
  for (auto* one : made) {
    if (IsKind(one, V8PerformanceMark::GetWrapperTypeInfo()))
      detail(one, static_cast<PerformanceMark*>(one)->*Get(MarkSaid()));
    if (IsKind(one, V8PerformanceMeasure::GetWrapperTypeInfo()))
      detail(one, static_cast<PerformanceMeasure*>(one)->*Get(MeasureSaid()));
  }
  out.WriteInt(details.size());
  for (auto& [one, value] : details) {
    to.Id(one);
    to.Value(value);
  }
  KeepStreams(made, state, to);

  auto tasks_ = KeepTasks(window);
  std::erase_if(tasks_, [&](const auto& one) {
    return one.call->IsObject() && !pages(one.call.template As<v8::Object>());
  });
  out.WriteInt(tasks_.size());
  for (const auto& one : tasks_) {
    to.Value(one.call);
    to.Value((one.by->*Get(SolverOf())).Get(isolate));
    to.solvers.insert(one.by);
    out.WriteDouble(one.later);
    out.WriteInt(one.priority);
    AbortSignal* stop = one.from ? one.from : one.stop;
    auto* its =
        stop ? static_cast<ScriptWrappable*>(static_cast<EventTarget*>(stop))
             : nullptr;
    if (one.from && one.stop != one.from)
      to.keeping.strange.Add();
    if (its && !to.keeping.ids.contains(its) && (one.from || stop->CanAbort()))
      to.keeping.strange.Add();
    out.WriteInt(its && to.keeping.ids.contains(its) ? to.keeping.ids[its]
                                                     : -1);
  }
  KeepPlaces(window, to);
  std::vector<std::pair<int, VideoFrameRequestCallbackCollection*>> pictures;
  for (size_t n = 0; n < nodes.size(); ++n)
    if (auto* one = DynamicTo<HTMLVideoElement>(nodes[n]);
        one && one->GetDocument().domWindow() == window)
      if (auto* all = PicturesOf(one); all && !all->IsEmpty())
        pictures.emplace_back(n, all);
  out.WriteInt(pictures.size());
  for (auto& [n, all] : pictures) {
    std::vector<VideoFrameRequestCallbackCollection::V8VideoFrameCallback*>
        some;
    for (auto& one : all->*Get(PictureList()))
      if (!one->IsCancelled())
        some.push_back(
            static_cast<
                VideoFrameRequestCallbackCollection::V8VideoFrameCallback*>(
                one.Get()));
    out.WriteInt(n);
    out.WriteInt(all->*Get(PictureNext()));
    out.WriteInt(some.size());
    for (auto* one : some) {
      out.WriteInt(one->Id());
      to.Value((one->*Get(PictureCall()))->CallbackObject());
    }
  }
  std::vector<std::tuple<Animation*, bool, MovePromise*>> waits;
  for (auto* one : made)
    if (IsKind(one, V8Animation::GetWrapperTypeInfo())) {
      auto* its = static_cast<Animation*>(static_cast<EventTarget*>(one));
      for (bool done : {false, true})
        if (auto* promise =
                (done ? its->*Get(MoveDone()) : its->*Get(MoveReady())).Get();
            promise && PromiseAt(promise, state) >= 0)
          waits.emplace_back(its, done, promise);
    }
  out.WriteInt(waits.size());
  for (auto& [one, done, promise] : waits) {
    to.Id(static_cast<ScriptWrappable*>(static_cast<EventTarget*>(one)));
    out.WriteBool(done);
    to.Value((promise->*Get(PromiseAll()))[PromiseAt(promise, state)].first.Get(
        isolate));
    for (auto& by : promise->*Get(PromiseBy()))
      to.solvers.insert(by.Get());
  }

  std::vector<std::tuple<ScriptWrappable*, NodeIteratorBase*, Node*, int>>
      walkers;
  for (auto* one : made) {
    if (IsKind(one, V8TreeWalker::GetWrapperTypeInfo())) {
      auto* its = static_cast<TreeWalker*>(one);
      walkers.emplace_back(one, its, its->currentNode(), -1);
    }
    if (IsKind(one, V8NodeIterator::GetWrapperTypeInfo())) {
      auto* its = static_cast<NodeIterator*>(one);
      walkers.emplace_back(one, its, its->referenceNode(),
                           its->pointerBeforeReferenceNode());
    }
  }
  out.WriteInt(walkers.size());
  for (auto& [one, its, at, before] : walkers) {
    if (!to.Place(its->root()) || !to.Place(at))
      to.keeping.strange.Add();
    to.Id(one);
    to.Id(static_cast<ScriptWrappable*>(its->root()));
    to.Id(static_cast<ScriptWrappable*>(at));
    out.WriteInt(before);
    out.WriteInt(static_cast<int>(its->whatToShow()));
    out.WriteBool(its->filter());
    if (its->filter())
      to.Value(its->filter()->CallbackObject());
  }
}

void Bind(v8::Isolate* isolate, int id, ScriptWrappable* native) {
  auto at = Saved().waiting.find(id);
  if (id < 0 || at == Saved().waiting.end())
    return;
  v8::Local<v8::Object> holder = at->second.Get(isolate);

  if (!ToWrapperTypeInfo(native)
           ->GetV8ClassTemplate(isolate, DOMWrapperWorld::Current(isolate))
           .As<v8::FunctionTemplate>()
           ->HasInstance(holder)) {
    g_broken = true;
    return;
  }
  V8DOMWrapper::SetNativeInfo(isolate, holder, native);
  Fasten(isolate, native, holder);
  for (auto& twin : Saved().twins[id])
    V8DOMWrapper::SetNativeInfo(isolate, twin.Get(isolate), native);
  Saved().waiting.erase(at);
}

void OpenClock(LocalDOMWindow* window, base::PickleIterator& in) {
  double age;
  CHECK(in.ReadDouble(&age));
  Performance* performance = DOMWindowPerformance::performance(*window);
  performance->*Get(TimeZero()) =
      base::TimeTicks::Now() - base::Microseconds(age);
  Document& document = *window->document();
  int64_t when;
  for (base::TimeTicks* one : Times(document)) {
    CHECK(in.ReadInt64(&when));
    *one = base::TimeTicks() + base::Microseconds(when);
  }
  auto& loading = document.Loader()->GetTiming();
  CHECK(in.ReadInt64(&when));
  loading.*Get(LoadZero()) = base::TimeTicks() + base::Microseconds(when);
  CHECK(in.ReadInt64(&when));
  loading.*Get(LoadWall()) = base::Microseconds(when);
  window->document()->Loader()->*Get(LoadKind()) =
      static_cast<WebNavigationType>(TakeInt(in));
}

void OpenRules(ScriptState* state,
               TrustedTypePolicyFactory* factory,
               base::PickleIterator& in,
               const std::vector<v8::Local<v8::Value>>& values) {
  v8::Isolate* isolate = state->GetIsolate();
  auto call = [&] { return values[TakeInt(in)].As<v8::Function>(); };
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    String name;
    bool listed, has;
    CHECK(Take(in, name) && in.ReadBool(&listed));
    auto* how = TrustedTypePolicyOptions::Create();
    CHECK(in.ReadBool(&has));
    if (has)
      how->setCreateHTML(V8CreateHTMLCallback::Create(call()));
    CHECK(in.ReadBool(&has));
    if (has)
      how->setCreateScript(V8CreateScriptCallback::Create(call()));
    CHECK(in.ReadBool(&has));
    if (has)
      how->setCreateScriptURL(V8CreateURLCallback::Create(call()));
    auto* one = MakeGarbageCollected<TrustedTypePolicy>(name, how);
    if (listed)
      (factory->*Get(TrustAll())).Set(name, one);
    Bind(isolate, id, one);
  }
}

void OpenLate(ScriptState* state,
              LocalDOMWindow* window,
              base::PickleIterator& in,
              const std::vector<v8::Local<v8::Value>>& values) {
  v8::Isolate* isolate = state->GetIsolate();
  Document& document = *window->document();
  auto& nodes = *Saved().nodes;
  auto value = [&] { return values[TakeInt(in)].As<v8::Object>(); };
  auto call = [&] { return values[TakeInt(in)].As<v8::Function>(); };
  auto element = [&] { return To<Element>(nodes[TakeInt(in)].Get()); };
  for (int n = TakeInt(in); n > 0; --n) {
    String url, base, nonce;
    bool listed;
    CHECK(Take(in, url) && Take(in, base) && in.ReadBool(&listed));
    const int length = TakeInt(in), line = TakeInt(in), column = TakeInt(in);
    CHECK(Take(in, nonce));
    v8::Local<v8::Module> record =
        Saved().values[TakeInt(in)].Get(isolate).As<v8::Module>();
    auto* modulator = Modulator::From(state);
    if (const int meta = TakeInt(in))
      if (auto data = v8::DataOf(
              ModuleImportMeta(url).MakeResolveV8Function(modulator));
          !data.IsEmpty())
        Bind(isolate, kMeta + meta,
             ToAnyScriptWrappable(isolate, data.As<v8::Object>()));
    ScriptFetchOptions how(nonce, IntegrityMetadataSet(), String(),
                           kNotParserInserted,
                           network::mojom::CredentialsMode::kSameOrigin,
                           network::mojom::ReferrerPolicy::kDefault,
                           mojom::blink::FetchPriorityHint::kAuto,
                           RenderBlockingBehavior::kNonBlocking);
    auto* one = MakeGarbageCollected<JSModuleScript>(
        modulator, record, KURL(url), KURL(base), how, length,
        TextPosition(OrdinalNumber::FromZeroBasedInt(line),
                     OrdinalNumber::FromZeroBasedInt(column)),
        nullptr);
    modulator->GetModuleRecordResolver()->RegisterModuleScript(one);
    if (listed)
      modulator->AddEntryToModuleMap(KURL(url), ModuleType::kJavaScriptOrWasm,
                                     one);
  }
  Performance* timed = DOMWindowPerformance::performance(*window);
  for (auto* all : Timed(timed)) {
    all->clear();
    for (int n = TakeInt(in); n > 0; --n)
      if (ScriptWrappable* one = NativeOf(TakeInt(in)))
        all->push_back(static_cast<PerformanceEntry*>(one));
  }
  {
    if (!(timed->*Get(TimedOwn())))
      timed->*Get(TimedOwn()) = MakeGarbageCollected<UserTiming>(*timed);
    auto* own = (timed->*Get(TimedOwn())).Get();
    for (int n = TakeInt(in); n > 0; --n)
      if (ScriptWrappable* one = NativeOf(TakeInt(in)))
        (own->*Get(TimedInsert()))(own->*Get(TimedMarks()),
                                   own->*Get(TimedMarkList()),
                                   *static_cast<PerformanceEntry*>(one));
    for (int n = TakeInt(in); n > 0; --n)
      if (ScriptWrappable* one = NativeOf(TakeInt(in)))
        (own->*Get(TimedInsert()))(own->*Get(TimedMeasures()),
                                   own->*Get(TimedMeasureList()),
                                   *static_cast<PerformanceEntry*>(one));
    if (ScriptWrappable* one = NativeOf(TakeInt(in)))
      timed->*Get(TimedPaint()) = static_cast<PerformancePaintTiming*>(one);
    if (ScriptWrappable* one = NativeOf(TakeInt(in)))
      timed->*Get(TimedWords()) = static_cast<PerformancePaintTiming*>(one);
  }
  auto& frames = document.GetScriptedAnimationController().*Get(FrameCalls());
  int next = TakeInt(in);
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    bool legacy;
    CHECK(in.ReadBool(&legacy));
    auto* one = MakeGarbageCollected<V8FrameCallback>(
        V8FrameRequestCallback::Create(call()));
    one->SetUseLegacyTimeBase(legacy);
    frames.*Get(FrameNext()) = id - 1;
    document.RequestAnimationFrame(one, FrameCallbackType::kWebExposed);
  }
  frames.*Get(FrameNext()) = next;
  next = TakeInt(in);
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    OpenIdle(window, id, call());
  }
  OpenIdleLast(window, next);
  OpenCustom(state, window, in, values);
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* one =
        MutationObserver::Create(state, V8MutationCallback::Create(call()));
    for (int m = TakeInt(in); m > 0; --m) {
      Node* node = nodes[TakeInt(in)];
      const int how = TakeInt(in);
      HashSet<AtomicString> names;
      for (int k = TakeInt(in); k > 0; --k) {
        String name;
        CHECK(Take(in, name));
        names.insert(AtomicString(name));
      }
      node->RegisterMutationObserver(*one, how, names, {});
    }
    Bind(isolate, id, one);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* delegate = MakeGarbageCollected<V8IntersectionObserverDelegate>(
        V8IntersectionObserverCallback::Create(call()), state);
    IntersectionObserver::Params how{.root = nullptr};
    const int root = TakeInt(in);
    if (root >= 0)
      how.root = nodes[root];
    double much;
    CHECK(in.ReadBool(&how.track_visibility) && in.ReadDouble(&much));
    how.delay = base::Milliseconds(much);
    how.margin = ReadLengths(in);
    how.scroll_margin = ReadLengths(in);
    how.behavior = IntersectionObserver::kPostTaskToDeliver;
    for (int m = TakeInt(in); m > 0; --m) {
      CHECK(in.ReadDouble(&much));
      how.thresholds.push_back(much);
    }
    auto* one = MakeGarbageCollected<IntersectionObserver>(
        *delegate, std::nullopt, std::move(how));
    for (int m = TakeInt(in); m > 0; --m) {
      Element* target = element();
      const int level = TakeInt(in);
      bool visible;
      CHECK(in.ReadBool(&visible));
      one->observe(target);
      for (auto& place : one->*Get(SeeList()))
        if (place && place->Target() == target) {
          place->*Get(SeenLevel()) = level;
          place->*Get(SeenVisible()) = visible;
        }
    }
    Bind(isolate, id, one);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* one = MakeGarbageCollected<ResizeObserver>(
        V8ResizeObserverCallback::Create(call()), window);
    for (int m = TakeInt(in); m > 0; --m) {
      Element* target = element();
      const int box = TakeInt(in);
      bool seen;
      double w, h;
      CHECK(in.ReadBool(&seen) && in.ReadDouble(&w) && in.ReadDouble(&h));
      auto* how = ResizeObserverOptions::Create();
      how->setBox(
          box == 0 ? V8ResizeObserverBoxOptions::Enum::kBorderBox
          : box == 1
              ? V8ResizeObserverBoxOptions::Enum::kContentBox
              : V8ResizeObserverBoxOptions::Enum::kDevicePixelContentBox);
      one->observe(target, how);
      if (seen)
        for (auto& place : one->*Get(SizeList()))
          if (place && place->Target() == target)
            place->*Get(SizeSeen()) = gfx::SizeF(w, h);
    }
    Bind(isolate, id, one);
  }
  Performance* performance = DOMWindowPerformance::performance(*window);
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* one = MakeGarbageCollected<PerformanceObserver>(
        window, performance, V8PerformanceObserverCallback::Create(call()));
    one->*Get(TimeWhat()) = TakeInt(in);
    auto& type = one->*Get(TimeType());
    type = static_cast<std::remove_reference_t<decltype(type)>>(TakeInt(in));
    bool on;
    CHECK(in.ReadDouble(&(one->*Get(TimeLeast()))) && in.ReadBool(&on));
    if (on) {
      performance->RegisterPerformanceObserver(*one);
      one->*Get(TimeOn()) = true;
    }
    Bind(isolate, id, one);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* say = V8ReportingObserverCallback::Create(call());
    auto* how = ReportingObserverOptions::Create();
    if (const int some = TakeInt(in); some >= 0) {
      Vector<String> types;
      for (int m = 0; m < some; ++m) {
        String type;
        CHECK(Take(in, type));
        types.push_back(type);
      }
      how->setTypes(types);
    }
    bool on;
    CHECK(in.ReadBool(&on));
    auto* one = MakeGarbageCollected<ReportingObserver>(window, say, how);
    if (on)
      one->observe();
    Bind(isolate, id, one);
  }
  auto* keys = MediaSession::mediaSession(*window->navigator());
  for (int n = TakeInt(in); n > 0; --n) {
    String name;
    CHECK(Take(in, name));
    auto* say = V8MediaSessionActionHandler::Create(call());
    if (auto action = V8MediaSessionAction::Create(name))
      keys->setActionHandler(*action, say, IGNORE_EXCEPTION);
  }
  auto& plays = keys->*Get(MediaPlays());
  plays = static_cast<std::remove_reference_t<decltype(plays)>>(TakeInt(in));
  if (ScriptWrappable* what = NativeOf(TakeInt(in)))
    keys->*Get(MediaWhat()) = static_cast<MediaMetadata*>(what);
  OpenRules(state, GlobalTrustedTypes::trustedTypes(state, *window), in,
            values);
  for (int n = TakeInt(in); n > 0; --n) {
    auto* one = static_cast<Event*>(NativeOf(TakeInt(in)));
    const int target = TakeInt(in);
    bool trusted;
    double age;
    CHECK(in.ReadBool(&trusted) && in.ReadDouble(&age));
    const int says = TakeInt(in), said = says ? TakeInt(in) : -1;
    if (!one)
      continue;
    if (EventTarget* to = TargetOf(target))
      one->*Get(EventTo()) = to;
    one->SetTrusted(trusted);
    one->*Get(EventWhen()) = base::TimeTicks::Now() - base::Microseconds(age);
    if (says == 1)
      (static_cast<CustomEvent*>(one)->*Get(CustomSaid()))
          .SetAcrossWorld(isolate, values[said]);
    if (says == 3)
      (static_cast<ErrorEvent*>(one)->*Get(ErrorSaid()))
          .SetAcrossWorld(isolate, values[said]);
    if (says == 4)
      (static_cast<PopStateEvent*>(one)->*Get(StateSaid()))
          .SetAcrossWorld(isolate, values[said]);
    if (says == 2) {
      auto* message = static_cast<MessageEvent*>(one);
      (message->*Get(MessageSaid())).SetAcrossWorld(isolate, values[said]);
      auto& kind = message->*Get(MessageKind());
      kind = static_cast<std::remove_reference_t<decltype(kind)>>(1);
      message->*Get(MessageNew()) = false;
    }
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in), kind = TakeInt(in), status = TakeInt(in);
    String words, text;
    CHECK(Take(in, words));
    Vector<KURL> urls;
    for (int m = TakeInt(in); m > 0; --m) {
      String url;
      CHECK(Take(in, url));
      urls.push_back(KURL(url));
    }
    std::vector<std::pair<String, String>> heads;
    for (int m = TakeInt(in); m > 0; --m) {
      String a, b;
      CHECK(Take(in, a) && Take(in, b));
      heads.emplace_back(a, b);
    }
    bool used;
    CHECK(in.ReadBool(&used) && Take(in, text));
    v8::Local<v8::Value> body = v8::Null(isolate);
    if (used)
      body = V8String(isolate, "x");
    else if (!text.IsNull()) {
      auto bytes = v8::ArrayBuffer::New(isolate, text.length());
      for (unsigned m = 0; m < text.length(); ++m)
        static_cast<char*>(bytes->Data())[m] = text[m];
      body = bytes;
    }
    auto* how = ResponseInit::Create();
    how->setStatus(status >= 200 &&
                           !(status == 204 || status == 205 || status == 304)
                       ? status
                       : 200);
    how->setStatusText(words);
    auto* one = Response::Create(state, ScriptValue(isolate, body), how,
                                 IGNORE_EXCEPTION);
    if (!one)
      continue;
    auto* data = one->GetResponse();
    data->HeaderList()->ClearList();
    for (auto& [a, b] : heads)
      data->HeaderList()->Append(a, b);
    data->*Get(ReplyStatus()) = status;
    data->SetURLList(urls);

    using Type = network::mojom::FetchResponseType;
    FetchResponseData* seen = nullptr;
    if (const Type type = static_cast<Type>(kind); type == Type::kBasic)
      seen = data->CreateBasicFilteredResponse();
    else if (type == Type::kCors) {
      HTTPHeaderSet names;
      for (auto& [a, b] : heads)
        names.insert(a.Utf8());
      seen = data->CreateCorsFilteredResponse(names);
    } else if (type == Type::kOpaque)
      seen = data->CreateOpaqueFilteredResponse();
    else if (type == Type::kOpaqueRedirect)
      seen = data->CreateOpaqueRedirectFilteredResponse();
    else
      data->*Get(ReplyKind()) = type;
    if (seen)
      one = Response::Create(ExecutionContext::From(state), seen);
    if (used)
      std::ignore = one->text(state, IGNORE_EXCEPTION);
    Bind(isolate, id, one);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    ScriptWrappable* one = NativeOf(TakeInt(in));
    auto why = values[TakeInt(in)];
    if (!one)
      continue;
    AbortSignal* signal = IsKind(one, V8AbortSignal::GetWrapperTypeInfo())
                              ? static_cast<AbortSignal*>(one)
                              : static_cast<AbortController*>(one)->signal();
    if (!signal->aborted())
      (signal->*Get(StopWhy()))(state, ScriptValue(isolate, why));
  }
  for (int n = TakeInt(in); n > 0; --n) {
    ScriptWrappable* one = NativeOf(TakeInt(in));
    auto value = values[TakeInt(in)];
    if (!one)
      continue;
    if (IsKind(one, V8PerformanceMark::GetWrapperTypeInfo()))
      (static_cast<PerformanceMark*>(one)->*Get(MarkSaid()))
          .insert(state, TraceWrapperV8Reference<v8::Value>(isolate, value));
    else
      (static_cast<PerformanceMeasure*>(one)->*Get(MeasureSaid()))
          .insert(state, TraceWrapperV8Reference<v8::Value>(isolate, value));
  }
  OpenStreams(state, window, in, values);
  for (int n = TakeInt(in); n > 0; --n) {
    auto one = call();
    auto promise = value();
    double later;
    CHECK(in.ReadDouble(&later));
    const int priority = TakeInt(in);
    ScriptWrappable* stop = NativeOf(TakeInt(in));
    if (auto* by = OpenTask(window, state, one, later, priority,
                            stop ? static_cast<AbortSignal*>(stop) : nullptr))
      (by->*Get(SolverOf()))
          .Reset(isolate, promise.As<v8::Promise::Resolver>());
  }
  OpenPlaces(window, in, values);
  for (int n = TakeInt(in); n > 0; --n) {
    auto* on = To<HTMLVideoElement>(nodes[TakeInt(in)].Get());
    const int after = TakeInt(in);
    VideoFrameCallbackRequesterImpl::From(*on);
    auto* all = PicturesOf(on);
    for (int m = TakeInt(in); m > 0; --m) {
      all->*Get(PictureNext()) = TakeInt(in) - 1;
      VideoFrameCallbackRequesterImpl::requestVideoFrameCallback(
          *on, V8VideoFrameRequestCallback::Create(call()));
    }
    all->*Get(PictureNext()) = after;
  }
  for (int n = TakeInt(in); n > 0; --n) {
    ScriptWrappable* one = NativeOf(TakeInt(in));
    bool done;
    CHECK(in.ReadBool(&done));
    auto was = value();
    if (!one)
      continue;
    auto* its = static_cast<Animation*>(static_cast<EventTarget*>(one));
    if (done)
      its->finished(state);
    else
      its->ready(state);
    auto* promise =
        (done ? its->*Get(MoveDone()) : its->*Get(MoveReady())).Get();
    if (const int at = promise ? PromiseAt(promise, state) : -1; at >= 0)
      (promise->*Get(PromiseAll()))[at].first.Reset(isolate,
                                                    was.As<v8::Promise>());
    if (promise)
      for (auto& by : promise->*Get(PromiseBy()))
        if (by->GetScriptState() == state)
          (by.Get()->*Get(SolverOf()))
              .Reset(isolate, was.As<v8::Promise::Resolver>());
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    Node* root = nodes[TakeInt(in)];
    Node* at = nodes[TakeInt(in)];
    const int before = TakeInt(in);
    const unsigned show = TakeInt(in);
    bool has;
    CHECK(in.ReadBool(&has));
    auto* filter = has ? V8NodeFilter::Create(value()) : nullptr;
    if (before < 0) {
      auto* one = MakeGarbageCollected<TreeWalker>(root, show, filter);
      one->setCurrentNode(at);
      Bind(isolate, id, one);
      continue;
    }
    auto* one = MakeGarbageCollected<NodeIterator>(root, show, filter);
    PutWalker(one, at, before);
    Bind(isolate, id, one);
  }
}
