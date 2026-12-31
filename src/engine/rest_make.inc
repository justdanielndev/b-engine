ROB(EntryName, PerformanceEntry, name_)
ROB(StepNumber, NavigationHistoryEntry, document_sequence_number_)
ROB(EntryStart, PerformanceEntry, start_time_)
ROB(TracksOf, HTMLMediaElement, text_tracks_)
ROB(CuesOf, TextTrack, cues_)
ROB(ShownAt, PerformanceElementTiming, render_time_)
ROB(ToldLine, LocationReportBody, line_number_)
ROB(ToldColumn, LocationReportBody, column_number_)
ROB(CastSeen, PresentationRequest, availability_)
ROB(EntryLong, PerformanceEntry, duration_)
ROB(EntryPaint, PerformanceEntry, paint_timing_info_)
ROB(ResInfo, PerformanceResourceTiming, info_)
ROB(ResKind, PerformanceResourceTiming, initiator_type_)
ROB(ResZero, PerformanceResourceTiming, time_origin_)
ROB(NavTimes, PerformanceNavigationTiming, document_timing_values_)
ROB(NavLoads, PerformanceNavigationTiming, document_load_timing_values_)
ROB(NavKind, PerformanceNavigationTiming, navigation_type_)
ROB(LoafRender, PerformanceLongAnimationFrameTiming, render_start_)
ROB(LoafStyle, PerformanceLongAnimationFrameTiming, style_and_layout_start_)
ROB(LoafFirst, PerformanceLongAnimationFrameTiming, first_ui_event_timestamp_)
ROB(LoafBlock, PerformanceLongAnimationFrameTiming, blocking_duration_)
ROB(LoafStyleLong, PerformanceLongAnimationFrameTiming, style_duration_)
ROB(LoafLayoutLong, PerformanceLongAnimationFrameTiming, layout_duration_)
ROB(LoafScripts, PerformanceLongAnimationFrameTiming, scripts_)
ROB(ScriptInfo, PerformanceScriptTiming, info_)
ROB(ScriptWhose, PerformanceScriptTiming, window_attribution_)
ROB(MeasureDetail, PerformanceMeasure, serialized_detail_)
ROB(ShiftSources, LayoutShift, sources_)
ROB(CssOf, CSSComputedStyleDeclaration, element_)
ROB(CssPart, CSSComputedStyleDeclaration, pseudo_element_specifier_)
ROB(TagName, TagCollection, qualified_name_)
ROB(ClassNames, ClassCollection, class_names_)
ROB(TokensOf, DOMTokenList, element_)
ROB(TokensFor, DOMTokenList, attribute_name_)
ROB(StopKind, AbortSignal, signal_type_)
ROB(StopCalls, AbortSignal, abort_algorithms_)
ROB(ReqState, XMLHttpRequest, state_)
ROB(ReqSent, XMLHttpRequest, send_flag_)
ROB(ReqHeads, XMLHttpRequest, request_headers_)
ROB(StopParts, AbortSignal, composition_manager_)
ROB(ReqUrl, XMLHttpRequest, url_)
ROB(ReqMethod, XMLHttpRequest, method_)
ROB(ReqReply, XMLHttpRequest, response_)
ROB(ReqText, XMLHttpRequest, response_text_)
ROB(ReqKind, XMLHttpRequest, response_type_code_)
ROB(ReqBytes, XMLHttpRequest, binary_response_builder_)
ROB(ReqArray, XMLHttpRequest, response_array_buffer_)
ROB(ReqPage, XMLHttpRequest, response_document_)
ROB(ReqBlob, XMLHttpRequest, response_blob_)
ROB(ReqError, XMLHttpRequest, error_)
ROB(ReqSigned, XMLHttpRequest, with_credentials_)
ROB(ReqWorld, XMLHttpRequest, world_)
ROB(ReqLong, XMLHttpRequest, received_length_)
ROB(MapOf, NamedNodeMap, element_)
ROB(InlineOf, InlineCSSStyleDeclaration, parent_element_)
ROB(SizedRect, ResizeObserverEntry, content_rect_)
ROB(SizedIn, ResizeObserverEntry, content_box_size_)
ROB(SizedOut, ResizeObserverEntry, border_box_size_)
ROB(SizedDots, ResizeObserverEntry, device_pixel_content_box_size_)
ROB(WhereOne, IntersectionGeometry, target_rect_)
ROB(WhereBoth, IntersectionGeometry, intersection_rect_)
ROB(WhereRoot, IntersectionGeometry, root_rect_)
ROB(WhereMuch, IntersectionGeometry, intersection_ratio_)
ROB(WhereLevel, IntersectionGeometry, threshold_index_)
ROB(WhereHow, IntersectionGeometry, flags_)
ROB(SocketCommon, DOMWebSocket, common_)
std::set<const void*>& DroppedSockets() {
  static base::NoDestructor<std::set<const void*>> all;
  return *all;
}
std::map<const void*, String>& Read();
ROB(SocketState, WebSocketCommon, state_)
ROB(SocketUrl, WebSocketCommon, url_)
ROB(BrushStack, BaseRenderingContext2D, state_stack_)
ROB(MediaCalls, MediaSession, action_handlers_)
ROB(MediaPlays, MediaSession, playback_state_)
ROB(MediaWhat, MediaSession, metadata_)
ROB(FaceRule, FontFace, style_rule_)
ROB(CanvasUrl, HTMLCanvasElement, ToDataURLInternal)
ROB(NamedList, NameNodeList, name_)
ROB(ReplyKind, FetchResponseData, type_)
ROB(ReplyStatus, FetchResponseData, status_)
ROB(ProxyOf, DedicatedWorker, context_proxy_)
ROB(ThreadOf, ThreadedMessagingProxyBase, GetWorkerThread)
std::vector<DedicatedWorker*>& WorkersOf() {
  static base::NoDestructor<std::vector<DedicatedWorker*>> all;
  return *all;
}
void SetNextWorker(int);
bool IsWorkerReady();
ROB(ChannelOne, MessageChannel, port1_)
ROB(ChannelTwo, MessageChannel, port2_)
ROB(RadioName, RadioNodeList, name_)
ROB(ListOwner, NodeList, VirtualOwnerNode)

LiveNodeList* LiveList(NodeList* one) {
  return one->IsChildNodeList() || one->IsEmptyNodeList() ||
                 !(one->*Get(ListOwner()))()
             ? nullptr
             : static_cast<LiveNodeList*>(one);
}

ROB(StyleMapOf, ComputedStylePropertyMap, element_)
ROB(TimingWhere, PerformanceEventTiming, target_selector_)
ROB(TimingAct, PerformanceEventTiming, interaction_id_)
ROB(TimingFrom, PerformanceEventTiming, processing_start_)
ROB(TimingTo, PerformanceEventTiming, processing_end_)
ROB(TimingOn, PerformanceEventTiming, target_)
ROB(PortWire, MessagePort, port_descriptor_)
ROB(InsideOf, ElementInternals, target_)
ROB(InsideSaid, ElementInternals, accessibility_semantics_map_)
ROB(InsideValue, ElementInternals, value_)
ROB(InsideState, ElementInternals, state_)
ROB(InsideFlags, ElementInternals, validity_flags_)
ROB(InsideMarks, ElementInternals, custom_states_)
ROB(InsideMap, ElementInternals, explicitly_set_attr_elements_map_)
struct Wires {
  base::Lock lock;
  std::map<std::string, MessagePortDescriptor> left;
};
Wires& AllWires() {
  static base::NoDestructor<Wires> all;
  return *all;
}
ROB(PortOther, MessagePort, initially_entangled_port_)
ROB(ValidOf, ValidityState, control_)
ROB(SignalLate, AbortSignal, AbortTimeoutFired)
ROB(PortOn, MessagePort, started_)
ROB(PortPipe, MessagePort, connector_)
ROB(LetterEnds, MessageEvent, channels_)
ROB(PortOff, MessagePort, closed_)

struct Sack {
  v8::Isolate* isolate;
  v8::Local<v8::Context> context;
  v8::LocalVector<v8::Value> data, needs;
  bool fail = false;
  Sack(v8::Isolate* i, v8::Local<v8::Context> c)
      : isolate(i), context(c), data(i), needs(i) {}
  void N(double n) { data.push_back(v8::Number::New(isolate, n)); }
  void S(const String& s) {
    data.push_back(s.IsNull() ? v8::Null(isolate).As<v8::Value>()
                              : V8String(isolate, s).As<v8::Value>());
  }
  void T(base::TimeTicks t) {
    if (t.is_null())
      S(String());
    else
      N((base::TimeTicks::Now() - t).InMicrosecondsF());
  }

  void W(ScriptWrappable* one) {
    if (!one)
      return S(String());
    auto at = g_keeping->ids.find(one);
    if (at == g_keeping->ids.end()) {
      fail = true;
      return;
    }
    N(needs.size());
    needs.push_back(v8::Int32::New(isolate, at->second));
  }
  void L(v8::LocalVector<v8::Value>& all) {
    data.push_back(v8::Array::New(isolate, all.data(), all.size()));
  }
};
struct Bag {
  v8::Isolate* isolate;
  v8::Local<v8::Context> context;
  v8::Local<v8::Array> data, needs;
  uint32_t at = 0;
  v8::Local<v8::Value> V() { return data->Get(context, at++).ToLocalChecked(); }
  double N() { return V()->NumberValue(context).FromMaybe(0); }
  String S() {
    auto v = V();
    return v->IsString() ? ToCoreString(isolate, v.As<v8::String>()) : String();
  }
  AtomicString A() { return AtomicString(S()); }
  base::TimeTicks T() {
    auto v = V();
    return v->IsNumber() ? base::TimeTicks::Now() -
                               base::Microseconds(v.As<v8::Number>()->Value())
                         : base::TimeTicks();
  }
  ScriptWrappable* W() {
    auto v = V();
    return v->IsNumber()
               ? Behind(isolate,
                        needs->Get(context, v.As<v8::Number>()->Value())
                            .ToLocalChecked())
               : nullptr;
  }
  v8::Local<v8::Array> L() { return V().As<v8::Array>(); }
};

