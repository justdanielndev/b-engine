ROB(CustomNames, CustomElementRegistry, name_map_)
ROB(CustomMakers, CustomElementRegistry, constructor_map_)
ROB(CustomWhen, CustomElementRegistry, when_defined_promise_map_)
ROB(CustomSeen, CustomElementDefinition, observed_attributes_)
ROB(CustomNoShadow, CustomElementDefinition, disable_shadow_)
ROB(CustomNoInside, CustomElementDefinition, disable_internals_)
ROB(CustomForm, CustomElementDefinition, is_form_associated_)
ROB(CustomNew, ScriptCustomElementDefinition, constructor_)
ROB(CustomIn, ScriptCustomElementDefinition, connected_callback_)
ROB(CustomOut, ScriptCustomElementDefinition, disconnected_callback_)
ROB(CustomMoved, ScriptCustomElementDefinition, connected_move_callback_)
ROB(CustomAdopted, ScriptCustomElementDefinition, adopted_callback_)
ROB(CustomAttr, ScriptCustomElementDefinition, attribute_changed_callback_)
ROB(CustomFormed, ScriptCustomElementDefinition, form_associated_callback_)
ROB(CustomReset, ScriptCustomElementDefinition, form_reset_callback_)
ROB(CustomOff, ScriptCustomElementDefinition, form_disabled_callback_)
ROB(CustomBack, ScriptCustomElementDefinition, form_state_restore_callback_)
ROB(CustomFill, ScriptCustomElementDefinition, tool_fill_callback_)
ROB(SolverOf, ScriptPromiseResolverBase, resolver_)
ROB(SolverAt, ScriptPromiseResolverBase, state_)
ROB(SolverName, ScriptPromiseResolverBase, exception_context_)
ROB(SolverWorld, ScriptPromiseResolverBase, script_state_)

template <typename T>
void PutCall(LateOut& to, const T& call) {
  to.out.WriteBool(call);
  if (call)
    to.Value(call->CallbackObject());
}

void KeepCustom(const Realm& realm,
                const std::vector<Node*>& nodes,
                LateOut& to) {
  auto& out = to.out;
  Document& document = *realm.window->document();
  auto* registry = realm.window->customElements(realm.state);
  auto& all = registry->*Get(CustomNames());
  std::vector<ScriptCustomElementDefinition*> known;
  for (auto& one : all)
    known.push_back(
        static_cast<ScriptCustomElementDefinition*>(one.value.Get()));
  out.WriteInt(known.size());
  for (auto* one : known) {
    Put(out, one->Descriptor().GetName());
    Put(out, one->Descriptor().LocalName());
    auto& seen = one->*Get(CustomSeen());
    out.WriteInt(seen.size());
    for (const auto& name : seen)
      Put(out, name);
    out.WriteBool(one->*Get(CustomNoShadow()));
    out.WriteBool(one->*Get(CustomNoInside()));
    out.WriteBool(one->*Get(CustomForm()));
    to.Value((one->*Get(CustomNew()))->CallbackObject());
    PutCall(to, one->*Get(CustomIn()));
    PutCall(to, one->*Get(CustomOut()));
    PutCall(to, one->*Get(CustomMoved()));
    PutCall(to, one->*Get(CustomAdopted()));
    PutCall(to, one->*Get(CustomAttr()));
    PutCall(to, one->*Get(CustomFormed()));
    PutCall(to, one->*Get(CustomReset()));
    PutCall(to, one->*Get(CustomOff()));
    PutCall(to, one->*Get(CustomBack()));
    PutCall(to, one->*Get(CustomFill()));
  }
  std::vector<std::pair<int, String>> made;
  for (size_t n = 0; n < nodes.size(); ++n)
    if (auto* element = DynamicTo<Element>(nodes[n]);
        element && &element->GetDocument() == &document) {
      if (element->GetCustomElementState() == CustomElementState::kCustom &&
          element->GetCustomElementDefinition())
        made.emplace_back(
            n, element->GetCustomElementDefinition()->Descriptor().GetName());
      else if (element->GetCustomElementState() ==
                   CustomElementState::kFailed ||
               element->GetCustomElementState() ==
                   CustomElementState::kPreCustomized)
        made.emplace_back(n, String());
    }
  out.WriteInt(made.size());
  for (auto& [at, name] : made) {
    out.WriteInt(at);
    Put(out, name);
  }

  std::vector<std::pair<int, v8::Local<v8::Object>>> lists;
  for (size_t n = 0; n < nodes.size(); ++n)
    if (&nodes[n]->GetDocument() == &document ||
        (realm.window->GetFrame()->IsMainFrame() &&
         !nodes[n]->GetDocument().GetFrame()))
      if (auto* scope = nodes[n]->IsDocumentNode()
                            ? static_cast<TreeScope*>(To<Document>(nodes[n]))
                        : nodes[n]->IsShadowRoot()
                            ? static_cast<TreeScope*>(To<ShadowRoot>(nodes[n]))
                            : nullptr;
          scope && (scope->*Get(GivenOf()))) {
        auto& seen = scope->EnsureAdoptedStyleSheets().GetExoticObject()
                         ->*Get(Wrapper());
        if (!seen.IsEmpty())
          lists.emplace_back(n, seen.Get(realm.window->GetIsolate()));
      }
  out.WriteInt(lists.size());
  for (auto& [n, list] : lists) {
    out.WriteInt(n);
    to.Value(list);
  }
  auto& when = registry->*Get(CustomWhen());
  out.WriteInt(when.size());
  for (auto& one : when) {
    Put(out, one.key);
    to.Value((one.value->*Get(SolverOf())).Get(realm.window->GetIsolate()));
    to.solvers.insert(one.value.Get());
  }
}

