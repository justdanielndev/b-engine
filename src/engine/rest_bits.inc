enum Bit {
  kRefuses = 1,
  kNoChoice,
  kFirstWords,
  kAnswered,
  kSheet,
  kSlots,
  kPace,
  kWritable,
  kKinds,
  kClock,
  kPoints,
  kCame
};
ROB(OutputFirst, HTMLOutputElement, default_value_)
ROB(OutputPlain, HTMLOutputElement, is_default_value_mode_)
ROB(FieldSays, ListedElement, custom_validation_message_)
ROB(PointAt, Element, SetElementArrayAttribute)
ROB(SmilWhile, SVGSMILElement, interval_)
std::optional<double> BeganAt(const SVGSMILElement& one) {
  const SMILInterval& now = one.*Get(SmilWhile());
  return now.IsResolved() ? std::optional(now.begin.InSecondsF())
                          : std::nullopt;
}

const std::vector<QualifiedName>& Pointing() {
  static const base::NoDestructor<std::vector<QualifiedName>> all(
      {html_names::kPopovertargetAttr, html_names::kCommandforAttr,
       html_names::kAriaActivedescendantAttr, html_names::kAriaControlsAttr,
       html_names::kAriaDescribedbyAttr, html_names::kAriaDetailsAttr,
       html_names::kAriaErrormessageAttr, html_names::kAriaFlowtoAttr,
       html_names::kAriaLabelledbyAttr, html_names::kAriaOwnsAttr});
  return *all;
}
CSSStyleSheet* SheetOf(Node* node) {
  if (auto* style = DynamicTo<HTMLStyleElement>(node))
    return style->sheet();
  auto* link = DynamicTo<HTMLLinkElement>(node);
  return link ? link->sheet() : nullptr;
}

void KeepBits(const std::vector<Node*>& nodes,
              Keeping& keeping,
              base::Pickle& out) {
  auto id = [&](const Node* one) {
    auto at = keeping.ids.find(static_cast<const ScriptWrappable*>(one));
    return at == keeping.ids.end() ? -1 : at->second;
  };
  auto bit = [&](Bit what, size_t n) {
    out.WriteInt(what);
    out.WriteInt(static_cast<int>(n));
  };
  for (size_t n = 0; n < nodes.size(); ++n) {
    if (auto* document = DynamicTo<Document>(nodes[n])) {
      if (document->InDesignMode())
        bit(kWritable, n);
      if (auto* window = document->domWindow())
        if (auto* came = window->navigation()->activation();
            came && came->entry()) {
          bit(kCame, n);
          out.WriteInt(static_cast<int>(came->navigationType().AsEnum()));
          for (NavigationHistoryEntry* one : {came->entry(), came->from()}) {
            out.WriteBool(one);
            if (one) {
              Put(out, one->key());
              Put(out, one->id());
              Put(out, one->url().GetString());
              out.WriteInt64(one->*Get(StepNumber()));
              Put(out, one->GetSerializedState()
                           ? one->GetSerializedState()->ToWireString()
                           : String());
            }
          }
        }
      if (auto* registry = document->GetPropertyRegistry()) {
        std::vector<std::pair<AtomicString, const PropertyRegistration*>> all;
        for (auto one : *registry)
          if (!one.value->PropertyRule())
            all.emplace_back(one.key, one.value.Get());
        if (!all.empty()) {
          bit(kKinds, n);
          out.WriteInt(all.size());
        }
        for (auto& [name, one] : all) {
          Put(out, name);
          Put(out, one->Syntax().ToString());
          out.WriteBool(one->Inherits());
          Put(out, one->Initial() ? one->Initial()->CssText() : String());
        }
      }
      continue;
    }
    auto* element = DynamicTo<Element>(nodes[n]);
    if (!element)
      continue;
    if (auto* field = ListedElement::From(*element);
        field && field->CustomError()) {
      if (auto* own = DynamicTo<HTMLElement>(element);
          own && own->IsFormAssociatedCustomElement()) {
        keeping.strange.Add();
        continue;
      }
      bit(kRefuses, n);
      Put(out, field->*Get(FieldSays()));
    }
    if (auto* choice = DynamicTo<HTMLSelectElement>(element);
        choice && !choice->IsMultiple() && choice->selectedIndex() < 0 &&
        choice->length())
      bit(kNoChoice, n);
    if (auto* output = DynamicTo<HTMLOutputElement>(element);
        output && !(output->*Get(OutputPlain()))) {
      bit(kFirstWords, n);
      Put(out, output->*Get(OutputFirst()));
    }
    if (auto* dialog = DynamicTo<HTMLDialogElement>(element);
        dialog && !dialog->returnValue().empty()) {
      bit(kAnswered, n);
      Put(out, dialog->returnValue());
    }
    if (auto* input = DynamicTo<HTMLInputElement>(element);
        input && input->files() && input->files()->length())
      keeping.strange.Add();
    if (auto* sheet = SheetOf(element)) {
      const String media = sheet->MediaQueries()
                               ? sheet->MediaQueries()->MediaText()
                               : g_empty_string,
                   says = element->FastGetAttribute(html_names::kMediaAttr);
      const bool other =
          media != MediaQuerySet::Create(says.IsNull() ? g_empty_string : says,
                                         element->GetExecutionContext())
                       ->MediaText();
      if (sheet->disabled() || other) {
        bit(kSheet, n);
        out.WriteBool(sheet->disabled());
        out.WriteBool(other);
        Put(out, media);
      }
    }
    if (auto* slot = DynamicTo<HTMLSlotElement>(element);
        slot && !slot->ManuallyAssignedNodes().empty()) {
      bit(kSlots, n);
      out.WriteInt(slot->ManuallyAssignedNodes().size());
      for (auto& one : slot->ManuallyAssignedNodes())
        out.WriteInt(id(one));
    }
    if (auto* media = DynamicTo<HTMLMediaElement>(element);
        media &&
        (media->defaultPlaybackRate() != 1 || !media->preservesPitch())) {
      bit(kPace, n);
      out.WriteDouble(media->defaultPlaybackRate());
      out.WriteBool(media->preservesPitch());
    }
    if (auto* picture = DynamicTo<SVGSVGElement>(element);
        picture && picture->TimeContainer() &&
        picture->TimeContainer()->HasAnimations()) {
      bit(kClock, n);
      out.WriteDouble(picture->getCurrentTime());
      out.WriteBool(picture->animationsPaused());
      std::vector<std::pair<int, double>> begun;
      for (SVGSMILElement& one :
           Traversal<SVGSMILElement>::DescendantsOf(*picture))
        if (const auto from = BeganAt(one))
          begun.emplace_back(id(&one), *from);
      out.WriteInt(begun.size());
      for (auto& [which, from] : begun) {
        out.WriteInt(which);
        out.WriteDouble(from);
      }
    }
    if (element->HasAnyExplicitlySetAttrAssociatedElements())
      for (size_t k = 0; k < Pointing().size(); ++k)
        if (auto* all =
                element->GetExplicitlySetElementsForAttr(Pointing()[k])) {
          bit(kPoints, n);
          out.WriteInt(static_cast<int>(k));
          out.WriteInt(all->size());
          for (auto& one : *all)
            out.WriteInt(id(one));
        }
  }
  out.WriteInt(0);
}

