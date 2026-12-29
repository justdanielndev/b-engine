using AddressMap = GCedHeapHashMap<String, Member<Blob>>;
using AddressList =
    GCedHeapHashMap<WeakMember<ExecutionContext>, Member<AddressMap>>;
AddressList& Addresses() {
  static base::NoDestructor<Persistent<AddressList>> all(
      MakeGarbageCollected<AddressList>());
  return **all;
}
std::set<std::string>& AddressesHere() {
  thread_local base::NoDestructor<std::set<std::string>> all;
  return *all;
}

String RulesOf(CSSStyleSheet* sheet);
constexpr uint64_t kLargestAddress = 48 << 20;
uint64_t AddressesSize() {
  uint64_t all = 0;
  for (auto& one : Addresses())
    for (auto& [url, blob] : *one.value)
      all += blob->size();
  return all;
}
bool IsLiveAddress(const String& url) {
  return std::ranges::any_of(
      Addresses(), [&](const auto& one) { return one.value->Contains(url); });
}

void KeepAddresses(const std::vector<Node*>& nodes,
                   const std::vector<Document*>& papers,
                   Keeping& keeping,
                   base::Pickle& out) {
  struct One {
    int paper;
    String url, type, bytes;
    bool live;
  };
  std::vector<One> all;
  size_t size = 0;
  for (size_t n = 0; n < papers.size(); ++n) {
    LocalDOMWindow* window = papers[n]->domWindow();
    if (!window)
      continue;
    if (window->GetSecurityOrigin()->IsOpaque() &&
        Addresses().Contains(window) && !Addresses().at(window)->empty())
      keeping.strange.Add();
    auto at = Addresses().find(window);
    const AddressMap* mine =
        at == Addresses().end() ? nullptr : at->value.Get();
    if (mine)
      for (auto& [url, blob] : *mine) {
        auto bytes = Read().find(static_cast<ScriptWrappable*>(blob.Get()));
        if (bytes == Read().end()) {
          keeping.strange.Add();
          continue;
        }
        all.push_back(
            {static_cast<int>(n), url, blob->type(), bytes->second, true});
        size += bytes->second.length();
      }
    if (papers[n]->Fetcher())
      for (auto& [url, resource] : papers[n]->Fetcher()->AllResources()) {
        if (!resource || !url.starts_with("blob:") || !resource->IsLoaded() ||
            resource->ErrorOccurred() ||
            std::ranges::any_of(all,
                                [&](const One& one) { return one.url == url; }))
          continue;
        if (IsLiveAddress(url)) {
          keeping.strange.Add();
          continue;
        }
        auto bytes = resource->ResourceBuffer();
        if (!bytes)
          continue;
        all.push_back(
            {static_cast<int>(n), url, resource->GetResponse().MimeType(),
             String(base::as_byte_span(bytes->CopyAs<std::vector<char>>())),
             false});
        size += bytes->size();
      }
  }
  for (Node* node : nodes) {
    auto* link = DynamicTo<HTMLLinkElement>(node);
    auto* sheet = link ? link->sheet() : nullptr;
    if (!sheet)
      continue;
    const String url = link->Href().GetString();
    if (!url.starts_with("blob:") || IsLiveAddress(url) ||
        std::ranges::any_of(all,
                            [&](const One& one) { return one.url == url; }))
      continue;
    const std::string text = RulesOf(sheet).Utf8();
    const size_t paper =
        std::ranges::find(papers, &link->GetDocument()) - papers.begin();
    if (paper == papers.size())
      continue;
    all.push_back({static_cast<int>(paper), url, "text/css;charset=utf-8",
                   String(base::as_byte_span(text)), false});
    size += text.size();
  }
  if (size > kLargestAddress) {
    keeping.strange.Add();
    all.clear();
  }
  out.WriteInt(all.size());
  for (auto& one : all) {
    out.WriteInt(one.paper);
    Put(out, one.url);
    Put(out, one.type);
    Put(out, one.bytes);
    out.WriteBool(one.live);
  }
}

struct AddressAt {
  int paper;
  String url, type, bytes;
  bool live;
};
std::vector<AddressAt>& AddressPlaces() {
  static base::NoDestructor<std::vector<AddressAt>> all;
  return *all;
}
void OpenAddresses(base::PickleIterator& in) {
  for (int n = TakeInt(in); n > 0; --n) {
    AddressAt at;
    at.paper = TakeInt(in);
    CHECK(Take(in, at.url) && Take(in, at.type) && Take(in, at.bytes) &&
          in.ReadBool(&at.live));
    AddressPlaces().push_back(std::move(at));
  }
}
bool OpenAddressesOf(int paper, LocalDOMWindow* window) {
  for (auto& at : AddressPlaces()) {
    if (at.paper != paper)
      continue;
    std::string bytes(at.bytes.length(), 0);
    for (unsigned n = 0; n < at.bytes.length(); ++n)
      bytes[n] = static_cast<char>(at.bytes[n]);
    auto data = std::make_unique<BlobData>();
    data->SetContentType(at.type);
    data->AppendBytes(base::as_byte_span(bytes));
    auto* blob = MakeGarbageCollected<Blob>(
        BlobDataHandle::Create(std::move(data), bytes.size()));
    at.bytes = String();
    if (!window->GetPublicURLManager().RegisterAgain(blob, KURL(at.url))) {
      if (at.live)
        return false;
      continue;
    }
    if (at.live)
      KeepAddress(window, at.url, blob);
    else
      window->GetTaskRunner(TaskType::kInternalDefault)
          ->PostDelayedTask(
              FROM_HERE,
              BindOnce(
                  [](LocalDOMWindow* window, const String& url) {
                    if (window && window->GetFrame())
                      window->GetPublicURLManager().Revoke(KURL(url));
                  },
                  WrapWeakPersistent(window), at.url),
              base::Seconds(10));
  }
  return true;
}