void OpenCustom(ScriptState* state,
                LocalDOMWindow* window,
                base::PickleIterator& in,
                const std::vector<v8::Local<v8::Value>>& values) {
  auto* registry = window->customElements(state);
  auto call = [&] { return values[TakeInt(in)].As<v8::Function>(); };
  auto maybe = [&] {
    bool has;
    CHECK(in.ReadBool(&has));
    return has;
  };
  for (int n = TakeInt(in); n > 0; --n) {
    String name, local;
    CHECK(Take(in, name) && Take(in, local));
    ScriptCustomElementDefinitionData data;
    data.script_state_ = state;
    data.registry_ = registry;
    for (int m = TakeInt(in); m > 0; --m) {
      String one;
      CHECK(Take(in, one));
      data.observed_attributes_.insert(AtomicString(one));
    }
    if (maybe())
      data.disabled_features_.push_back("shadow");
    if (maybe())
      data.disabled_features_.push_back("internals");
    data.is_form_associated_ = maybe();
    data.constructor_ = V8CustomElementConstructor::Create(call());
    if (maybe())
      data.connected_callback_ = V8VoidFunction::Create(call());
    if (maybe())
      data.disconnected_callback_ = V8VoidFunction::Create(call());
    if (maybe())
      data.connected_move_callback_ = V8VoidFunction::Create(call());
    if (maybe())
      data.adopted_callback_ = V8CustomElementAdoptedCallback::Create(call());
    if (maybe())
      data.attribute_changed_callback_ =
          V8CustomElementAttributeChangedCallback::Create(call());
    if (maybe())
      data.form_associated_callback_ =
          V8CustomElementFormAssociatedCallback::Create(call());
    if (maybe())
      data.form_reset_callback_ = V8VoidFunction::Create(call());
    if (maybe())
      data.form_disabled_callback_ =
          V8CustomElementFormDisabledCallback::Create(call());
    if (maybe())
      data.form_state_restore_callback_ =
          V8CustomElementFormStateRestoreCallback::Create(call());
    if (maybe())
      data.tool_fill_callback_ =
          V8CustomElementToolFillCallback::Create(call());
    auto* one = MakeGarbageCollected<ScriptCustomElementDefinition>(
        data, CustomElementDescriptor(AtomicString(name), AtomicString(local)));
    (registry->*Get(CustomNames())).insert(AtomicString(name), one);
    (registry->*Get(CustomMakers())).insert(data.constructor_, one);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    auto* element = To<Element>(Saved().nodes->at(TakeInt(in)).Get());
    String name;
    CHECK(Take(in, name));
    if (name.IsNull()) {
      element->SetCustomElementState(CustomElementState::kFailed);
      continue;
    }
    if (auto at = (registry->*Get(CustomNames())).find(AtomicString(name));
        at != (registry->*Get(CustomNames())).end())
      element->SetCustomElementDefinition(at->value);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    Node* node = Saved().nodes->at(TakeInt(in));
    TreeScope& scope = node->IsDocumentNode()
                           ? static_cast<TreeScope&>(To<Document>(*node))
                           : static_cast<TreeScope&>(To<ShadowRoot>(*node));
    Fasten(state->GetIsolate(),
           scope.EnsureAdoptedStyleSheets().GetExoticObject(),
           values[TakeInt(in)].As<v8::Object>());
  }
  for (int n = TakeInt(in); n > 0; --n) {
    String name;
    CHECK(Take(in, name));
    auto* solver =
        MakeGarbageCollected<ScriptPromiseResolver<V8CustomElementConstructor>>(
            state);
    (solver->*Get(SolverOf()))
        .Reset(state->GetIsolate(),
               values[TakeInt(in)].As<v8::Promise::Resolver>());
    (registry->*Get(CustomWhen())).insert(AtomicString(name), solver);
  }
}