void SetSheet(Element* element,
              bool off,
              bool other,
              const String& media,
              int tries) {
  if (CSSStyleSheet* sheet = SheetOf(element)) {
    if (other)
      sheet->media()->setMediaText(element->GetExecutionContext(), media);
    if (off)
      sheet->setDisabled(true);
  } else if (tries < 200 && element->GetExecutionContext()) {
    element->GetDocument()
        .GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(FROM_HERE,
                          BindOnce(&SetSheet, WrapWeakPersistent(element), off,
                                   other, media, tries + 1),
                          base::Milliseconds(25));
  }
}

void SetClock(SVGSVGElement* picture,
              double now,
              bool stands,
              GCedHeapVector<Member<SVGSMILElement>>* begun,
              std::vector<double> from,
              base::TimeTicks since,
              int tries) {
  if (!picture || !picture->GetExecutionContext() || !picture->TimeContainer())
    return;
  int next = 25;
  if (!StillWaking() && picture->TimeContainer()->IsStarted()) {
    if (since.is_null())
      since = base::TimeTicks::Now();
    const double wanted =
        stands ? now : now + (base::TimeTicks::Now() - since).InSecondsF();

    bool moved =
        std::abs(picture->getCurrentTime() - wanted) > (stands ? .01 : .3);
    std::vector<size_t> order(from.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::sort(order, {}, [&](size_t n) { return from[n]; });
    for (size_t n : order)
      if (!BeganAt(*begun->at(n))) {
        picture->setCurrentTime(from[n]);
        static_cast<SVGAnimationElement*>(begun->at(n).Get())
            ->beginElementAt(0);
        moved = true;
      }
    if (moved)
      picture->setCurrentTime(wanted);
    if (stands && !picture->animationsPaused())
      picture->pauseAnimations();
    if (base::TimeTicks::Now() - since > base::Milliseconds(600))
      return;
    next = 100;
  }
  if (tries < 200)
    picture->GetDocument()
        .GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(
            FROM_HERE,
            blink::BindOnce(&SetClock, WrapWeakPersistent(picture), now, stands,
                            WrapPersistent(begun), std::move(from), since,
                            tries + 1),
            base::Milliseconds(next));
}

void OpenBits(base::PickleIterator& in) {
  auto& nodes = *Saved().nodes;
  auto node = [&](int n) {
    return n >= 0 && n < static_cast<int>(nodes.size()) ? nodes[n].Get()
                                                        : nullptr;
  };
  auto text = [&] {
    String one;
    CHECK(Take(in, one));
    return one;
  };
  auto yes = [&] {
    bool one;
    CHECK(in.ReadBool(&one));
    return one;
  };
  auto number = [&] {
    double one;
    CHECK(in.ReadDouble(&one));
    return one;
  };
  for (int what = TakeInt(in); what; what = TakeInt(in)) {
    Node* one = node(TakeInt(in));
    CHECK(one);
    switch (what) {
      case kRefuses: {
        const String says = text();
        if (auto* field = ListedElement::From(*To<Element>(one)))
          field->setCustomValidity(says);
        break;
      }
      case kNoChoice:
        To<HTMLSelectElement>(one)->setSelectedIndex(-1);
        break;
      case kFirstWords: {
        auto* output = To<HTMLOutputElement>(one);
        output->*Get(OutputFirst()) = text();
        output->*Get(OutputPlain()) = false;
        break;
      }
      case kAnswered:
        To<HTMLDialogElement>(one)->setReturnValue(text());
        break;
      case kSheet: {
        const bool off = yes(), other = yes();
        SetSheet(To<Element>(one), off, other, text(), 0);
        break;
      }
      case kSlots: {
        HeapVector<Member<Node>> all;
        for (int m = TakeInt(in); m > 0; --m)
          if (Node* its = node(TakeInt(in)))
            all.push_back(its);
        To<HTMLSlotElement>(one)->Assign(all);
        break;
      }
      case kPace: {
        auto* media = To<HTMLMediaElement>(one);
        media->setDefaultPlaybackRate(number());
        media->setPreservesPitch(yes());
        break;
      }
      case kWritable:
        To<Document>(one)->setDesignMode("on");
        break;
      case kCame: {
        const auto way = static_cast<V8NavigationType::Enum>(TakeInt(in));
        auto* window = To<Document>(one)->domWindow();
        auto step_of = [&]() -> NavigationHistoryEntry* {
          if (!yes())
            return nullptr;
          const String key = text(), id = text(), url = text();
          int64_t step;
          CHECK(in.ReadInt64(&step));
          const String state = text();
          if (!window)
            return nullptr;
          NavigationHistoryEntry* had =
              window->navigation()->GetExistingEntryFor(key, id);
          return had ? had
                     : MakeGarbageCollected<NavigationHistoryEntry>(
                           window, key, id, KURL(url), step,
                           state.IsNull()
                               ? nullptr
                               : SerializedScriptValue::Create(state));
        };
        NavigationHistoryEntry* entry = step_of();
        NavigationHistoryEntry* from = step_of();
        if (window)
          if (auto* came = window->navigation()->activation())
            came->Update(entry, from, way);
      } break;
      case kKinds:
        for (int m = TakeInt(in); m > 0; --m) {
          auto* kind = PropertyDefinition::Create();
          kind->setName(text());
          kind->setSyntax(text());
          kind->setInherits(yes());
          if (const String first = text(); !first.IsNull())
            kind->setInitialValue(first);
          if (auto* window = To<Document>(one)->domWindow())
            PropertyRegistration::registerProperty(window, kind,
                                                   IGNORE_EXCEPTION);
        }
        break;
      case kClock: {
        auto* begun =
            MakeGarbageCollected<GCedHeapVector<Member<SVGSMILElement>>>();
        std::vector<double> from;
        const double now = number();
        const bool stands = yes();
        for (int m = TakeInt(in); m > 0; --m) {
          auto* moves = DynamicTo<SVGSMILElement>(node(TakeInt(in)));
          const double its = number();
          if (moves) {
            begun->push_back(moves);
            from.push_back(its);
          }
        }
        SetClock(To<SVGSVGElement>(one), now, stands, begun, std::move(from),
                 {}, 0);
        break;
      }
      case kPoints: {
        const int k = TakeInt(in);
        GCedHeapVector<Member<Element>>* all =
            MakeGarbageCollected<GCedHeapVector<Member<Element>>>();
        for (int m = TakeInt(in); m > 0; --m)
          if (auto* its = DynamicTo<Element>(node(TakeInt(in))))
            all->push_back(its);
        if (k >= 0 && k < static_cast<int>(Pointing().size()) &&
            !all->empty()) {
          if (k < 3)
            To<Element>(one)->SetElementAttribute(Pointing()[k], all->at(0));
          else
            (To<Element>(one)->*Get(PointAt()))(Pointing()[k], all);
        }
        break;
      }
      default:
        NOTREACHED();
    }
  }
}
