struct Places final : GarbageCollected<Places> {
  void Trace(Visitor* visitor) const {
    visitor->Trace(windows);
    visitor->Trace(elements);
  }
  HeapVector<Member<LocalDOMWindow>> windows;
  std::vector<ScrollOffset> at;
  HeapVector<Member<Element>> elements;
  std::vector<ScrollOffset> inside;
  std::vector<ScrollOffset> set;
  base::TimeTicks since = base::TimeTicks::Now(), calm;
};

void HoldPlaces(Places* places) {
  const auto now = base::TimeTicks::Now();
  bool loads = false;
  LocalDOMWindow* first = nullptr;
  for (wtf_size_t n = 0; n < places->windows.size(); ++n) {
    LocalDOMWindow* window = places->windows[n];
    if (!window || !window->GetFrame() || !window->GetFrame()->View() ||
        !window->document()->Loader()) {
      places->windows[n] = nullptr;
      continue;
    }
    if (!first)
      first = window;
    Document& document = *window->document();
    const auto& moved = document.Loader()->GetInitialScrollState();
    if (moved.was_scrolled_by_user)
      return;
    if (document.Fetcher()->ActiveRequestCount() ||
        FontFaceSetDocument::From(document)->status().AsEnum() ==
            V8FontFaceSetLoadStatus::Enum::kLoading)
      loads = true;
    auto* view = window->GetFrame()->View()->LayoutViewport();
    if (places->calm.is_null() && now == places->since)
      document.UpdateStyleAndLayout(DocumentUpdateReason::kUnknown);
    if ((view->GetScrollOffset() - places->at[n]).Length() >= 1)
      view->SetScrollOffset(places->at[n],
                            mojom::blink::ScrollType::kProgrammatic,
                            cc::ScrollSourceType::kNone);
  }
  if (places->set.empty())
    places->set.resize(places->inside.size());
  for (wtf_size_t n = 0; n < places->elements.size(); ++n) {
    Element* element = places->elements[n];
    if (!element || !element->isConnected())
      continue;
    const ScrollOffset has(element->scrollLeft(), element->scrollTop()),
        want = places->inside[n];
    if (!places->calm.is_null() || (has - want).Length() < 1)
      continue;
    if (now != places->since && (has - places->set[n]).Length() >= 1) {
      places->elements[n] = nullptr;
      continue;
    }
    if (want.x())
      element->setScrollLeft(want.x());
    if (want.y())
      element->setScrollTop(want.y());
    places->set[n] = ScrollOffset(element->scrollLeft(), element->scrollTop());
  }
  if (loads)
    places->calm = {};
  else if (places->calm.is_null())
    places->calm = now;
  if (!first || now - places->since > base::Seconds(8) ||
      (!places->calm.is_null() && now - places->calm > base::Milliseconds(400)))
    return;
  first->GetTaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(FROM_HERE,
                        blink::BindOnce(&HoldPlaces, WrapPersistent(places)),
                        base::Milliseconds(50));
}