struct HushOf final : GarbageCollected<HushOf> {
  void Trace(Visitor*) const {}
  String src;
  int ready = -1;
  bool plays = false, dead = false;
  base::TimeTicks settled;
  base::TimeTicks since = base::TimeTicks::Now();
};
using HushList = GCedHeapHashMap<WeakMember<Node>, Member<HushOf>>;
HushList& Hushed() {
  static base::NoDestructor<Persistent<HushList>> all(
      MakeGarbageCollected<HushList>());
  return **all;
}

void HushOver(HTMLMediaElement* media) {
  auto at = media ? Hushed().find(media) : Hushed().end();
  if (at == Hushed().end())
    return;
  HushOf* one = at->value;
  const auto now = base::TimeTicks::Now();
  const bool rests = media->paused() && !media->HasMediaSource() &&
                     media->getNetworkState() == HTMLMediaElement::kNetworkIdle;
  if (StillWaking() || (media->getReadyState() < one->ready && !rests) ||
      media->seeking())
    one->settled = {};
  else if (one->settled.is_null())
    one->settled = now;
  if (!media->GetDocument().domWindow() ||
      now - one->since > base::Seconds(10) ||
      (!one->settled.is_null() &&
       now - one->settled > base::Milliseconds(500))) {
    Hushed().erase(at);
    return;
  }
  media->GetDocument()
      .GetTaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(FROM_HERE,
                        BindOnce(&HushOver, WrapWeakPersistent(media)),
                        base::Milliseconds(60));
}

void KeepHushed(const std::vector<Node*>& nodes, base::Pickle& out) {
  std::vector<std::pair<int, String>> ended;
  for (size_t n = 0; n < nodes.size(); ++n) {
    if (!nodes[n]->IsElementNode() || !nodes[n]->GetDocument().GetFrame())
      continue;
    if (auto* image = DynamicTo<HTMLImageElement>(nodes[n])) {
      if (image->complete() && !image->currentSrc().empty())
        ended.emplace_back(n, image->currentSrc());
    } else if (IsA<HTMLLinkElement>(nodes[n]) ||
               IsA<HTMLStyleElement>(nodes[n]) ||
               IsA<HTMLScriptElement>(nodes[n]) ||
               IsA<SVGImageElement>(nodes[n]) ||
               IsA<HTMLInputElement>(nodes[n]))
      ended.emplace_back(n, String());
  }
  out.WriteInt(ended.size());
  for (auto& [n, src] : ended) {
    out.WriteInt(n);
    Put(out, src);
  }
}