const char* const kPlaces[] = {
    "images",  "applets", "embeds",          "forms",   "links", "anchors",
    "scripts", "all",     "children",        "tBodies", "rows",  "rows",
    "cells",   "options", "selectedOptions", "options", "areas", "elements"};

template <typename C, typename V>
void Patch(const C* one, V value) {
  const_cast<std::remove_const_t<C>&>(*one) = value;
}
template <typename Tag, typename T, typename V>
void Set(T* one, Tag, V value) {
  using F = std::remove_cvref_t<decltype(one->*Get(Tag()))>;
  const_cast<F&>(one->*Get(Tag())) = value;
}

String Bytes(base::span<const uint8_t> all);
bool KeepKind(std::string_view kind, ScriptWrappable* native, Sack& o);
ScriptWrappable* OpenKind(std::string_view kind,
                          LocalDOMWindow* window,
                          Bag& o);

v8::Local<v8::Value> KeepSub(std::string_view kind,
                             ScriptWrappable* native,
                             Sack& o) {
  Sack in(o.isolate, o.context);
  if (!KeepKind(kind, native, in) || in.fail) {
    o.fail = true;
    return v8::Null(o.isolate);
  }
  v8::Local<v8::Value> both[] = {
      v8::Array::New(o.isolate, in.data.data(), in.data.size()),
      v8::Array::New(o.isolate, in.needs.data(), in.needs.size())};
  return v8::Array::New(o.isolate, both, 2);
}
ScriptWrappable* OpenSub(std::string_view kind,
                         LocalDOMWindow* window,
                         v8::Local<v8::Value> both,
                         Bag& o) {
  auto pair = both.As<v8::Array>();
  auto needs = pair->Get(o.context, 1).ToLocalChecked().As<v8::Array>();
  v8::LocalVector<v8::Value> real(o.isolate);
  ScriptState* state = ScriptState::ForCurrentRealm(o.isolate);
  for (uint32_t n = 0; n < needs->Length(); ++n) {
    ScriptWrappable* one = NativeOf(needs->Get(o.context, n)
                                        .ToLocalChecked()
                                        ->Int32Value(o.context)
                                        .FromJust());
    real.push_back(one ? one->ToV8(state)
                       : v8::Null(o.isolate).As<v8::Value>());
  }
  Bag in{o.isolate, o.context,
         pair->Get(o.context, 0).ToLocalChecked().As<v8::Array>(),
         v8::Array::New(o.isolate, real.data(), real.size())};
  return OpenKind(kind, window, in);
}

String Bytes(base::span<const uint8_t> all) {
  return String(base::as_chars(all));
}

