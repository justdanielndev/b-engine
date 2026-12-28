ROB(FlowState, ReadableStream, state_)
ROB(FlowTouched, ReadableStream, is_disturbed_)
ROB(FlowWhy, ReadableStream, stored_error_)
ROB(FlowBy, ReadableStream, readable_stream_controller_)
ROB(FlowReader, ReadableStream, reader_)
ROB(FeedClosing, ReadableStreamDefaultController, is_close_requested_)
ROB(FeedAgain, ReadableStreamDefaultController, will_pull_again_)
ROB(FeedAsking, ReadableStreamDefaultController, is_pulling_)
ROB(FeedBegun, ReadableStreamDefaultController, is_started_)
ROB(FeedStop, ReadableStreamDefaultController, cancel_algorithm_)
ROB(FeedOf, ReadableStreamDefaultController, controlled_readable_stream_)
ROB(FeedMore, ReadableStreamDefaultController, pull_algorithm_)
ROB(FeedHas, ReadableStreamDefaultController, queue_)
ROB(FeedMark, ReadableStreamDefaultController, strategy_high_water_mark_)
ROB(FeedSize, ReadableStreamDefaultController, strategy_size_algorithm_)
ROB(BytesMore, ReadableByteStreamController, pull_algorithm_)
ROB(ReadEnd, ReadableStreamGenericReader, closed_resolver_)
ROB(ReadFrom, ReadableStreamGenericReader, owner_readable_stream_)

void KeepStreams(const std::vector<ScriptWrappable*>& made,
                 ScriptState* state,
                 LateOut& to) {
  auto& out = to.out;
  v8::Isolate* isolate = state->GetIsolate();
  std::vector<ReadableStream*> all;
  std::vector<ReadableStreamDefaultReader*> loose;
  auto add = [&](ReadableStream* one) {
    if (std::ranges::find(all, one) == all.end())
      all.push_back(one);
  };
  for (auto* one : made) {
    if (IsKind(one, V8ReadableStream::GetWrapperTypeInfo()))
      add(static_cast<ReadableStream*>(one));
    if (IsKind(one, V8ReadableStreamDefaultController::GetWrapperTypeInfo()))
      add(static_cast<ReadableStreamDefaultController*>(one)->stream());
    if (IsKind(one, V8ReadableStreamDefaultReader::GetWrapperTypeInfo())) {
      auto* reader = static_cast<ReadableStreamDefaultReader*>(one);
      if (auto* its = (reader->*Get(ReadFrom())).Get())
        add(its);
      else
        loose.push_back(reader);
    }
  }
  auto promise = [&](ScriptPromiseResolverBase* by) {
    to.Value((by->*Get(SolverOf())).Get(isolate));
    to.solvers.insert(by);
  };
  auto asks = [&](StreamAlgorithm* one) {
    std::array<v8::Local<v8::Value>, 3> parts;
    const int kind = one ? FlowAsks(isolate, one, parts) : 0;
    if (kind < 0)
      to.keeping.strange.Add();
    out.WriteInt(kind);
    for (int n = 0; n <= kind; ++n)
      if (kind > 0)
        to.Value(parts[n]);
  };
  out.WriteInt(all.size());
  for (auto* one : all) {
    const auto at = one->*Get(FlowState());
    const bool open = at == ReadableStream::kReadable;
    to.Id(static_cast<ScriptWrappable*>(one));
    out.WriteInt(static_cast<int>(at));
    out.WriteBool(one->*Get(FlowTouched()));
    if (at == ReadableStream::kErrored)
      to.Value((one->*Get(FlowWhy())).Get(isolate));
    auto* by = one->GetController();
    auto* feed = by && by->IsDefaultController()
                     ? static_cast<ReadableStreamDefaultController*>(by)
                     : nullptr;

    std::array<v8::Local<v8::Value>, 3> unused;
    auto* more = open && by && !feed
                     ? (static_cast<ReadableByteStreamController*>(by)
                            ->*Get(BytesMore()))
                           .Get()
                     : nullptr;
    const bool dropped = more && FlowAsks(isolate, more, unused) < 0;
    if (open && !feed && !dropped)
      to.keeping.strange.Add();
    out.WriteBool(dropped);
    to.Id(feed ? static_cast<ScriptWrappable*>(feed) : nullptr);
    out.WriteBool(feed && feed->*Get(FeedClosing()));
    out.WriteDouble(feed ? feed->*Get(FeedMark()) : 0);
    out.WriteBool(open && feed);
    if (open && feed) {
      out.WriteBool(feed->*Get(FeedAgain()));
      out.WriteBool(feed->*Get(FeedAsking()));
      out.WriteBool(feed->*Get(FeedBegun()));
      asks(feed->*Get(FeedMore()));
      asks(feed->*Get(FeedStop()));
      v8::Local<v8::Value> call;
      auto* size = (feed->*Get(FeedSize())).Get();
      const int kind = size ? FlowMeasures(isolate, size, call) : 0;
      if (kind < 0)
        to.keeping.strange.Add();
      out.WriteInt(kind);
      if (kind > 0)
        to.Value(call);

      auto* queue = (feed->*Get(FeedHas())).Get();
      std::vector<std::pair<v8::Local<v8::Value>, double>> pieces;
      while (!queue->IsEmpty()) {
        const double much = queue->TotalSize();
        auto piece = queue->DequeueValue(isolate);
        pieces.emplace_back(piece, std::max(0., much - queue->TotalSize()));
      }
      queue->ResetQueue();
      out.WriteInt(pieces.size());
      for (auto& [piece, size_] : pieces) {
        queue->EnqueueValueWithSize(isolate, piece, size_, ASSERT_NO_EXCEPTION);
        to.Value(piece);
        out.WriteDouble(size_);
      }
    }
    auto* reads = (one->*Get(FlowReader())).Get();
    auto* reader = reads && reads->IsDefaultReader()
                       ? static_cast<ReadableStreamDefaultReader*>(reads)
                       : nullptr;
    std::vector<ScriptPromiseResolverBase*> owed;
    if (open && reads &&
        (!reader || !FlowOwes(reader, owed) ||
         (owed.empty() &&
          !to.keeping.ids.contains(static_cast<ScriptWrappable*>(reader)))))
      to.keeping.strange.Add();
    out.WriteBool(reader);
    if (!reader)
      continue;
    to.Id(static_cast<ScriptWrappable*>(reader));
    promise(reader->*Get(ReadEnd()));
    out.WriteInt(owed.size());
    for (auto* one_ : owed)
      promise(one_);
  }
  out.WriteInt(loose.size());
  for (auto* one : loose) {
    to.Id(static_cast<ScriptWrappable*>(one));
    promise(one->*Get(ReadEnd()));
  }
}