void OpenHushed(base::PickleIterator& in) {
  for (int n = TakeInt(in); n > 0; --n) {
    Node* node = Saved().nodes->at(TakeInt(in));
    auto* one = MakeGarbageCollected<HushOf>();
    CHECK(Take(in, one->src));
    Hushed().Set(node, one);
  }
}

ROB(MovesNow, CSSAnimations, running_animations_)
template <typename T>
struct MoveEvents {
  friend AnimationEffect::EventDelegate* NewMoveEvents(
      Element* on,
      const AtomicString& name,
      Timing::Phase phase,
      std::optional<double> round) {
    return MakeGarbageCollected<T>(on, name, phase, round);
  }
};
AnimationEffect::EventDelegate* NewMoveEvents(Element*,
                                              const AtomicString&,
                                              Timing::Phase,
                                              std::optional<double>);
template struct MoveEvents<CSSAnimations::AnimationEventDelegate>;
using MoveList =
    std::remove_reference_t<decltype(std::declval<CSSAnimations&>().*
                                     Get(MovesNow()))>;
Element* PartOf(Element* element, int part) {
  return part ? element->GetPseudoElement(part == 1 ? kPseudoIdBefore
                                                    : kPseudoIdAfter)
              : element;
}

void KeepMoves(const std::vector<Node*>& nodes, base::Pickle& out) {
  std::vector<std::tuple<int, int, const MoveList*>> all;
  for (size_t n = 0; n < nodes.size(); ++n)
    if (auto* element = DynamicTo<Element>(nodes[n]);
        element && element->GetDocument().GetFrame())
      for (int part = 0; part < 3; ++part)
        if (Element* on = PartOf(element, part);
            on && on->GetElementAnimations())
          if (auto& list =
                  on->GetElementAnimations()->CssAnimations().*Get(MovesNow());
              !list.empty())
            all.emplace_back(n, part, &list);
  out.WriteInt(all.size());
  for (auto& [n, part, list] : all) {
    out.WriteInt(n);
    out.WriteInt(part);
    out.WriteInt(list->size());
    for (auto& one : *list) {
      auto now = one->animation->TimelineInternal() ==
                         &nodes[n]->GetDocument().Timeline()
                     ? one->animation->CurrentTimeInternal()
                     : std::nullopt;
      Put(out, one->name);
      out.WriteBool(now.has_value());
      out.WriteDouble(now ? now->InMillisecondsF() : 0);
      out.WriteBool(one->animation->Paused());
    }
  }
}

void OpenMoves(base::PickleIterator& in) {
  for (int n = TakeInt(in); n > 0; --n) {
    auto* element = To<Element>(Saved().nodes->at(TakeInt(in)).Get());
    Element* on = PartOf(element, TakeInt(in));
    auto* list =
        on && on->GetElementAnimations()
            ? &(on->GetElementAnimations()->CssAnimations().*Get(MovesNow()))
            : nullptr;
    for (int m = 0, count = TakeInt(in); m < count; ++m) {
      String name;
      bool has, still;
      double when;
      CHECK(Take(in, name) && in.ReadBool(&has) && in.ReadDouble(&when) &&
            in.ReadBool(&still));
      if (!has || !list || m >= static_cast<int>(list->size()) ||
          (*list)[m]->name != name)
        continue;
      Animation* one = (*list)[m]->animation;
      one->setCurrentTime(MakeGarbageCollected<V8CSSNumberish>(when),
                          IGNORE_EXCEPTION);
      if (still && !one->Paused())
        one->pause(IGNORE_EXCEPTION);
      if (AnimationEffect* effect = one->effect())
        effect->SetEventDelegate(NewMoveEvents(on, AtomicString(name),
                                               effect->GetPhase(),
                                               effect->CurrentIteration()));
    }
  }
}