bool KeepKind(std::string_view kind, ScriptWrappable* native, Sack& o) {
  if (kind == "TrustedHTML") {
    o.S(static_cast<TrustedHTML*>(native)->toString());
    return true;
  }
  if (kind == "NavigationHistoryEntry") {
    auto* one =
        static_cast<NavigationHistoryEntry*>(static_cast<EventTarget*>(native));
    o.S(one->key());
    o.S(one->id());
    o.S(one->url().GetString());
    o.N(one->*Get(StepNumber()));
    o.N(!!one->GetSerializedState());
    o.S(one->GetSerializedState() ? one->GetSerializedState()->ToWireString()
                                  : g_empty_string);
    return true;
  }
  if (kind == "PerformanceTimingConfidence") {
    auto* one = static_cast<PerformanceTimingConfidence*>(native);
    o.N(one->randomizedTriggerRate());
    o.N(static_cast<int>(one->value().AsEnum()));
    return true;
  }
  if (kind == "TrustedScript") {
    o.S(static_cast<TrustedScript*>(native)->toString());
    return true;
  }
  if (kind == "TrustedScriptURL") {
    o.S(static_cast<TrustedScriptURL*>(native)->toString());
    return true;
  }
  if (kind == "HTMLCollection") {
    auto* one = static_cast<HTMLCollection*>(native);
    const CollectionType type = one->GetType();
    o.N(type);
    o.W(&one->ownerNode());
    if (type < std::size(kPlaces)) {
      o.S(kPlaces[type]);
      return true;
    }
    if (type == kTagCollectionType || type == kHTMLTagCollectionType) {
      o.S(static_cast<TagCollection*>(one)->*Get(TagName()));
      return true;
    }
    if (type == kClassCollectionType) {
      o.S((static_cast<ClassCollection*>(one)->*Get(ClassNames()))
              ->value.SerializeToString());
      return true;
    }
    return false;
  }
  if (kind == "SVGAnimatedString") {
    auto* one = static_cast<SVGAnimatedString*>(native);
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>(one->ContextElement())));
    o.S(one->AttributeName().LocalName());
    return true;
  }
  if (kind == "SVGAnimatedLength") {
    auto* one = static_cast<SVGAnimatedLength*>(native);
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>(one->ContextElement())));
    o.S(one->AttributeName().LocalName());
    return true;
  }
  if (kind == "ElementInternals") {
    auto* on = (static_cast<ElementInternals*>(native)->*Get(InsideOf())).Get();
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(on)));
    auto* one = static_cast<ElementInternals*>(native);
    auto& said = one->*Get(InsideSaid());
    o.N(said.size());
    for (const auto& part : said) {
      o.S(part.key.LocalName());
      o.S(part.value);
    }
    return !(one->*Get(InsideValue())) && !(one->*Get(InsideState())) &&
           !(one->*Get(InsideFlags())) && !(one->*Get(InsideMarks())) &&
           (one->*Get(InsideMap())).empty();
  }
  if (kind == "DOMTokenList") {
    auto* one = static_cast<DOMTokenList*>(native);
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>((one->*Get(TokensOf())).Get())));
    o.S((one->*Get(TokensFor())).LocalName());
    return true;
  }
  if (kind == "XMLHttpRequest") {
    auto* one = static_cast<XMLHttpRequest*>(native);
    const int state = one->*Get(ReqState());
    if (one->*Get(ReqPage()) || one->*Get(ReqBlob()))
      return false;
    if (state != XMLHttpRequest::kDone && state != XMLHttpRequest::kUnsent &&
        (state != XMLHttpRequest::kOpened || one->*Get(ReqSent()))) {
      o.N(-1);
      o.S((one->*Get(ReqUrl())).GetString());
      o.S(one->*Get(ReqMethod()));
      o.N(static_cast<int>(one->*Get(ReqKind())));
      return true;
    }
    if (state == XMLHttpRequest::kOpened) {
      if (!one->IsAsync())
        return false;
      auto& heads = one->*Get(ReqHeads());
      o.N(-2);
      o.S((one->*Get(ReqUrl())).GetString());
      o.S(one->*Get(ReqMethod()));
      o.N(static_cast<int>(one->*Get(ReqKind())));
      o.N(one->*Get(ReqSigned()));
      o.N(one->timeout());
      o.N(heads.size());
      for (const auto& head : heads) {
        o.S(head.key);
        o.S(head.value);
      }
      return true;
    }
    const auto& reply = one->*Get(ReqReply());
    o.N(state);
    o.S((one->*Get(ReqUrl())).GetString());
    o.S(one->*Get(ReqMethod()));
    o.N(static_cast<int>(one->*Get(ReqKind())));
    o.N(one->*Get(ReqError()));
    o.N(one->*Get(ReqSigned()));
    o.N(static_cast<double>(one->*Get(ReqLong())));
    o.S(const_cast<StringBuilder&>(one->*Get(ReqText())).ToString());
    o.S(reply.CurrentRequestUrl().GetString());
    o.N(reply.HttpStatusCode());
    o.S(reply.HttpStatusText());
    o.S(reply.MimeType());
    o.N(reply.HttpHeaderFields().size());
    for (const auto& head : reply.HttpHeaderFields()) {
      o.S(head.key);
      o.S(head.value);
    }
    if (DOMArrayBuffer* array = (one->*Get(ReqArray())).Get())
      o.S(Bytes(array->ByteSpan()));
    else if (auto& raw = one->*Get(ReqBytes())) {
      Vector<char> flat = raw->CopyAs<Vector<char>>();
      o.S(Bytes(base::as_byte_span(flat)));
    } else
      o.S(String());
    return true;
  }
  if (kind == "OffscreenCanvas") {
    auto* one =
        static_cast<OffscreenCanvas*>(static_cast<EventTarget*>(native));
    if (one->RenderingContext() || one->IsNeutered())
      return false;
    o.N(one->width());
    o.N(one->height());
    return true;
  }
  if (kind == "Report") {
    auto* one = static_cast<Report*>(native);
    o.S(one->type());
    o.S(one->url());
    o.W(one->body());
    return true;
  }
  if (kind.ends_with("ReportBody")) {
    auto* one = static_cast<LocationReportBody*>(native);
    o.S(one->sourceFile());
    o.N(one->lineNumber() ? *one->lineNumber() : -1.);
    o.N(one->columnNumber() ? *one->columnNumber() : -1.);
    if (kind[0] == 'P') {
      auto* its = static_cast<PermissionsPolicyViolationReportBody*>(native);
      for (const String& s :
           {its->featureId(), its->message(), its->disposition(),
            its->allowAttribute(), its->srcAttribute()})
        o.S(s);
    } else if (kind[0] == 'I') {
      auto* its = static_cast<InterventionReportBody*>(native);
      o.S(its->id());
      o.S(its->message());
    } else if (kind[0] == 'C') {
      auto* its = static_cast<CSPViolationReportBody*>(native);
      for (const String& s :
           {its->documentURL(), its->referrer(), its->blockedURL(),
            its->effectiveDirective(), its->originalPolicy(), its->sample(),
            its->urlHash(), its->evalHash(), its->disposition().AsString()})
        o.S(s);
      o.N(its->statusCode());
    } else {
      auto* its = static_cast<DeprecationReportBody*>(native);
      o.S(its->id());
      o.S(its->message());
      o.N(its->AnticipatedRemoval()
              ? its->AnticipatedRemoval()->InMillisecondsFSinceUnixEpoch()
              : -1.);
    }
    return true;
  }
  if (kind == "PresentationRequest") {
    auto* one = static_cast<PresentationRequest*>(native);
    auto* seen = (one->*Get(CastSeen())).Get();
    o.W(seen && g_keeping->ids.contains(static_cast<ScriptWrappable*>(
                    static_cast<EventTarget*>(seen)))
            ? static_cast<ScriptWrappable*>(static_cast<EventTarget*>(seen))
            : nullptr);
    for (const KURL& url : one->Urls())
      o.S(url.GetString());
    return true;
  }
  if (kind == "PresentationAvailability") {
    auto* one = static_cast<PresentationAvailability*>(
        static_cast<EventTarget*>(native));
    o.N(one->value());
    for (const KURL& url : one->Urls())
      o.S(url.GetString());
    return true;
  }
  if (kind == "KeyboardLayoutMap") {
    for (const auto& one : static_cast<KeyboardLayoutMap*>(native)->Map()) {
      o.S(one.key);
      o.S(one.value);
    }
    return true;
  }
  if (kind == "TimeRanges") {
    auto* one = static_cast<TimeRanges*>(native);
    for (unsigned n = 0; n < one->length(); ++n) {
      o.N(one->start(n, IGNORE_EXCEPTION));
      o.N(one->end(n, IGNORE_EXCEPTION));
    }
    return true;
  }
  if (kind == "IdleDeadline") {
    o.N(static_cast<IdleDeadline*>(native)->didTimeout());
    return true;
  }
  if (kind == "WakeLockSentinel") {
    auto* one =
        static_cast<WakeLockSentinel*>(static_cast<EventTarget*>(native));
    o.S(one->type().AsString());
    o.N(one->released());
    return true;
  }
  if (kind == "StylePropertyMapReadOnly") {
    auto* one = static_cast<ComputedStylePropertyMap*>(
        static_cast<StylePropertyMapReadOnly*>(native));
    static const void* const computed = *reinterpret_cast<const void* const*>(
        static_cast<ScriptWrappable*>(static_cast<StylePropertyMapReadOnly*>(
            MakeGarbageCollected<ComputedStylePropertyMap>(
                static_cast<Element*>(nullptr)))));
    if (*reinterpret_cast<const void* const*>(native) != computed)
      return false;
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>((one->*Get(StyleMapOf())).Get())));
    return true;
  }
  if (kind == "ValidityState" &&
      (static_cast<ValidityState*>(native)->*Get(ValidOf()))
          ->ToHTMLElement()
          .IsFormAssociatedCustomElement())
    return false;
  if (kind == "ValidityState") {
    ListedElement* its =
        (static_cast<ValidityState*>(native)->*Get(ValidOf())).Get();
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>(&its->ToHTMLElement())));
    return true;
  }
  if (kind == "TextTrackList") {
    auto* one = static_cast<TextTrackList*>(static_cast<EventTarget*>(native));
    for (unsigned n = 0; n < one->length(); ++n)
      if (one->AnonymousIndexedGetter(n)->TrackType() == TextTrack::kInBand)
        return false;
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(one->Owner())));
    return true;
  }
  if (kind == "TextTrack") {
    auto* one = static_cast<TextTrack*>(static_cast<EventTarget*>(native));
    if (one->TrackType() != TextTrack::kTrackElement)
      return false;
    o.S(one->mode().AsString());
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(
        static_cast<LoadableTextTrack*>(one)->TrackElement())));
    return true;
  }
  if (kind == "NodeList" || kind == "RadioNodeList") {
    auto* one = static_cast<NodeList*>(native);
    if (one->IsChildNodeList() || one->IsEmptyNodeList()) {
      o.N(-1);
      o.W(static_cast<ScriptWrappable*>(one->VirtualOwnerNode()));
      return true;
    }
    static const void* const named =
        *reinterpret_cast<const void* const*>(static_cast<ScriptWrappable*>(
            static_cast<NodeList*>(MakeGarbageCollected<NameNodeList>(
                *ToLocalDOMWindow(o.context)->document(), g_empty_atom))));
    if (*reinterpret_cast<const void* const*>(native) == named) {
      auto* its = static_cast<NameNodeList*>(one);
      o.N(-2);
      o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(&its->ownerNode())));
      o.S(its->*Get(NamedList()));
      return true;
    }
    if (auto* live = LiveList(one)) {
      if (live->GetType() == kLabelsNodeListType) {
        o.N(-3);
        o.W(static_cast<ScriptWrappable*>(
            static_cast<Node*>(&live->ownerNode())));
        return true;
      }
      if (live->GetType() == kRadioNodeListType ||
          live->GetType() == kRadioImgNodeListType) {
        o.N(live->GetType() == kRadioNodeListType ? -4 : -5);
        o.W(static_cast<ScriptWrappable*>(
            static_cast<Node*>(&live->ownerNode())));
        o.S(static_cast<RadioNodeList*>(live)->*Get(RadioName()));
        return true;
      }
      return false;
    }
    o.N(one->length());
    for (unsigned n = 0; n < one->length(); ++n)
      o.W(static_cast<ScriptWrappable*>(one->item(n)));
    return true;
  }
  if (kind == "CSSStyleDeclaration" || kind == "CSSStyleProperties") {
    static const void* const computed =
        *reinterpret_cast<const void* const*>(static_cast<ScriptWrappable*>(
            MakeGarbageCollected<CSSComputedStyleDeclaration>(
                static_cast<Element*>(nullptr))));
    if (*reinterpret_cast<const void* const*>(native) != computed)
      return false;
    auto* one = static_cast<CSSComputedStyleDeclaration*>(
        static_cast<CSSStyleDeclaration*>(native));
    const int part = one->*Get(CssPart());
    const char* name = part == kPseudoIdNone          ? ""
                       : part == kPseudoIdBefore      ? "::before"
                       : part == kPseudoIdAfter       ? "::after"
                       : part == kPseudoIdMarker      ? "::marker"
                       : part == kPseudoIdPlaceholder ? "::placeholder"
                       : part == kPseudoIdFirstLine   ? "::first-line"
                       : part == kPseudoIdFirstLetter ? "::first-letter"
                       : part == kPseudoIdBackdrop    ? "::backdrop"
                                                      : nullptr;
    if (!name)
      return false;
    o.W(static_cast<ScriptWrappable*>(
        static_cast<Node*>((one->*Get(CssOf())).Get())));
    o.S(name);
    return true;
  }
  if (kind == "MutationRecord") {
    auto* one = static_cast<MutationRecord*>(native);
    o.S(one->type());
    o.W(static_cast<ScriptWrappable*>(one->target()));
    o.S(one->oldValue());
    o.S(one->attributeName());
    o.S(one->attributeNamespace());
    if (one->type() == "childList")
      for (auto* list : {one->addedNodes(), one->removedNodes()}) {
        o.N(list->length());
        for (unsigned n = 0; n < list->length(); ++n)
          o.W(static_cast<ScriptWrappable*>(list->item(n)));
      }
    o.W(static_cast<ScriptWrappable*>(one->previousSibling()));
    o.W(static_cast<ScriptWrappable*>(one->nextSibling()));
    return true;
  }
  if (kind == "PerformanceServerTiming") {
    auto* one = static_cast<PerformanceServerTiming*>(native);
    o.S(one->name());
    o.N(one->duration());
    o.S(one->description());
    return true;
  }
  if (kind == "WebSocket") {
    auto* one = static_cast<DOMWebSocket*>(native);
    o.S(one->url());
    o.N(static_cast<int>(one->readyState()));
    return true;
  }
  if (kind == "CryptoKey") {
    SerializedScriptValue::SerializeOptions how;
    how.for_storage = SerializedScriptValue::kForStorage;
    auto value = SerializedScriptValue::Serialize(
        o.isolate, native->ToV8(ScriptState::ForCurrentRealm(o.isolate)), how,
        IGNORE_EXCEPTION);
    if (!value)
      return false;
    o.S(value->ToWireString());
    return true;
  }
  if (kind == "FetchLaterResult")
    return true;
  if (kind == "ResizeObserverSize") {
    auto* one = static_cast<ResizeObserverSize*>(native);
    o.N(one->inlineSize());
    o.N(one->blockSize());
    return true;
  }
  if (kind == "ResizeObserverEntry") {
    auto* one = static_cast<ResizeObserverEntry*>(native);
    auto* r = one->contentRect();
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(one->target())));
    o.N(r->x());
    o.N(r->y());
    o.N(r->width());
    o.N(r->height());
    for (const auto* all : {&one->contentBoxSize(), &one->borderBoxSize(),
                            &one->devicePixelContentBoxSize()}) {
      o.N(all->size());
      for (const auto& part : *all) {
        o.N(part->inlineSize());
        o.N(part->blockSize());
      }
    }
    return true;
  }
  if (kind == "IntersectionObserverEntry") {
    auto* one = static_cast<IntersectionObserverEntry*>(native);
    const auto& where = one->GetGeometry();
    if (!one->target())
      return false;
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(one->target())));
    o.N(one->time());
    for (const gfx::RectF& r : {where.*Get(WhereOne()), where.*Get(WhereBoth()),
                                where.*Get(WhereRoot())}) {
      o.N(r.x());
      o.N(r.y());
      o.N(r.width());
      o.N(r.height());
    }
    o.N(where.*Get(WhereMuch()));
    o.N(where.*Get(WhereLevel()));
    o.N((where.*Get(WhereHow())).ToEnumBitmask());
    return true;
  }
  auto* entry = static_cast<PerformanceEntry*>(native);
  auto base = [&] {
    o.S(entry->name());
    o.N(entry->*Get(EntryStart()));
    o.N(entry->*Get(EntryLong()));
    auto& paint = entry->*Get(EntryPaint());
    o.N(paint.has_value());
    o.N(paint ? paint->paint_time : 0);
    o.N(paint ? paint->presentation_time : 0);
  };
  if (kind == "PerformancePaintTiming" || kind == "VisibilityStateEntry") {
    base();
    return true;
  }
  if (kind == "PerformanceElementTiming") {
    base();
    auto* one = static_cast<PerformanceElementTiming*>(entry);
    auto* r = one->intersectionRect();
    o.S(one->url());
    for (double n :
         {r->x(), r->y(), r->width(), r->height(), one->loadTime(),
          one->renderTime(), static_cast<double>(one->naturalWidth()),
          static_cast<double>(one->naturalHeight())})
      o.N(n);
    o.S(one->identifier());
    o.S(one->id());
    Element* element = one->element();
    if (element && !g_keeping->ids.contains(static_cast<ScriptWrappable*>(
                       static_cast<Node*>(element))))
      element = nullptr;
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(element)));
    return true;
  }
  if (kind == "LargestContentfulPaint") {
    base();
    auto* one = static_cast<LargestContentfulPaint*>(entry);
    o.N(one->size());
    o.N(one->loadTime());
    o.S(one->id());
    o.S(one->url());
    Element* element = one->element();
    if (element && !g_keeping->ids.contains(static_cast<ScriptWrappable*>(
                       static_cast<Node*>(element))))
      element = nullptr;
    o.W(static_cast<ScriptWrappable*>(static_cast<Node*>(element)));
    return true;
  }
  if (kind == "LayoutShiftAttribution") {
    auto* one = static_cast<LayoutShiftAttribution*>(native);
    Node* node = one->node();
    if (node && !g_keeping->ids.contains(static_cast<ScriptWrappable*>(node)))
      node = nullptr;
    o.W(static_cast<ScriptWrappable*>(node));
    for (DOMRectReadOnly* r : {one->previousRect(), one->currentRect()}) {
      o.N(r->x());
      o.N(r->y());
      o.N(r->width());
      o.N(r->height());
    }
    return true;
  }
  if (kind == "PerformanceEventTiming") {
    base();
    auto* one = static_cast<PerformanceEventTiming*>(entry);
    o.S(one->entryType());
    o.N(one->processingStart());
    o.N(one->processingEnd());
    o.N(one->cancelable());
    o.S(one->*Get(TimingWhere()));
    const auto& its = one->*Get(TimingAct());
    o.N(its.has_value());
    o.N(its ? its->web_exposed_id : 0);
    o.N(its ? its->non_web_exposed_id : 0);
    Node* node = one->target();
    if (node && !g_keeping->ids.contains(static_cast<ScriptWrappable*>(node)))
      node = nullptr;
    o.W(static_cast<ScriptWrappable*>(node));
    return true;
  }
  if (kind == "LayoutShift") {
    base();
    auto* one = static_cast<LayoutShift*>(entry);
    o.N(one->value());
    o.N(one->hadRecentInput());
    o.N(one->lastInputTime());
    v8::LocalVector<v8::Value> all(o.isolate);
    for (auto& part : one->*Get(ShiftSources()))
      all.push_back(KeepSub("LayoutShiftAttribution", part, o));
    o.L(all);
    return true;
  }
  if (kind == "PerformanceLongTaskTiming") {
    base();
    auto part = static_cast<PerformanceLongTaskTiming*>(entry)->attribution();
    if (part.size() != 1)
      return false;
    o.S(part[0]->containerType());
    o.S(part[0]->containerSrc());
    o.S(part[0]->containerId());
    o.S(part[0]->containerName());
    return true;
  }
  if (kind == "TaskAttributionTiming") {
    base();
    auto* one = static_cast<TaskAttributionTiming*>(entry);
    o.S(one->containerType());
    o.S(one->containerSrc());
    o.S(one->containerId());
    o.S(one->containerName());
    return true;
  }
  if (kind == "PerformanceMeasure") {
    base();
    auto& detail =
        static_cast<PerformanceMeasure*>(entry)->*Get(MeasureDetail());
    o.S(detail ? detail->ToWireString() : String());
    return true;
  }
  if (kind == "PerformanceScriptTiming") {
    base();
    auto* one = static_cast<PerformanceScriptTiming*>(entry);
    auto* info = (one->*Get(ScriptInfo())).Get();
    auto& from = info->GetSourceLocation();
    o.N(static_cast<int>(info->GetInvokerType()));
    o.T(info->StartTime());
    o.T(info->ExecutionStartTime());
    o.T(info->EndTime());
    o.N(info->StyleDuration().InMicrosecondsF());
    o.N(info->LayoutDuration().InMicrosecondsF());
    o.N(info->PauseDuration().InMicrosecondsF());
    o.S(from.url);
    o.S(from.function_name);
    o.N(from.char_position);
    o.N(from.line_number);
    o.N(from.column_number);
    o.S(info->ClassLikeName());
    o.S(info->PropertyLikeName());
    o.N(static_cast<int>(one->*Get(ScriptWhose())));
    return true;
  }
  if (kind == "PerformanceLongAnimationFrameTiming") {
    base();
    auto* one = static_cast<PerformanceLongAnimationFrameTiming*>(entry);
    o.N(one->*Get(LoafRender()));
    o.N(one->*Get(LoafStyle()));
    o.N(one->*Get(LoafFirst()));
    o.N(one->*Get(LoafBlock()));
    o.N(one->*Get(LoafStyleLong()));
    o.N(one->*Get(LoafLayoutLong()));
    v8::LocalVector<v8::Value> all(o.isolate);
    for (auto& part : one->*Get(LoafScripts()))
      all.push_back(KeepSub("PerformanceScriptTiming", part, o));
    o.L(all);
    return true;
  }
  if (kind == "PerformanceResourceTiming" ||
      kind == "PerformanceNavigationTiming") {
    base();
    auto* one = static_cast<PerformanceResourceTiming*>(entry);
    o.S(one->*Get(ResKind()));
    o.N((one->*Get(ResZero())).since_origin().InMicroseconds());
    auto info = (one->*Get(ResInfo())).Clone();
    for (String* words :
         {&info->name, &info->alpn_negotiated_protocol, &info->connection_info,
          &info->content_type, &info->content_encoding})
      if (words->IsNull())
        *words = g_empty_string;
    if (info->timing && !info->timing->connect_timing)
      info->timing->connect_timing =
          network::mojom::blink::LoadTimingInfoConnectTiming::New();
    auto bytes = mojom::blink::ResourceTimingInfo::Serialize(&info);
    o.S(Bytes(bytes));
    o.N(kind == "PerformanceNavigationTiming"
            ? static_cast<int>(static_cast<PerformanceNavigationTiming*>(entry)
                                   ->*Get(NavKind()))
            : 0);
    return true;
  }
  return false;
}

