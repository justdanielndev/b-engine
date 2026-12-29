ROB(FilmFrom, HTMLMediaElement, media_source_tracer_)
ROB(FilmUrls, MediaSourceRegistryImpl, media_sources_)
ROB(FilmList, MediaSourceAttachment, registry_)
ROB(HidPause, WebMediaPlayerImpl, visibility_pause_reason_)

bool Resumes(HTMLMediaElement* one) {
  auto* player = one->GetWebMediaPlayer();
  return one->paused() && player &&
         one->GetLoadType() != WebMediaPlayer::kLoadTypeMediaStream &&
         (static_cast<WebMediaPlayerImpl*>(player)->*Get(HidPause()))
             .has_value();
}
constexpr size_t kFilm = 48 << 20;

struct FeedStep {
  int kind;
  double offset, from, to;
  int mode;
  std::string bytes;
  String type;
};
struct Feed final : GarbageCollected<Feed> {
  void Trace(Visitor*) const {}
  String type;
  std::vector<FeedStep> steps;
  size_t size = 0;
  bool lost = false;
};
using FeedList = GCedHeapHashMap<WeakMember<SourceBuffer>, Member<Feed>>;
FeedList& Feeds() {
  static base::NoDestructor<Persistent<FeedList>> all(
      MakeGarbageCollected<FeedList>());
  return **all;
}

struct Film {
  Persistent<MediaSource> source;
  double length;
  bool ended;
  struct Part {
    String type;
    FeedStep last;
    std::vector<FeedStep> steps;
  };
  std::vector<Part> parts;
};
std::map<int, Film>& Films() {
  static base::NoDestructor<std::map<int, Film>> all;
  return *all;
}

MediaSource* FilmOf(HTMLMediaElement* element) {
  auto* tracer = (element->*Get(FilmFrom())).Get();
  return element->HasMediaSource() && tracer &&
                 !tracer->IsCrossThreadForDebugging()
             ? static_cast<SameThreadMediaSourceTracer*>(tracer)
                   ->GetMediaSource()
             : nullptr;
}

bool IsFeeding(HTMLMediaElement* element) {
  MediaSource* source = FilmOf(element);
  if (!source || source->IsClosed())
    return false;
  for (unsigned n = 0; n < source->sourceBuffers()->length(); ++n)
    if (source->sourceBuffers()->item(n)->updating())
      return true;
  return false;
}

const char* FilmTrouble(HTMLMediaElement* element) {
  MediaSource* source = FilmOf(element);
  if (!source)
    return "film from elsewhere";
  if (source->IsClosed())
    return "film that is closed";
  for (unsigned n = 0; n < source->sourceBuffers()->length(); ++n) {
    SourceBuffer* one = source->sourceBuffers()->item(n);
    auto at = Feeds().find(one);
    if (at == Feeds().end() || at->value->lost || at->value->type.empty())
      return "film too long";
    if (one->updating())
      return "film that is being fed";
  }
  return nullptr;
}

void PutStep(base::Pickle& out, const FeedStep& one) {
  out.WriteInt(one.kind);
  out.WriteDouble(one.offset);
  out.WriteDouble(one.from);
  out.WriteDouble(one.to);
  out.WriteInt(one.mode);
  out.WriteString(one.bytes);
  Put(out, one.type);
}
FeedStep TakeStep(base::PickleIterator& in) {
  FeedStep one;
  one.kind = TakeInt(in);
  CHECK(in.ReadDouble(&one.offset) && in.ReadDouble(&one.from) &&
        in.ReadDouble(&one.to));
  one.mode = TakeInt(in);
  CHECK(in.ReadString(&one.bytes) && Take(in, one.type));
  return one;
}

void KeepFilms(const std::vector<Node*>& nodes,
               const std::vector<Document*>& papers,
               base::Pickle& out) {
  std::vector<std::pair<int, HTMLMediaElement*>> all;
  for (size_t n = 0; n < nodes.size(); ++n)
    if (auto* one = DynamicTo<HTMLMediaElement>(nodes[n]);
        one && one->HasMediaSource() && !FilmTrouble(one))
      all.emplace_back(n, one);
  out.WriteInt(all.size());
  for (auto& [n, one] : all) {
    MediaSource* source = FilmOf(one);
    out.WriteInt(n);
    out.WriteInt(std::ranges::find(papers, &one->GetDocument()) -
                 papers.begin());
    Put(out, one->currentSrc().GetString());
    out.WriteDouble(source->duration());
    out.WriteBool(!source->IsOpen());
    out.WriteInt(source->sourceBuffers()->length());
    for (unsigned m = 0; m < source->sourceBuffers()->length(); ++m) {
      SourceBuffer* part = source->sourceBuffers()->item(m);
      Feed* feed = Feeds().at(part);
      Put(out, feed->type);
      PutStep(out, {0,
                    part->timestampOffset(),
                    part->appendWindowStart(),
                    part->appendWindowEnd(),
                    static_cast<int>(part->mode().AsEnum()),
                    {},
                    String()});
      out.WriteInt(feed->steps.size());
      for (const auto& step : feed->steps)
        PutStep(out, step);
    }
  }
}

struct FilmAt {
  int node, paper;
  String url;
};
std::vector<FilmAt>& FilmPlaces() {
  static base::NoDestructor<std::vector<FilmAt>> all;
  return *all;
}
void OpenFilms(base::PickleIterator& in) {
  for (int n = TakeInt(in); n > 0; --n) {
    FilmAt at;
    at.node = TakeInt(in);
    at.paper = TakeInt(in);
    CHECK(Take(in, at.url));
    FilmPlaces().push_back(at);
    Film& film = Films()[at.node];
    CHECK(in.ReadDouble(&film.length) && in.ReadBool(&film.ended));
    for (int m = TakeInt(in); m > 0; --m) {
      auto& part = film.parts.emplace_back();
      CHECK(Take(in, part.type));
      part.last = TakeStep(in);
      for (int k = TakeInt(in); k > 0; --k)
        part.steps.push_back(TakeStep(in));
    }
  }
}

void OpenFilmsOf(int paper, LocalDOMWindow* window) {
  for (const auto& at : FilmPlaces()) {
    if (at.paper != paper)
      continue;
    auto* source = MediaSource::Create(window);
    Films()[at.node].source = source;
    auto way = base::MakeRefCounted<SameThreadMediaSourceAttachment>(
        source,
        std::bit_cast<AttachmentCreationPassKeyProvider::PassKey>(char{0}));
    (static_cast<MediaSourceRegistryImpl*>(*Get(FilmList()))->*Get(FilmUrls()))
        .Set(at.url, std::move(way));
  }
}