String RulesOf(CSSStyleSheet* sheet) {
  StringBuilder all;
  for (unsigned n = 0; n < sheet->length(); ++n) {
    all.Append(sheet->ItemInternal(n)->cssText());
    all.Append('\n');
  }
  return all.ToString();
}

void KeepParts(const std::vector<Node*>& nodes,
               Keeping& keeping,
               base::Pickle& out) {
  std::vector<std::pair<int, CSSStyleSheet*>> sheets;
  std::vector<std::pair<int, HTMLMediaElement*>> media;
  std::vector<std::pair<int, HTMLTrackElement*>> tracks;
  std::vector<std::pair<int, TreeScope*>> scopes;
  auto cannot = [&]() { keeping.strange.Add(); };
  for (size_t n = 0; n < nodes.size(); ++n) {
    Node* node = nodes[n];
    if (auto* scope = node->IsDocumentNode()
                          ? static_cast<TreeScope*>(To<Document>(node))
                      : node->IsShadowRoot()
                          ? static_cast<TreeScope*>(To<ShadowRoot>(node))
                          : nullptr;
        scope && (scope->*Get(GivenOf())))
      scopes.emplace_back(n, scope);
    auto* element = DynamicTo<HTMLElement>(node);
    if (!element)
      continue;
    CSSStyleSheet* sheet = nullptr;
    if (auto* style = DynamicTo<HTMLStyleElement>(element))
      sheet = style->sheet();
    else if (auto* link = DynamicTo<HTMLLinkElement>(element))
      sheet = link->sheet();
    if (sheet && sheet->Contents()->IsMutable())
      sheets.emplace_back(n, sheet);
    if (auto* one = DynamicTo<HTMLTrackElement>(element))
      tracks.emplace_back(n, one);
    if (auto* one = DynamicTo<HTMLMediaElement>(element)) {
      const bool fed = one->HasMediaSource(),
                 idle =
                     one->getReadyState() == HTMLMediaElement::kHaveNothing &&
                     one->getNetworkState() == HTMLMediaElement::kNetworkEmpty;

      const bool dead =
          !fed && one->error() &&
          one->getReadyState() == HTMLMediaElement::kHaveNothing &&
          !one->isConnected();
      if (dead)
        media.emplace_back(n, one);
      else if (fed && FilmTrouble(one))
        (keeping.strange.*(IsFeeding(one) ? &Odds::Soon : &Odds::Add))();
      else if (!fed && !idle &&
               one->currentSrc().GetString().starts_with("blob:") &&
               !IsLiveAddress(one->currentSrc().GetString())) {
        cannot();
      } else if (one->getReadyState() != HTMLMediaElement::kHaveNothing ||
                 !one->paused())
        media.emplace_back(n, one);
    }
    if (auto* dialog = DynamicTo<HTMLDialogElement>(element);
        dialog && dialog->IsModal())
      cannot();
    if (element->popoverOpen())
      cannot();
  }

  std::vector<Document*> shown;
  std::vector<std::pair<int, TextControlElement*>> fields;
  for (size_t n = 0; n < nodes.size(); ++n) {
    if (auto* document = DynamicTo<Document>(nodes[n]);
        document && document->GetFrame())
      shown.push_back(document);
    if (auto* field = DynamicTo<TextControlElement>(nodes[n]);
        field && field->IsTextControl() && field->isConnected() &&
        field->selectionEnd())
      fields.emplace_back(n, field);
  }
  auto id = [&](const Node* one) {
    auto at = one ? keeping.ids.find(static_cast<const ScriptWrappable*>(one))
                  : keeping.ids.end();
    out.WriteInt(at == keeping.ids.end() ? -1 : at->second);
  };
  out.WriteInt(fields.size());
  for (auto& [n, field] : fields) {
    out.WriteInt(n);
    out.WriteInt(field->selectionStart());
    out.WriteInt(field->selectionEnd());
  }
  out.WriteInt(shown.size());
  for (Document* document : shown) {
    id(document);
    auto* item =
        document->Loader() ? document->Loader()->GetHistoryItem() : nullptr;
    Put(out, item && item->StateObject() ? item->StateObject()->ToWireString()
                                         : String());
    Put(out, document->GetFrame()->Tree().GetName());
    id(document->FocusedElement());
    out.WriteInt(static_cast<int>(document->LastFocusType()));
    out.WriteBool(document->HadKeyboardEvent());
    auto* chosen = document->domWindow()->getSelection();
    id(chosen ? chosen->anchorNode() : nullptr);
    out.WriteInt(chosen ? chosen->anchorOffset() : 0);
    id(chosen ? chosen->focusNode() : nullptr);
    out.WriteInt(chosen ? chosen->focusOffset() : 0);
  }
  out.WriteInt(sheets.size());
  for (auto& [n, sheet] : sheets) {
    out.WriteInt(n);
    out.WriteInt(sheet->length());
    for (unsigned m = 0; m < sheet->length(); ++m)
      Put(out, sheet->ItemInternal(m)->cssText());
  }
  out.WriteInt(media.size());
  for (auto& [n, one] : media) {
    out.WriteInt(n);
    out.WriteDouble(one->currentTime());
    out.WriteDouble(one->volume());
    out.WriteBool(one->muted());
    out.WriteDouble(one->playbackRate());
    out.WriteBool(one->paused());
    out.WriteBool(Resumes(one));
    out.WriteInt(one->getReadyState());
    out.WriteBool(!!one->error());
  }
  out.WriteInt(tracks.size());
  for (auto& [n, one] : tracks) {
    out.WriteInt(n);
    Put(out, one->track()->mode().AsString());
  }
  KeepHushed(nodes, out);
  KeepMoves(nodes, out);
  out.WriteInt(scopes.size());
  for (auto& [n, scope] : scopes) {
    out.WriteInt(n);
    auto& all = scope->EnsureAdoptedStyleSheets();
    out.WriteInt(all.size());
    for (CSSStyleSheet* sheet : all) {
      auto at = keeping.ids.find(static_cast<ScriptWrappable*>(sheet));
      out.WriteInt(at == keeping.ids.end() ? -1 : at->second);
      if (at == keeping.ids.end())
        Put(out, RulesOf(sheet));
    }
  }
}