ScriptWrappable* OpenKind(std::string_view kind,
                          LocalDOMWindow* window,
                          Bag& o) {
  if (kind == "TrustedHTML")
    return MakeGarbageCollected<TrustedHTML>(o.S());
  if (kind == "TrustedScript")
    return MakeGarbageCollected<TrustedScript>(o.S());
  if (kind == "TrustedScriptURL")
    return MakeGarbageCollected<TrustedScriptURL>(o.S());
  if (kind == "XMLHttpRequest") {
    auto* one = XMLHttpRequest::Create(window);
    const int state = o.N();
    if (state == -2) {
      const String url = o.S();
      const AtomicString method = o.A();
      one->open(method, url, true, String(), String(), ASSERT_NO_EXCEPTION);
      auto& what = one->*Get(ReqKind());
      what = static_cast<std::remove_reference_t<decltype(what)>>(
          static_cast<int>(o.N()));
      one->*Get(ReqSigned()) = o.N();
      one->setTimeout(o.N(), ASSERT_NO_EXCEPTION);
      for (int n = o.N(); n > 0; --n) {
        const AtomicString name = o.A();
        (one->*Get(ReqHeads())).Set(name, o.A());
      }
      return one;
    }
    if (state < 0) {
      one->*Get(ReqState()) = XMLHttpRequest::kDone;
      one->*Get(ReqError()) = true;
      one->*Get(ReqUrl()) = KURL(o.S());
      one->*Get(ReqMethod()) = o.A();
      auto& what = one->*Get(ReqKind());
      what = static_cast<std::remove_reference_t<decltype(what)>>(
          static_cast<int>(o.N()));
      DroppedSockets().insert(one);
      return one;
    }
    one->*Get(ReqState()) = static_cast<XMLHttpRequest::State>(state);
    one->*Get(ReqUrl()) = KURL(o.S());
    one->*Get(ReqMethod()) = o.A();
    auto& what = one->*Get(ReqKind());
    what = static_cast<std::remove_reference_t<decltype(what)>>(
        static_cast<int>(o.N()));
    one->*Get(ReqError()) = o.N();
    one->*Get(ReqSigned()) = o.N();
    one->*Get(ReqLong()) = o.N();
    (one->*Get(ReqText())).Append(o.S());
    ResourceResponse reply{KURL(o.S())};
    reply.SetHttpStatusCode(o.N());
    reply.SetHttpStatusText(o.A());
    reply.SetMimeType(o.A());
    for (int n = o.N(); n > 0; --n) {
      const AtomicString name = o.A();
      reply.SetHttpHeaderField(name, o.A());
    }
    one->*Get(ReqReply()) = reply;
    if (const String raw = o.S(); !raw.IsNull()) {
      Vector<char> bytes;
      for (unsigned n = 0; n < raw.length(); ++n)
        bytes.push_back(raw[n]);
      one->*Get(ReqBytes()) = SharedBuffer::Create(bytes);
    }
    return one;
  }
  if (kind == "OffscreenCanvas") {
    const double w = o.N(), h = o.N();
    return static_cast<EventTarget*>(MakeGarbageCollected<OffscreenCanvas>(
        window, gfx::Size(w, h), 0, 0, kInvalidDOMNodeId));
  }
  if (kind == "Report") {
    const String type = o.S(), url = o.S();
    return MakeGarbageCollected<Report>(type, url,
                                        static_cast<ReportBody*>(o.W()));
  }
  if (kind.ends_with("ReportBody")) {
    const String file = o.S();
    const double line = o.N(), column = o.N();
    LocationReportBody* one = nullptr;
    if (kind[0] == 'P') {
      String s[5];
      for (String& each : s)
        each = o.S();
      auto* its = MakeGarbageCollected<PermissionsPolicyViolationReportBody>(
          s[0], s[1], s[2], s[3], s[4], window);
      const_cast<String&>(its->message()) = s[1];
      one = its;
    } else if (kind[0] == 'I') {
      const String id = o.S(), words = o.S();
      one = MakeGarbageCollected<InterventionReportBody>(id, words, window);
    } else if (kind[0] == 'C') {
      auto* how = SecurityPolicyViolationEventInit::Create();
      String s[9];
      for (String& each : s)
        each = o.S();
      how->setDocumentURI(s[0]);
      how->setReferrer(s[1]);
      how->setBlockedURI(s[2]);
      how->setEffectiveDirective(s[3]);
      how->setViolatedDirective(s[3]);
      how->setOriginalPolicy(s[4]);
      how->setSample(s[5]);
      if (!s[6].IsNull())
        how->setUrlHash(s[6]);
      if (!s[7].IsNull())
        how->setEvalHash(s[7]);
      how->setDisposition(
          s[8] == "report"
              ? V8SecurityPolicyViolationEventDisposition::Enum::kReport
              : V8SecurityPolicyViolationEventDisposition::Enum::kEnforce);
      how->setStatusCode(static_cast<uint16_t>(o.N()));
      how->setSourceFile(file);
      how->setLineNumber(line < 0 ? 0 : line);
      how->setColumnNumber(column < 0 ? 0 : column);
      one = MakeGarbageCollected<CSPViolationReportBody>(*how);
    } else {
      const String id = o.S(), words = o.S();
      const double gone = o.N();
      one = MakeGarbageCollected<DeprecationReportBody>(
          id,
          gone < 0 ? std::nullopt
                   : std::make_optional(
                         base::Time::FromMillisecondsSinceUnixEpoch(gone)),
          words, window);
    }
    const_cast<String&>(one->sourceFile()) = file;
    const_cast<std::optional<uint32_t>&>(one->*Get(ToldLine())) =
        line < 0 ? std::nullopt
                 : std::make_optional(static_cast<uint32_t>(line));
    const_cast<std::optional<uint32_t>&>(one->*Get(ToldColumn())) =
        column < 0 ? std::nullopt
                   : std::make_optional(static_cast<uint32_t>(column));
    return one;
  }
  if (kind == "PresentationRequest" || kind == "PresentationAvailability") {
    ScriptWrappable* seen = nullptr;
    bool there = false;
    if (kind == "PresentationRequest")
      seen = o.W();
    else
      there = o.N();
    Vector<KURL> urls;
    while (o.at < o.data->Length())
      urls.push_back(KURL(o.S()));
    if (kind == "PresentationAvailability")
      return static_cast<EventTarget*>(
          PresentationAvailability::Take(window, urls, there));
    auto* one = MakeGarbageCollected<PresentationRequest>(window, urls);
    if (seen)
      one->*Get(CastSeen()) = static_cast<PresentationAvailability*>(
          static_cast<EventTarget*>(seen));
    return static_cast<EventTarget*>(one);
  }
  if (kind == "KeyboardLayoutMap") {
    HashMap<String, String> all;
    while (o.at < o.data->Length()) {
      const String key = o.S();
      all.Set(key, o.S());
    }
    return MakeGarbageCollected<KeyboardLayoutMap>(all);
  }
  if (kind == "TimeRanges") {
    auto* one = MakeGarbageCollected<TimeRanges>();
    while (o.at < o.data->Length()) {
      const double from = o.N();
      one->Add(from, o.N());
    }
    return one;
  }
  if (kind == "NavigationHistoryEntry") {
    const String key = o.S(), id = o.S(), url = o.S();
    const int64_t step = static_cast<int64_t>(o.N());
    const bool has = o.N();
    const String state = o.S();
    NavigationHistoryEntry* one =
        window->navigation()->GetExistingEntryFor(key, id);
    if (auto* came = window->navigation()->activation(); !one && came)
      for (NavigationHistoryEntry* its : {came->entry(), came->from()})
        if (its && its->key() == key && its->id() == id)
          one = its;
    return static_cast<EventTarget*>(
        one ? one
            : MakeGarbageCollected<NavigationHistoryEntry>(
                  window, key, id, KURL(url), step,
                  has ? SerializedScriptValue::Create(state) : nullptr));
  }
  if (kind == "PerformanceTimingConfidence") {
    const double rate = o.N();
    return MakeGarbageCollected<PerformanceTimingConfidence>(
        rate, V8PerformanceTimingConfidenceValue(
                  static_cast<V8PerformanceTimingConfidenceValue::Enum>(
                      static_cast<int>(o.N()))));
  }
  if (kind == "IdleDeadline")
    return MakeGarbageCollected<IdleDeadline>(
        base::TimeTicks::Now(), false,
        o.N() ? IdleDeadline::CallbackType::kCalledByTimeout
              : IdleDeadline::CallbackType::kCalledWhenIdle);
  if (kind == "WakeLockSentinel") {
    const String how = o.S();
    const bool over = o.N();
    auto* one = MakeGarbageCollected<WakeLockSentinel>(
        ScriptState::ForCurrentRealm(o.isolate),
        V8WakeLockType::Create(how)->AsEnum(), nullptr);
    if (!over)
      window->GetTaskRunner(TaskType::kInternalDefault)
          ->PostDelayedTask(FROM_HERE,
                            BindOnce(
                                [](WakeLockSentinel* one) {
                                  one->DispatchEvent(*Event::Create(
                                      event_type_names::kRelease));
                                },
                                WrapPersistent(one)),
                            base::Milliseconds(400));
    return static_cast<EventTarget*>(one);
  }
  if (kind == "StylePropertyMapReadOnly")
    return ElementComputedStyleMap::computedStyleMap(
        *To<Element>(static_cast<Node*>(o.W())));
  if (kind == "ValidityState") {
    auto* its = ListedElement::From(*To<Element>(static_cast<Node*>(o.W())));
    return its ? its->validity() : nullptr;
  }
  if (kind == "TextTrackList")
    return static_cast<EventTarget*>(
        To<HTMLMediaElement>(static_cast<Node*>(o.W()))->textTracks());
  if (kind == "TextTrack") {
    const String how = o.S();
    auto* one = To<HTMLTrackElement>(static_cast<Node*>(o.W()))->track();
    if (auto mode = V8TextTrackMode::Create(how))
      one->setMode(*mode);
    return static_cast<EventTarget*>(one);
  }
  if (kind == "NodeList" || kind == "RadioNodeList") {
    const int count = o.N();
    if (count == -2) {
      auto* root = To<ContainerNode>(static_cast<Node*>(o.W()));
      return root->getElementsByName(o.A());
    }
    if (count == -3)
      return To<HTMLElement>(static_cast<Node*>(o.W()))->labels();
    if (count < -3) {
      auto* root = To<ContainerNode>(static_cast<Node*>(o.W()));
      return MakeGarbageCollected<RadioNodeList>(
          *root, count == -4 ? kRadioNodeListType : kRadioImgNodeListType,
          o.A());
    }
    if (count < 0)
      return static_cast<Node*>(o.W())->childNodes();
    HeapVector<Member<Node>> all;
    for (int n = 0; n < count; ++n)
      all.push_back(static_cast<Node*>(o.W()));
    return StaticNodeList::Adopt(all);
  }
  if (kind == "CSSStyleDeclaration" || kind == "CSSStyleProperties") {
    auto* on = static_cast<Element*>(static_cast<Node*>(o.W()));
    return MakeGarbageCollected<CSSComputedStyleDeclaration>(on, false, o.S());
  }
  if (kind == "MutationRecord") {
    const String type = o.S();
    Node* target = static_cast<Node*>(o.W());
    const String old = o.S();
    const AtomicString name = o.A(), space = o.A();
    if (type == "attributes")
      return MutationRecord::CreateAttributes(
          target, QualifiedName(g_null_atom, name, space), AtomicString(old));
    if (type == "characterData")
      return MutationRecord::CreateCharacterData(To<CharacterData>(target),
                                                 old);
    HeapVector<Member<Node>> in, out;
    for (auto* list : {&in, &out})
      for (int n = o.N(); n > 0; --n)
        list->push_back(static_cast<Node*>(o.W()));
    Node* before = static_cast<Node*>(o.W());
    Node* after = static_cast<Node*>(o.W());
    return MutationRecord::CreateChildList(target, StaticNodeList::Adopt(in),
                                           StaticNodeList::Adopt(out), before,
                                           after);
  }
  if (kind == "PerformanceServerTiming") {
    const String name = o.S();
    const double lasts = o.N();
    return MakeGarbageCollected<PerformanceServerTiming>(name, lasts, o.S());
  }
  if (kind == "WebSocket") {
    auto* one = MakeGarbageCollected<DOMWebSocket>(window);
    auto& common = one->*Get(SocketCommon());
    common.*Get(SocketUrl()) = KURL(o.S());
    common.*Get(SocketState()) = WebSocketCommon::State::kClosed;
    if (o.N() != 3)
      DroppedSockets().insert(one);
    return one;
  }
  if (kind == "CryptoKey")
    return Behind(o.isolate,
                  SerializedScriptValue::Create(o.S())->Deserialize(o.isolate));
  if (kind == "FetchLaterResult") {
    auto* one = MakeGarbageCollected<FetchLaterResult>();
    one->SetActivated(true);
    return one;
  }
  if (kind == "ElementInternals") {
    auto* on = To<HTMLElement>(static_cast<Node*>(o.W()));
    on->SetDidAttachInternals();
    auto& one = on->EnsureElementInternals();
    for (int n = o.N(); n > 0; --n) {
      const AtomicString name = o.A();
      (one.*Get(InsideSaid())).Set(QualifiedName(name), o.A());
    }
    return &one;
  }
  if (kind == "ResizeObserverSize") {
    const double a = o.N();
    return ResizeObserverSize::Create(a, o.N());
  }
  if (kind == "ResizeObserverEntry") {
    auto* one = MakeGarbageCollected<ResizeObserverEntry>(
        static_cast<Element*>(static_cast<Node*>(o.W())));
    double r[4];
    for (double& n : r)
      n = o.N();
    one->*Get(SizedRect()) = DOMRectReadOnly::Create(r[0], r[1], r[2], r[3]);
    auto list = [&] {
      HeapVector<Member<ResizeObserverSize>> all;
      for (int n = o.N(); n > 0; --n) {
        const double a = o.N();
        all.push_back(ResizeObserverSize::Create(a, o.N()));
      }
      return MakeGarbageCollected<FrozenArray<ResizeObserverSize>>(
          std::move(all));
    };
    one->*Get(SizedIn()) = list();
    one->*Get(SizedOut()) = list();
    one->*Get(SizedDots()) = list();
    return one;
  }
  if (kind == "IntersectionObserverEntry") {
    auto* target = static_cast<Element*>(static_cast<Node*>(o.W()));
    const double when = o.N();
    std::optional<IntersectionGeometry::RootGeometry> root;
    IntersectionGeometry where(nullptr, *target, {}, {0.f}, {}, {},
                               IntersectionGeometry::Flags(), root);
    for (gfx::RectF* r : {&(where.*Get(WhereOne())), &(where.*Get(WhereBoth())),
                          &(where.*Get(WhereRoot()))}) {
      double n[4];
      for (double& one : n)
        one = o.N();
      *r = gfx::RectF(n[0], n[1], n[2], n[3]);
    }
    where.*Get(WhereMuch()) = o.N();
    where.*Get(WhereLevel()) = o.N();
    where.*Get(WhereHow()) =
        IntersectionGeometry::Flags::FromEnumBitmask(o.N());
    return MakeGarbageCollected<IntersectionObserverEntry>(where, when, target);
  }
  if (kind == "LayoutShiftAttribution") {
    Node* node = static_cast<Node*>(o.W());
    double r[8];
    for (double& n : r)
      n = o.N();
    return LayoutShiftAttribution::Create(
        node, DOMRectReadOnly::Create(r[0], r[1], r[2], r[3]),
        DOMRectReadOnly::Create(r[4], r[5], r[6], r[7]), window);
  }
  const AtomicString name = o.A();
  const double start = o.N(), lasts = o.N();
  const bool painted = o.N();
  DOMPaintTimingInfo paint{o.N(), o.N()};
  PerformanceEntry* entry = nullptr;
  if (kind == "PerformancePaintTiming")
    entry = MakeGarbageCollected<PerformancePaintTiming>(
        name == "first-paint"
            ? PerformancePaintTiming::PaintType::kFirstPaint
            : PerformancePaintTiming::PaintType::kFirstContentfulPaint,
        paint, window, 1);
  else if (kind == "VisibilityStateEntry")
    entry = MakeGarbageCollected<VisibilityStateEntry>(name, start, window, 1);
  else if (kind == "PerformanceElementTiming") {
    const String url = o.S();
    double n[8];
    for (double& each : n)
      each = o.N();
    const AtomicString called = o.A(), id = o.A();
    auto* one = MakeGarbageCollected<PerformanceElementTiming>(
        name, url, gfx::RectF(n[0], n[1], n[2], n[3]), n[4], called, n[6], n[7],
        id, static_cast<Element*>(static_cast<Node*>(o.W())), window);
    one->*Get(ShownAt()) = n[5];
    entry = one;
  } else if (kind == "LargestContentfulPaint") {
    const double size = o.N(), load = o.N();
    const AtomicString id = o.A();
    const String url = o.S();
    entry = MakeGarbageCollected<LargestContentfulPaint>(
        size, load, id, url, static_cast<Element*>(static_cast<Node*>(o.W())),
        window);
  } else if (kind == "LayoutShift") {
    const double value = o.N();
    const bool input = o.N();
    const double when = o.N();
    auto all = o.L();
    LayoutShift::AttributionList parts;
    for (uint32_t n = 0; n < all->Length(); ++n)
      parts.push_back(static_cast<LayoutShiftAttribution*>(
          OpenSub("LayoutShiftAttribution", window,
                  all->Get(o.context, n).ToLocalChecked(), o)));
    entry = LayoutShift::Create(start, value, input, when, std::move(parts),
                                window, 1);
  } else if (kind == "PerformanceLongTaskTiming") {
    const AtomicString a = o.A(), b = o.A(), c = o.A(), d = o.A();
    entry = MakeGarbageCollected<PerformanceLongTaskTiming>(
        start, lasts, name, a, b, c, d, window, 1);
  } else if (kind == "PerformanceEventTiming") {
    const AtomicString type = o.A();
    const double from = o.N(), to = o.N();
    const bool stops = o.N();
    const AtomicString where = o.A();
    const bool act = o.N();
    const uint64_t id = o.N(), offset = o.N();
    auto* one = MakeGarbageCollected<PerformanceEventTiming>(
        name, type, PerformanceEventTiming::EventTimingReportingInfo(), stops,
        window, 1,
        act ? std::optional<PerformanceTimelineEntryIdInfo>(
                  PerformanceTimelineEntryIdInfo{id, offset})
            : std::nullopt);
    const_cast<double&>(
        static_cast<PerformanceEntry*>(one)->*Get(EntryStart())) = start;
    const_cast<double&>(
        static_cast<PerformanceEntry*>(one)->*Get(EntryLong())) = lasts;
    one->*Get(TimingFrom()) = from;
    one->*Get(TimingTo()) = to;
    one->*Get(TimingWhere()) = where;
    (one->*Get(TimingOn())) = static_cast<Node*>(o.W());
    entry = one;
  } else if (kind == "TaskAttributionTiming") {
    const AtomicString a = o.A(), b = o.A(), c = o.A(), d = o.A();
    entry = MakeGarbageCollected<TaskAttributionTiming>(name, a, b, c, d,
                                                        window, 1);
  } else if (kind == "PerformanceMeasure") {
    const String detail = o.S();
    entry = MakeGarbageCollected<PerformanceMeasure>(
        ScriptState::ForCurrentRealm(o.isolate), name, start, start + lasts,
        detail.IsNull() ? nullptr : SerializedScriptValue::Create(detail),
        ASSERT_NO_EXCEPTION, window, 1);
  } else if (kind == "PerformanceScriptTiming") {
    const auto type =
        static_cast<ScriptTimingInfo::InvokerType>(static_cast<int>(o.N()));
    const base::TimeTicks a = o.T(), b = o.T(), c = o.T();
    const double style = o.N(), layout = o.N(), pause = o.N();
    auto* info = MakeGarbageCollected<ScriptTimingInfo>(
        window, type, a, b, c, base::Microseconds(style),
        base::Microseconds(layout));
    info->SetPauseDuration(base::Microseconds(pause));
    ScriptTimingInfo::ScriptSourceLocation from;
    from.url = o.S();
    from.function_name = o.S();
    from.char_position = o.N();
    from.line_number = o.N();
    from.column_number = o.N();
    info->SetSourceLocation(from);
    info->SetClassLikeName(o.A());
    info->SetPropertyLikeName(o.A());
    auto* one = MakeGarbageCollected<PerformanceScriptTiming>(
        info, base::TimeTicks::Now() - base::Seconds(1), false, window, 1);
    one->*Get(ScriptWhose()) =
        static_cast<V8ScriptWindowAttribution::Enum>(static_cast<int>(o.N()));
    entry = one;
  } else if (kind == "PerformanceLongAnimationFrameTiming") {
    auto* one = MakeGarbageCollected<PerformanceLongAnimationFrameTiming>(
        lasts, start,
        MakeGarbageCollected<AnimationFrameTimingInfo>(base::TimeTicks::Now()),
        base::TimeTicks::Now() - base::Seconds(1), false, window, nullptr, 1);
    Set(one, LoafRender(), o.N());
    Set(one, LoafStyle(), o.N());
    Set(one, LoafFirst(), o.N());
    Set(one, LoafBlock(), o.N());
    Set(one, LoafStyleLong(), o.N());
    Set(one, LoafLayoutLong(), o.N());
    auto all = o.L();
    auto& parts = one->*Get(LoafScripts());
    parts.clear();
    for (uint32_t n = 0; n < all->Length(); ++n)
      parts.push_back(static_cast<PerformanceScriptTiming*>(
          OpenSub("PerformanceScriptTiming", window,
                  all->Get(o.context, n).ToLocalChecked(), o)));
    entry = one;
  } else if (kind == "PerformanceResourceTiming" ||
             kind == "PerformanceNavigationTiming") {
    const AtomicString by = o.A();
    const double zero = o.N();
    const String text = o.S();
    const int opened = o.N();
    Vector<uint8_t> bytes;
    for (unsigned n = 0; n < text.length(); ++n)
      bytes.push_back(text[n]);
    mojom::blink::ResourceTimingInfoPtr info;
    if (!mojom::blink::ResourceTimingInfo::Deserialize(bytes, &info)) {
      info = mojom::blink::ResourceTimingInfo::New();
      info->name = name;
      info->start_time = base::TimeTicks() + base::Microseconds(zero) +
                         base::Milliseconds(start);
      info->response_end = info->start_time + base::Milliseconds(lasts);
    }

    if (kind == "PerformanceNavigationTiming") {
      auto* one = MakeGarbageCollected<PerformanceNavigationTiming>(
          *window, std::move(info),
          base::TimeTicks() + base::Microseconds(zero), 1);
      Set(one, NavKind(), static_cast<WebNavigationType>(opened));
      entry = one;
    } else
      entry = MakeGarbageCollected<PerformanceResourceTiming>(
          std::move(info), by, base::TimeTicks() + base::Microseconds(zero),
          false, window, 1);
  }
  if (entry) {
    Set(entry, EntryName(), name);
    Set(entry, EntryStart(), start);
    Set(entry, EntryLong(), lasts);
    if (painted)
      entry->*Get(EntryPaint()) = paint;
  }
  return entry;
}