void Bind(v8::Isolate*, int, ScriptWrappable*);

void OpenStreams(ScriptState* state,
                 LocalDOMWindow* window,
                 base::PickleIterator& in,
                 const std::vector<v8::Local<v8::Value>>& values) {
  v8::Isolate* isolate = state->GetIsolate();
  auto flag = [&] {
    bool on;
    CHECK(in.ReadBool(&on));
    return on;
  };
  auto much = [&] {
    double n;
    CHECK(in.ReadDouble(&n));
    return n;
  };
  auto value = [&] { return values[TakeInt(in)]; };
  auto promise = [&](ScriptPromiseResolverBase* by) {
    (by->*Get(SolverOf())).Reset(isolate, value().As<v8::Promise::Resolver>());
  };
  auto asks = [&]() -> StreamAlgorithm* {
    const int kind = TakeInt(in);
    if (!kind)
      return CreateTrivialStreamAlgorithm();
    auto on = value().As<v8::Object>();
    auto call = value();
    return CreateAlgorithmFromResolvedMethod(
        state, on, call,
        kind == 2 ? v8::MaybeLocal<v8::Value>(value())
                  : v8::MaybeLocal<v8::Value>());
  };
  for (int n = TakeInt(in); n > 0; --n) {
    auto* one = MakeGarbageCollected<ReadableStream>(state);
    const int id = TakeInt(in);
    auto& at = one->*Get(FlowState());
    at = static_cast<std::remove_reference_t<decltype(at)>>(TakeInt(in));
    one->*Get(FlowTouched()) = flag();
    if (at == ReadableStream::kErrored)
      (one->*Get(FlowWhy())).Reset(isolate, value());
    const bool dropped = flag();
    auto* feed = MakeGarbageCollected<ReadableStreamDefaultController>(state);
    if (dropped)
      window->GetTaskRunner(TaskType::kNetworking)
          ->PostTask(FROM_HERE,
                     BindOnce(
                         [](ScriptState* state,
                            ReadableStreamDefaultController* feed) {
                           if (!state->ContextIsValid())
                             return;
                           ScriptState::Scope inside(state);
                           ReadableStreamDefaultController::Error(
                               state, feed,
                               v8::Exception::TypeError(V8String(
                                   state->GetIsolate(), "network error")));
                         },
                         WrapPersistent(state), WrapPersistent(feed)));
    feed->*Get(FeedOf()) = one;
    one->*Get(FlowBy()) = feed;
    Bind(isolate, TakeInt(in), feed);
    feed->*Get(FeedClosing()) = flag();
    feed->*Get(FeedMark()) = much();
    if (flag()) {
      feed->*Get(FeedAgain()) = flag();
      feed->*Get(FeedAsking()) = flag();
      feed->*Get(FeedBegun()) = flag();
      feed->*Get(FeedMore()) = asks();
      feed->*Get(FeedStop()) = asks();
      feed->*Get(FeedSize()) = MakeSizeAlgorithmFromSizeFunction(
          state, TakeInt(in) ? value() : v8::Undefined(isolate).As<v8::Value>(),
          IGNORE_EXCEPTION);
      for (int m = TakeInt(in); m > 0; --m) {
        auto piece = value();
        (feed->*Get(FeedHas()))
            ->EnqueueValueWithSize(isolate, piece, much(), IGNORE_EXCEPTION);
      }
    }
    Bind(isolate, id, one);
    if (!flag())
      continue;
    const int whose = TakeInt(in);
    auto* reader = MakeGarbageCollected<ReadableStreamDefaultReader>(
        state, one, IGNORE_EXCEPTION);
    promise(reader->*Get(ReadEnd()));
    for (int m = TakeInt(in); m > 0; --m) {
      auto* by =
          MakeGarbageCollected<ScriptPromiseResolver<ReadableStreamReadResult>>(
              state);
      promise(by);
      FlowOwe(reader, by);
    }
    Bind(isolate, whose, reader);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int id = TakeInt(in);
    auto* none = MakeGarbageCollected<ReadableStream>(state);
    none->*Get(FlowState()) = ReadableStream::kClosed;
    auto* reader = MakeGarbageCollected<ReadableStreamDefaultReader>(
        state, none, IGNORE_EXCEPTION);
    promise(reader->*Get(ReadEnd()));
    reader->*Get(ReadFrom()) = nullptr;
    Bind(isolate, id, reader);
  }
}
