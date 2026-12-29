struct Places final : GarbageCollected<Places> {
  void Trace(Visitor* visitor) const { visitor->Trace(nodes); }
  HeapVector<Member<Node>> nodes;
  std::vector<ScrollOffset> at;
  base::TimeTicks since = base::TimeTicks::Now(), calm;
};
bool g_placing = false;
using MovedSet = GCedHeapHashSet<WeakMember<Node>>;
MovedSet& Moved() {
  static base::NoDestructor<Persistent<MovedSet>> all(
      MakeGarbageCollected<MovedSet>());
  return **all;
}

void HoldPlaces(Places* places) {
  const auto now = base::TimeTicks::Now();
  bool loads = false;
  Document* first = nullptr;
  base::AutoReset<bool> ours(&g_placing, true);
  for (wtf_size_t n = 0; n < places->nodes.size(); ++n) {
    Node* node = places->nodes[n];
    auto* document = DynamicTo<Document>(node);
    if (!node || !node->GetDocument().GetFrame() ||
        !node->GetDocument().View() || !node->isConnected() ||
        Moved().Contains(node)) {
      places->nodes[n] = nullptr;
      continue;
    }
    if (!first)
      first = &node->GetDocument();
    if (document) {
      if (document->Fetcher()->ActiveRequestCount())
        loads = true;
      if (places->calm.is_null())
        document->UpdateStyleAndLayout(DocumentUpdateReason::kUnknown);
    }
    auto* box = document ? nullptr : node->GetLayoutBox();
    ScrollableArea* area = document ? document->View()->LayoutViewport()
                           : box    ? box->GetScrollableArea()
                                    : nullptr;
    if (area && (area->GetScrollOffset() - places->at[n]).Length() >= 1)
      area->SetScrollOffset(places->at[n],
                            mojom::blink::ScrollType::kProgrammatic,
                            cc::ScrollSourceType::kNone);
  }
  if (loads)
    places->calm = {};
  else if (places->calm.is_null())
    places->calm = now;
  if (!first || now - places->since > base::Seconds(4) ||
      (!places->calm.is_null() &&
       now - places->calm > base::Milliseconds(400))) {
    Moved().clear();
    return;
  }
  first->GetTaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(FROM_HERE,
                        blink::BindOnce(&HoldPlaces, WrapPersistent(places)),
                        base::Milliseconds(50));
}