void OpenParts(base::PickleIterator& in) {
  auto& nodes = *Saved().nodes;
  for (int n = TakeInt(in); n > 0; --n) {
    auto* field = To<TextControlElement>(nodes[TakeInt(in)].Get());
    const int from = TakeInt(in), to = TakeInt(in);
    field->SetSelectionRange(from, to);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    auto* document = To<Document>(nodes[TakeInt(in)].Get());
    String state, name;
    CHECK(Take(in, state) && Take(in, name));
    if (auto* item =
            document->Loader() ? document->Loader()->GetHistoryItem() : nullptr;
        item && !state.IsNull())
      item->SetStateObject(SerializedScriptValue::Create(state));
    if (document->GetFrame()->Tree().GetName() != name)
      document->GetFrame()->Tree().SetName(AtomicString(name));
    const int focus = TakeInt(in), way = TakeInt(in);
    bool keys;
    CHECK(in.ReadBool(&keys));
    const int a = TakeInt(in), b = TakeInt(in), c = TakeInt(in),
              d = TakeInt(in);
    if (a >= 0 && c >= 0)
      document->domWindow()->getSelection()->setBaseAndExtent(
          nodes[a], b, nodes[c], d, IGNORE_EXCEPTION);
    if (focus >= 0) {
      auto* how = FocusOptions::Create();
      how->setPreventScroll(true);
      To<Element>(nodes[focus].Get())
          ->Focus(FocusParams(SelectionBehaviorOnFocus::kRestore,
                              static_cast<mojom::blink::FocusType>(way),
                              nullptr, how));
    }
    document->SetLastFocusType(static_cast<mojom::blink::FocusType>(way));
    document->SetHadKeyboardEvent(keys);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    auto* element = To<HTMLElement>(nodes[TakeInt(in)].Get());
    CSSStyleSheet* sheet = nullptr;
    if (auto* style = DynamicTo<HTMLStyleElement>(element))
      sheet = style->sheet();
    else if (auto* link = DynamicTo<HTMLLinkElement>(element))
      sheet = link->sheet();
    while (sheet && sheet->length())
      sheet->deleteRule(sheet->length() - 1, IGNORE_EXCEPTION);
    for (int m = 0, count = TakeInt(in); m < count; ++m) {
      String text;
      CHECK(Take(in, text));
      if (sheet)
        sheet->insertRule(text, sheet->length(), IGNORE_EXCEPTION);
    }
  }
  for (int n = TakeInt(in); n > 0; --n) {
    auto* one = To<HTMLMediaElement>(nodes[TakeInt(in)].Get());
    double when, loud, fast;
    bool muted, paused, resumes, dead;
    CHECK(in.ReadDouble(&when) && in.ReadDouble(&loud) && in.ReadBool(&muted) &&
          in.ReadDouble(&fast) && in.ReadBool(&paused) &&
          in.ReadBool(&resumes));
    auto* hush = MakeGarbageCollected<HushOf>();
    hush->ready = TakeInt(in);
    hush->plays = !paused;
    CHECK(in.ReadBool(&dead));
    hush->dead = dead;
    Hushed().Set(one, hush);
    HushOver(one);
    one->setVolume(loud, IGNORE_EXCEPTION);
    one->setMuted(muted);
    one->setPlaybackRate(fast, IGNORE_EXCEPTION);
    one->setCurrentTime(when);
    if (resumes)
      Saved().films.push_back(one);
    if (!paused)
      std::ignore = one->Play();
    else
      one->pause();
  }
  for (int n = TakeInt(in); n > 0; --n) {
    auto* one = To<HTMLTrackElement>(nodes[TakeInt(in)].Get());
    String how;
    CHECK(Take(in, how));
    if (auto mode = V8TextTrackMode::Create(how);
        mode && how != one->track()->mode().AsString())
      one->track()->setMode(*mode);
  }
  OpenHushed(in);
  Saved().moves = in;
  for (int n = TakeInt(in); n > 0; --n) {
    TakeInt(in);
    TakeInt(in);
    for (int m = TakeInt(in); m > 0; --m) {
      String name;
      bool a, b;
      double c;
      CHECK(Take(in, name) && in.ReadBool(&a) && in.ReadDouble(&c) &&
            in.ReadBool(&b));
    }
  }
  Saved().scopes = in;
  for (int n = TakeInt(in); n > 0; --n) {
    TakeInt(in);
    for (int m = TakeInt(in); m > 0; --m)
      if (TakeInt(in) == -1) {
        String text;
        CHECK(Take(in, text));
      }
  }
}

void OpenGiven() {
  base::PickleIterator in = Saved().scopes;
  for (int n = TakeInt(in); n > 0; --n) {
    Node* node = Saved().nodes->at(TakeInt(in));
    TreeScope& scope = node->IsDocumentNode()
                           ? static_cast<TreeScope&>(To<Document>(*node))
                           : static_cast<TreeScope&>(To<ShadowRoot>(*node));
    HeapVector<Member<CSSStyleSheet>> all;
    for (int m = TakeInt(in); m > 0; --m) {
      const int id = TakeInt(in);
      if (id != -1) {
        if (ScriptWrappable* one = NativeOf(id))
          all.push_back(
              static_cast<CSSStyleSheet*>(static_cast<StyleSheet*>(one)));
        continue;
      }
      String text;
      CHECK(Take(in, text));
      auto* sheet = CSSStyleSheet::Create(
          scope.GetDocument(), CSSStyleSheetInit::Create(), IGNORE_EXCEPTION);
      sheet->SetText(text, CSSImportRules::kIgnoreWithWarning);
      all.push_back(sheet);
    }
    scope.SetAdoptedStyleSheetsForTesting(all);
  }
}