int g_calm = 0;

struct FontOf final : GarbageCollected<FontOf> {
  String source;
  std::string bytes;
  bool lost = false;
  void Trace(Visitor*) const {}
};
using FontList = GCedHeapHashMap<WeakMember<FontFace>, Member<FontOf>>;
using CacheList = GCedHeapHashMap<WeakMember<Cache>, String>;
FontList& FontSources() {
  static base::NoDestructor<Persistent<FontList>> all(
      MakeGarbageCollected<FontList>());
  return **all;
}
CacheList& CacheNames() {
  static base::NoDestructor<Persistent<CacheList>> all(
      MakeGarbageCollected<CacheList>());
  return **all;
}
std::map<int64_t, String>& CachesAsked() {
  static base::NoDestructor<std::map<int64_t, String>> all;
  return *all;
}
constexpr size_t kLargestFont = 4 << 20;

void DoCall(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const std::string kind = *v8::String::Utf8Value(isolate, info[0]);
  LocalDOMWindow* window = ToLocalDOMWindow(context);
  if (kind == "peer") {
    auto* port = static_cast<MessagePort*>(Behind(isolate, info[1]));
    if (port->*Get(PortOff()))
      return info.GetReturnValue().Set(0);
    MessagePort* other = (port->*Get(PortOther())).Get();
    return info.GetReturnValue().Set(
        other ? static_cast<ScriptWrappable*>(static_cast<EventTarget*>(other))
                    ->ToV8(ScriptState::ForCurrentRealm(isolate))
              : v8::Null(isolate).As<v8::Value>());
  }
  if (kind == "sources") {
    auto* one = static_cast<AbortSignal*>(Behind(isolate, info[1]));
    if (one->GetSignalType() != AbortSignal::SignalType::kComposite)
      return;
    v8::LocalVector<v8::Value> all(isolate);
    for (AbortSignal* its : static_cast<DependentSignalCompositionManager*>(
                                (one->*Get(StopParts())).Get())
                                ->GetSourceSignals()) {
      ScriptWrappable* native = static_cast<EventTarget*>(its);
      if (!g_keeping->ids.contains(native))
        return;
      all.push_back(native->ToV8(ScriptState::ForCurrentRealm(isolate)));
    }
    return info.GetReturnValue().Set(
        v8::Array::New(isolate, all.data(), all.size()));
  }
  if (kind == "late") {
    WhenAwake(ConvertToBaseOnceCallback(CrossThreadBindOnce(
        [](AbortSignal* signal) {
          signal->GetExecutionContext()
              ->GetTaskRunner(TaskType::kInternalDefault)
              ->PostDelayedTask(
                  FROM_HERE,
                  BindOnce(
                      [](AbortSignal* signal) {
                        auto* window = DynamicTo<LocalDOMWindow>(
                            signal->GetExecutionContext());
                        auto* global = DynamicTo<WorkerGlobalScope>(
                            signal->GetExecutionContext());
                        ScriptState* state =
                            window && window->GetFrame()
                                ? ToScriptStateForMainWorld(window->GetFrame())
                            : global && global->ScriptController()
                                ? global->ScriptController()->GetScriptState()
                                : nullptr;
                        if (state && state->ContextIsValid() &&
                            !signal->aborted())
                          (signal->*Get(SignalLate()))(state);
                      },
                      WrapPersistent(signal)),
                  base::Seconds(1));
        },
        WrapCrossThreadPersistent(
            static_cast<AbortSignal*>(Behind(isolate, info[1]))))));
    return info.GetReturnValue().Set(info[1]);
  }
  if (kind == "signal")
    return info.GetReturnValue().Set(static_cast<int>(
        static_cast<AbortSignal*>(Behind(isolate, info[1]))->*Get(StopKind())));
  if (kind == "depth")
    return info.GetReturnValue().Set(static_cast<int>(
        (static_cast<BaseRenderingContext2D*>(
             static_cast<CanvasRenderingContext2D*>(Behind(isolate, info[1])))
             ->*Get(BrushStack()))
            .size()));
  if (kind == "bytes") {
    auto at = Read().find(Behind(isolate, info[1]));
    return at == Read().end()
               ? info.GetReturnValue().SetNull()
               : info.GetReturnValue().Set(V8String(isolate, at->second));
  }
  if (kind == "picture") {
    auto* canvas = static_cast<HTMLCanvasElement*>(
        static_cast<Node*>(Behind(isolate, info[1])));
    if (info.Length() > 2) {
      canvas->SetOriginTainted();
      return;
    }
    v8::Local<v8::Value> both[] = {
        V8String(isolate,
                 (canvas->*Get(CanvasUrl()))("image/png", 1, kBackBuffer)),
        v8::Boolean::New(isolate, canvas->OriginClean())};
    return info.GetReturnValue().Set(v8::Array::New(isolate, both, 2));
  }
  if (kind == "reply") {
    auto* reply =
        static_cast<Response*>(Behind(isolate, info[1]))->GetResponse();
    if (info.Length() == 2) {
      v8::LocalVector<v8::Value> all(isolate);
      all.push_back(
          v8::Int32::New(isolate, static_cast<int>(reply->*Get(ReplyKind()))));
      all.push_back(v8::Int32::New(isolate, reply->*Get(ReplyStatus())));
      for (const KURL& url : reply->UrlList())
        all.push_back(V8String(isolate, url.GetString()));
      return info.GetReturnValue().Set(
          v8::Array::New(isolate, all.data(), all.size()));
    }
    Bag o{isolate, context, info[2].As<v8::Array>(), v8::Array::New(isolate)};
    reply->*Get(ReplyKind()) =
        static_cast<network::mojom::FetchResponseType>(static_cast<int>(o.N()));
    reply->*Get(ReplyStatus()) = o.N();
    Vector<KURL> urls;
    while (o.at < o.data->Length())
      urls.push_back(KURL(o.S()));
    reply->SetURLList(urls);
    return;
  }
  if (kind == "why") {
    return;
  }
  if (kind == "worker") {
    auto& all = WorkersOf();
    auto* one = static_cast<DedicatedWorker*>(
        static_cast<EventTarget*>(Behind(isolate, info[1])));
    return info.GetReturnValue().Set(
        static_cast<int>(std::ranges::find(all, one) - all.begin()));
  }
  if (kind == "worker next") {
    SetNextWorker(info[2].As<v8::Int32>()->Value());
    return;
  }
  if (kind == "worker ready")
    return info.GetReturnValue().Set(IsWorkerReady());
  if (kind == "wire") {
    const auto& mine = (static_cast<MessagePort*>(
                            static_cast<EventTarget*>(Behind(isolate, info[1])))
                            ->*Get(PortWire()))
                           .id();
    const auto other = OtherEnd(mine);
    if (!other.is_empty())
      info.GetReturnValue().Set(V8String(
          isolate, String::FromUtf8(std::min(mine, other).ToString())));
    return;
  }
  if (kind == "rewire") {
    const std::string name = *v8::String::Utf8Value(isolate, info[2]);
    MessagePortDescriptor end;
    {
      auto& all = AllWires();
      base::AutoLock lock(all.lock);
      if (auto at = all.left.find(name); at != all.left.end()) {
        end = std::move(at->second);
        all.left.erase(at);
      } else {
        MessagePortDescriptorPair both;
        end = both.TakePort0();
        all.left[name] = both.TakePort1();
      }
    }
    auto* port = MakeGarbageCollected<MessagePort>(
        *ExecutionContext::From(ScriptState::ForCurrentRealm(isolate)));
    port->Entangle(MessagePortChannel(std::move(end)));
    return info.GetReturnValue().Set(
        static_cast<ScriptWrappable*>(static_cast<EventTarget*>(port))
            ->ToV8(ScriptState::ForCurrentRealm(isolate)));
  }
  if (kind == "plug") {
    auto* channel = static_cast<MessageChannel*>(Behind(isolate, info[1]));
    auto* port = static_cast<MessagePort*>(
        static_cast<EventTarget*>(Behind(isolate, info[3])));
    if (info[2].As<v8::Int32>()->Value())
      const_cast<Member<MessagePort>&>(channel->*Get(ChannelTwo())) = port;
    else
      const_cast<Member<MessagePort>&>(channel->*Get(ChannelOne())) = port;
    return;
  }
  if (kind == "list") {
    auto* one = MakeGarbageCollected<DOMStringList>();
    auto all = info[2].As<v8::Array>();
    for (uint32_t n = 0; n < all->Length(); ++n)
      one->Append(ToCoreString(
          isolate, all->Get(context, n).ToLocalChecked().As<v8::String>()));
    return info.GetReturnValue().Set(
        one->ToV8(ScriptState::ForCurrentRealm(isolate)));
  }
  if (kind == "ended") {
    auto* on =
        static_cast<Element*>(static_cast<Node*>(Behind(isolate, info[1])));
    auto* effect = MakeGarbageCollected<KeyframeEffect>(
        on,
        MakeGarbageCollected<StringKeyframeEffectModel>(StringKeyframeVector()),
        Timing());
    return info.GetReturnValue().Set(
        static_cast<ScriptWrappable*>(
            static_cast<EventTarget*>(MakeGarbageCollected<CSSAnimation>(
                window, &on->GetDocument().Timeline(), effect, 0,
                ToCoreString(isolate, info[2].As<v8::String>()))))
            ->ToV8(ScriptState::ForCurrentRealm(isolate)));
  }
  if (kind == "feeds") {
    if (!window)
      return info.GetReturnValue().Set(v8::Array::New(isolate));
    v8::LocalVector<v8::Value> all(isolate);
    ScriptState* here = ScriptState::ForCurrentRealm(isolate);
    if (g_keeping) {
      for (auto& [native, id] : g_keeping->ids)
        if (id < kSingle)
          if (auto* one = DynamicTo<HTMLMediaElement>(static_cast<Node*>(
                  static_cast<ScriptWrappable*>(const_cast<void*>(native))));
              one && one->GetDocument().domWindow() == window && FilmOf(one))
            all.push_back(one->ToV8(here));
    } else
      for (const auto& at : FilmPlaces())
        if (Node* node = FilmNode(at.node);
            node && node->GetDocument().domWindow() == window)
          all.push_back(node->ToV8(here));
    return info.GetReturnValue().Set(
        v8::Array::New(isolate, all.data(), all.size()));
  }
  if (kind == "source") {
    auto* source = FilmOf(
        To<HTMLMediaElement>(static_cast<Node*>(Behind(isolate, info[1]))));
    return source ? info.GetReturnValue().Set(
                        static_cast<ScriptWrappable*>(
                            static_cast<EventTarget*>(source))
                            ->ToV8(ScriptState::ForCurrentRealm(isolate)))
                  : info.GetReturnValue().SetNull();
  }
  if (kind == "plan" || kind == "fed" || kind == "step") {
    auto* on = static_cast<Node*>(Behind(isolate, info[1]));
    Film* film = nullptr;
    for (const auto& at : FilmPlaces())
      if (FilmNode(at.node) == on)
        film = &Films()[at.node];
    if (!film)
      return info.GetReturnValue().SetNull();
    if (kind == "fed")
      return info.GetReturnValue().Set(
          static_cast<ScriptWrappable*>(
              static_cast<EventTarget*>(film->source.Get()))
              ->ToV8(ScriptState::ForCurrentRealm(isolate)));
    auto tell = [&](const FeedStep& one) {
      auto what = v8::Undefined(isolate).As<v8::Value>();
      if (!one.kind) {
        auto bytes = v8::ArrayBuffer::New(isolate, one.bytes.size());
        std::ranges::copy(one.bytes, static_cast<char*>(bytes->Data()));
        what = bytes;
      } else if (!one.type.IsNull())
        what = V8String(isolate, one.type);
      v8::Local<v8::Value> all[] = {v8::Int32::New(isolate, one.kind),
                                    v8::Number::New(isolate, one.offset),
                                    v8::Number::New(isolate, one.from),
                                    v8::Number::New(isolate, one.to),
                                    v8::Int32::New(isolate, one.mode),
                                    what};
      return v8::Array::New(isolate, all, 6);
    };
    if (kind == "step")
      return info.GetReturnValue().Set(
          tell(film->parts[info[2].As<v8::Int32>()->Value()]
                   .steps[info[3].As<v8::Int32>()->Value()]));
    v8::LocalVector<v8::Value> parts(isolate);
    for (auto& part : film->parts) {
      v8::Local<v8::Value> all[] = {V8String(isolate, part.type),
                                    tell(part.last),
                                    v8::Int32::New(isolate, part.steps.size())};
      parts.push_back(v8::Array::New(isolate, all, 3));
    }
    v8::Local<v8::Value> all[] = {
        v8::Number::New(isolate, film->length),
        v8::Boolean::New(isolate, film->ended),
        v8::Array::New(isolate, parts.data(), parts.size())};
    return info.GetReturnValue().Set(v8::Array::New(isolate, all, 3));
  }
  if (kind == "moves") {
    if (!window)
      return info.GetReturnValue().Set(v8::Array::New(isolate));
    HeapVector<Member<Animation>> some;
    for (auto& one : window->document()->Timeline().GetAnimations())
      if (one && !one->IsCSSAnimation() && !one->IsCSSTransition())
        some.push_back(one);
    std::ranges::sort(some, {}, [](const Member<Animation>& one) {
      return one->SequenceNumber();
    });
    v8::LocalVector<v8::Value> all(isolate);
    for (auto& one : some)
      all.push_back(
          static_cast<ScriptWrappable*>(static_cast<EventTarget*>(one.Get()))
              ->ToV8(ScriptState::ForCurrentRealm(isolate)));
    return info.GetReturnValue().Set(
        v8::Array::New(isolate, all.data(), all.size()));
  }
  if (kind == "added tracks") {
    if (!window)
      return info.GetReturnValue().Set(v8::Array::New(isolate));
    v8::LocalVector<v8::Value> all(isolate);
    for (auto& [native, id] : g_keeping->ids)
      if (id < kSingle)
        if (auto* one = DynamicTo<HTMLMediaElement>(static_cast<Node*>(
                static_cast<ScriptWrappable*>(const_cast<void*>(native))));
            one && one->GetDocument().domWindow() == window)
          if (auto* list = (one->*Get(TracksOf())).Get())
            for (unsigned n = 0; n < list->length(); ++n)
              if (auto* track = list->AnonymousIndexedGetter(n);
                  track->TrackType() == TextTrack::kAddTrack)
                all.push_back(
                    static_cast<ScriptWrappable*>(
                        static_cast<EventTarget*>(track))
                        ->ToV8(ScriptState::ForCurrentRealm(isolate)));
    return info.GetReturnValue().Set(
        v8::Array::New(isolate, all.data(), all.size()));
  }
  if (kind == "cues") {
    auto* list = (static_cast<TextTrack*>(
                      static_cast<EventTarget*>(Behind(isolate, info[1])))
                      ->*Get(CuesOf()))
                     .Get();
    return info.GetReturnValue().Set(list ? static_cast<int>(list->length())
                                          : 0);
  }
  if (kind == "player" || kind == "track") {
    auto* track = static_cast<TextTrack*>(
        static_cast<EventTarget*>(Behind(isolate, info[1])));
    Node* its =
        kind == "player" ? static_cast<Node*>(track->MediaElement())
        : track->TrackType() == TextTrack::kTrackElement
            ? static_cast<Node*>(
                  static_cast<LoadableTextTrack*>(track)->TrackElement())
            : nullptr;
    return its ? info.GetReturnValue().Set(
                     its->ToV8(ScriptState::ForCurrentRealm(isolate)))
               : info.GetReturnValue().SetNull();
  }
  if (kind == "cache") {
    auto at = CacheNames().find(static_cast<Cache*>(Behind(isolate, info[1])));
    if (at != CacheNames().end())
      info.GetReturnValue().Set(V8String(isolate, at->value));
    return;
  }
  if (kind == "font") {
    auto* face = static_cast<FontFace*>(Behind(isolate, info[1]));
    auto at = FontSources().find(face);
    if (const StyleRuleFontFace* rule = (face->*Get(FaceRule())).value.Get()) {
      if (const CSSValue* from =
              rule->Properties().GetPropertyCSSValue(AtRuleDescriptorID::Src)) {
        v8::Local<v8::Value> both[] = {v8::False(isolate),
                                       V8String(isolate, from->CssText())};
        info.GetReturnValue().Set(v8::Array::New(isolate, both, 2));
      }
      return;
    }
    if (at == FontSources().end() || at->value->lost)
      return;
    v8::Local<v8::Value> both[] = {
        v8::Boolean::New(isolate, at->value->source.IsNull()),
        V8String(isolate, at->value->source.IsNull()
                              ? String(base::as_byte_span(at->value->bytes))
                              : at->value->source)};
    return info.GetReturnValue().Set(v8::Array::New(isolate, both, 2));
  }
  if (kind == "whose media") {
    auto* one = static_cast<MediaList*>(Behind(isolate, info[1]));
    auto* ours = ScriptState::ForCurrentRealm(isolate);
    if (one->ParentStyleSheet())
      info.GetReturnValue().Set(one->ParentStyleSheet()->ToV8(ours));
    else if (one->ParentRule())
      info.GetReturnValue().Set(one->ParentRule()->ToV8(ours));
    return;
  }
  if (kind == "calm") {
    g_calm += info[1]->Int32Value(context).FromMaybe(0);
    return;
  }
  if (kind == "ruled")
    return info.GetReturnValue().Set(
        (static_cast<FontFace*>(Behind(isolate, info[1]))->*Get(FaceRule()))
            .value.Get() != nullptr);
  if (kind == "say") {
    g_broken = true;
    return;
  }
  if (kind == "busy") {
    ScriptWrappable* it = Behind(isolate, info[1]);
    const std::string_view name = ToWrapperTypeInfo(it)->interface_name;
    return info.GetReturnValue().Set(
        name == "IDBTransaction"
            ? static_cast<IDBTransaction*>(it)->HasPendingActivity()
            : static_cast<IDBRequest*>(it)->HasPendingActivity());
  }
  if (kind == "stops") {
    auto* signal = static_cast<AbortSignal*>(Behind(isolate, info[1]));
    int ears = 0;
    for (auto& ear : AllSignalEars())
      if (ear->signal == signal && ear->target && ear->listener)
        ++ears;

    return info.GetReturnValue().Set(std::max(
        0, static_cast<int>((signal->*Get(StopCalls())).size()) - ears -
               TasksStoppedBy(signal) - (g_credentials ? 1 : 0)));
  }
  if (kind == "start") {
    auto* port = static_cast<MessagePort*>(
        static_cast<EventTarget*>(Behind(isolate, info[1])));
    return WhenAwake(BindOnce([](MessagePort* port) { port->start(); },
                              WrapPersistent(port)));
  }
  if (kind == "started")
    return info.GetReturnValue().Set(
        static_cast<MessagePort*>(Behind(isolate, info[1]))->*Get(PortOn()));
  if (ScriptWrappable* native = Behind(isolate, info[1])) {
    Sack o(isolate, context);
    if (!KeepKind(kind, native, o) || o.fail)
      return info.GetReturnValue().SetNull();
    v8::Local<v8::Value> both[] = {
        v8::Array::New(isolate, o.data.data(), o.data.size()),
        v8::Array::New(isolate, o.needs.data(), o.needs.size())};
    return info.GetReturnValue().Set(v8::Array::New(isolate, both, 2));
  }
  Bag o{isolate, context, info[2].As<v8::Array>(), info[3].As<v8::Array>()};
  if (ScriptWrappable* native = OpenKind(kind, window, o))
    info.GetReturnValue().Set(
        native->ToV8(ScriptState::ForCurrentRealm(isolate)));
}
