#include "src/debug/course.h"

#include <algorithm>
#include <cinttypes>
#include <unordered_set>

#include "src/codegen/compilation-cache.h"
#include "src/deoptimizer/deoptimizer.h"
#include "src/execution/frames-inl.h"
#include "src/execution/isolate-inl.h"
#include "src/execution/v8threads.h"
#include "src/handles/handles-inl.h"
#include "src/heap/factory.h"
#include "src/heap/heap-inl.h"
#include "src/numbers/conversions.h"
#include "src/objects/descriptor-array-inl.h"
#include "src/objects/feedback-cell-inl.h"
#include "src/objects/feedback-vector-inl.h"
#include "src/objects/field-index-inl.h"
#include "src/objects/js-function-inl.h"
#include "src/objects/js-generator-inl.h"
#include "src/objects/map-inl.h"
#include "src/objects/objects-inl.h"
#include "src/objects/property-details.h"
#include "src/objects/shared-function-info-inl.h"
#include "src/objects/string-inl.h"
#include "src/sandbox/js-dispatch-table-inl.h"
#include "src/tasks/cancelable-task.h"

namespace v8::internal {

namespace {

constexpr int kPageBits = 18;
constexpr int kWorkerBits = 16;
constexpr size_t kStepLimit = 16000;
constexpr size_t kValueLimit = 2000;
constexpr size_t kMarkLimit = 64;
constexpr size_t kWholeLimit = 1 << 18;

double Now() {
  return base::TimeTicks::Now().since_origin().InMillisecondsF();
}

void Quote(std::string* out, const char* text) {
  out->push_back('"');
  for (; *text; ++text) {
    const unsigned char c = *text;
    if (c == '"' || c == '\\')
      out->push_back('\\');
    if (c < 0x20) {
      char code[8];
      snprintf(code, sizeof(code), "\\u%04x", c);
      out->append(code);
    } else {
      out->push_back(c);
    }
  }
  out->push_back('"');
}

void Quote(std::string* out, Tagged<String> text, size_t limit) {
  StringCharacterStream stream(text);
  out->push_back('"');
  char code[8];
  for (size_t k = 0; k < limit && stream.HasMore(); ++k) {
    const uint16_t c = stream.GetNext();
    if (c == '"' || c == '\\') {
      out->push_back('\\');
      out->push_back(static_cast<char>(c));
    } else if (c < 0x20 || c > 0x7e) {
      snprintf(code, sizeof(code), "\\u%04x", c);
      out->append(code);
    } else {
      out->push_back(static_cast<char>(c));
    }
  }
  out->push_back('"');
}

Tagged<String> NameOf(Isolate* isolate, Tagged<Map> map) {
  Tagged<Object> maker = map->GetConstructor();
  if (IsJSFunction(maker)) {
    return Cast<JSFunction>(maker)->shared()->Name();
  }
  return ReadOnlyRoots(isolate).empty_string();
}

struct Event {
  uint32_t script;
  uint32_t position;
  uint32_t kind;
};

Event Read(const uint32_t* one) {
  double number;
  memcpy(&number, one, sizeof(number));
  const uint64_t bits = static_cast<uint64_t>(number);
  return {static_cast<uint32_t>(bits >> 30) & 0x3fffff,
          static_cast<uint32_t>(bits >> 4) & 0x3ffffff,
          static_cast<uint32_t>(bits) & 15};
}

void Write(CourseState* state, Course::Kind kind, uint32_t number = 0) {
  uint32_t* one =
      state->ring + size_t{state->at & state->mask} * Course::kWords;
  const double event = Course::Event(0, kind);
  memcpy(one, &event, sizeof(event));
  one[2] = number;
  one[3] = 0;
  ++state->at;
}

class Running : public ThreadVisitor {
 public:
  explicit Running(std::unordered_set<Address>* out) : out_(out) {}

  void VisitThread(Isolate* isolate, ThreadLocalTop* top) override {
    for (JavaScriptStackFrameIterator it(isolate, top); !it.done();
         it.Advance()) {
      std::vector<Tagged<SharedFunctionInfo>> list;
      it.frame()->GetFunctions(&list);
      for (Tagged<SharedFunctionInfo> one : list)
        out_->insert(one.address());
    }
  }

 private:
  std::unordered_set<Address>* const out_;
};

class Teller {
 public:
  Teller(Isolate* isolate, std::string* out)
      : isolate_(isolate),
        out_(out),
        copies_(isolate->heap()->course_objects()),
        taken_(isolate->course_state()->copies) {}

  void Plain(Tagged<Object> value) {
    if (IsSmi(value)) {
      Number(Smi::ToInt(value));
    } else if (IsHeapNumber(value)) {
      Number(Cast<HeapNumber>(value)->value());
    } else if (IsString(value)) {
      Text(Cast<String>(value));
    } else if (IsSharedFunctionInfo(value)) {
      out_->append("{\"f\":");
      Quote(out_, Cast<SharedFunctionInfo>(value)->Name(), 200);
      out_->push_back('}');
    } else if (IsMap(value)) {
      Shape(Cast<Map>(value));
    } else if (IsSymbol(value)) {
      out_->append("{\"v\":\"Symbol\"}");
    } else if (IsBigInt(value)) {
      out_->append("{\"v\":\"BigInt\"}");
    } else if (IsTrue(value)) {
      out_->append("{\"v\":\"true\"}");
    } else if (IsFalse(value)) {
      out_->append("{\"v\":\"false\"}");
    } else if (IsNull(value)) {
      out_->append("{\"v\":\"null\"}");
    } else if (IsUndefined(value)) {
      out_->append("{\"v\":\"undefined\"}");
    } else {
      out_->append("{\"u\":1}");
    }
  }

  void Value(Tagged<Object> value, uint32_t tag) {
    if (tag == 0)
      return Plain(value);
    if (!IsSmi(value)) {
      out_->append("{\"u\":1}");
      return;
    }
    const uint32_t number = static_cast<uint32_t>(Smi::ToInt(value));
    if (tag == 3) {
      out_->append("{\"n\":" + std::to_string(number) + "}");
      return;
    }
    const uint32_t size = 1u << Course::kCopyBits;
    if (((taken_ - number) & 0x3fffffff) > size ||
        static_cast<int>(copies_->length().value()) == 0) {
      out_->append("{\"u\":1}");
      return;
    }
    const int at = (number & (size - 1)) * Course::kCopySlots;
    Tagged<Object> first = copies_->get(at);
    if (!IsMap(first)) {
      out_->append("{\"u\":1}");
      return;
    }
    Tagged<Map> map = Cast<Map>(first);
    if (map->instance_type() == JS_ARRAY_TYPE) {
      List(at);
    } else {
      Thing(map, at);
    }
  }

 private:
  void Number(double number) {
    char buffer[kDoubleToStringMinBufferSize];
    std::string_view text =
        DoubleToStringView(number, base::ArrayVector(buffer));
    out_->append("{\"v\":\"");
    out_->append(text);
    out_->append("\"}");
  }

  void Text(Tagged<String> text) {
    out_->append("{\"s\":");
    Quote(out_, text, kValueLimit);
    if (text->length() > kValueLimit) {
      out_->append(",\"n\":" + std::to_string(text->length()));
    }
    out_->push_back('}');
  }

  void Shape(Tagged<Map> map) {
    if (InstanceTypeChecker::IsString(map->instance_type())) {
      out_->append("{\"n\":0}");
      return;
    }
    if (map->instance_type() == JS_ARRAY_TYPE) {
      out_->append("{\"o\":\"Array\"}");
      return;
    }
    out_->append("{\"o\":");
    Quote(out_, NameOf(isolate_, map), 200);
    if (map->instance_type() == JS_OBJECT_TYPE && !map->is_dictionary_map()) {
      out_->append(",\"k\":[");
      int seen = 0;
      int more = 0;
      for (InternalIndex i : map->IterateOwnDescriptors()) {
        Tagged<Name> name = map->instance_descriptors()->GetKey(i);
        if (!IsString(name))
          continue;
        if (seen == 8) {
          ++more;
          continue;
        }
        if (seen++)
          out_->push_back(',');
        Quote(out_, Cast<String>(name), 200);
      }
      out_->push_back(']');
      if (more)
        out_->append(",\"m\":" + std::to_string(more));
    }
    out_->push_back('}');
  }

  void List(int at) {
    Tagged<Object> length = copies_->get(at + Course::kCopySlots - 1);
    const int count = IsSmi(length) ? Smi::ToInt(length) : 0;
    out_->append("{\"a\":" + std::to_string(count) + ",\"i\":[");
    for (int k = 0; k < std::min(count, Course::kCopyFields); ++k) {
      if (k)
        out_->push_back(',');
      Plain(copies_->get(at + 1 + k));
    }
    out_->append("]}");
  }

  void Thing(Tagged<Map> map, int at) {
    out_->append("{\"o\":");
    Quote(out_, NameOf(isolate_, map), 200);
    out_->append(",\"p\":[");
    Tagged<DescriptorArray> list = map->instance_descriptors();
    int more = 0;
    bool first = true;
    for (InternalIndex i : map->IterateOwnDescriptors()) {
      const PropertyDetails details = list->GetDetails(i);
      Tagged<Name> name = list->GetKey(i);
      if (!IsString(name))
        continue;
      if (details.location() != PropertyLocation::kField) {
        ++more;
        continue;
      }
      const FieldIndex field = FieldIndex::ForDetails(map, details);
      const int slot =
          (field.offset() - map->GetInObjectPropertyOffset(0)) / kTaggedSize;
      if (!field.is_inobject() || slot >= Course::kCopyFields) {
        ++more;
        continue;
      }
      if (!first)
        out_->push_back(',');
      first = false;
      out_->push_back('[');
      Quote(out_, Cast<String>(name), 200);
      out_->push_back(',');
      Plain(copies_->get(at + 1 + slot));
      out_->push_back(']');
    }
    out_->push_back(']');
    if (more)
      out_->append(",\"m\":" + std::to_string(more));
    out_->push_back('}');
  }

  Isolate* const isolate_;
  std::string* const out_;
  Tagged<FixedArray> copies_;
  const uint32_t taken_;
};

}

void Course::Discard(Isolate* isolate) {
  HandleScope scope(isolate);
  isolate->AbortConcurrentOptimization(BlockingBehavior::kBlock);
  Deoptimizer::DeoptimizeAll(isolate);
  isolate->compilation_cache()->Clear();
  DirectHandleVector<SharedFunctionInfo> found(isolate);
  {
    HeapObjectIterator all(isolate->heap());
    DisallowGarbageCollection no_gc;
    std::unordered_set<Address> busy;
    Running running(&busy);
    running.VisitThread(isolate, isolate->thread_local_top());
    isolate->thread_manager()->IterateArchivedThreads(&running);
    std::vector<Tagged<SharedFunctionInfo>> every;
    for (Tagged<HeapObject> one = all.Next(); !one.is_null();
         one = all.Next()) {
      if (IsJSGeneratorObject(one)) {
        Tagged<JSGeneratorObject> generator = Cast<JSGeneratorObject>(one);
        if (!generator->is_closed()) {
          busy.insert(generator->function()->shared().address());
        }
      } else if (IsSharedFunctionInfo(one)) {
        every.push_back(Cast<SharedFunctionInfo>(one));
      }
    }
    for (Tagged<SharedFunctionInfo> one : every) {
      if (busy.count(one.address()) || !one->IsSubjectToDebugging() ||
          !one->allows_lazy_compilation() || one->is_toplevel() ||
          !one->CanDiscardCompiled() || !one->is_compiled()) {
        continue;
      }
      if (one->HasDebugInfo(isolate))
        continue;
      found.push_back(direct_handle(one, isolate));
    }
  }
  for (DirectHandle<SharedFunctionInfo> one : found) {
    if (one->CanDiscardCompiled()) {
      SharedFunctionInfo::DiscardCompiled(isolate, one);
    }
  }
  HeapObjectIterator all(isolate->heap());
  DisallowGarbageCollection no_gc;
  JSDispatchTable& table = isolate->js_dispatch_table();
  Tagged<v8::internal::Code> lazy = *BUILTIN_CODE(isolate, CompileLazy);
  std::unordered_set<uint32_t> held;
  std::vector<Tagged<FeedbackCell>> cells;
  for (Tagged<HeapObject> one = all.Next(); !one.is_null(); one = all.Next()) {
    if (IsJSFunction(one)) {
      Tagged<JSFunction> function = Cast<JSFunction>(one);
      function->ResetIfCodeFlushed(isolate);
      held.insert(function->dispatch_handle().value());
    } else if (IsFeedbackCell(one)) {
      Tagged<FeedbackCell> cell = Cast<FeedbackCell>(one);
      if (cell->dispatch_handle() != kNullJSDispatchHandle)
        cells.push_back(cell);
    }
  }
  for (Tagged<FeedbackCell> cell : cells) {
    const JSDispatchHandle handle = cell->dispatch_handle();
    if (!held.count(handle.value()) && table.GetCode(handle) != lazy) {
      table.ResetTieringRequest(handle);
      table.SetCodeNoWriteBarrier(handle, lazy, isolate);
    }
    if (IsFeedbackVector(cell->value()) &&
        !Cast<FeedbackVector>(cell->value())
             ->shared_function_info()
             ->is_compiled()) {
      cell->reset_feedback_vector();
    }
  }
}

void Course::Turn(Isolate* isolate, bool on) {
  CourseState* state = isolate->course_state();
  if (state->on == on)
    return;
  if (on) {
    const int bits = !isolate->allow_atomics_wait() || v8_flags.course
                         ? kPageBits
                         : kWorkerBits;
    HandleScope scope(isolate);
    isolate->heap()->SetCourseValues(*isolate->factory()->NewFixedArray(
        kValues << kValueBits, AllocationType::kOld));
    isolate->heap()->SetCourseObjects(*isolate->factory()->NewFixedArray(
        kCopySlots << kCopyBits, AllocationType::kOld));
    delete[] state->ring;
    state->ring = new uint32_t[size_t{kWords} << bits]();
    state->mask = (1u << bits) - 1;
    state->at = 0;
    state->text = 0;
    state->skipped = 0;
    state->copies = 0;
    state->values = 0;
    state->turned = Now();
    state->on = state->ever = true;
    state->level = 2;
  } else {
    state->on = false;
    state->level = 0;
    state->mask = 0xffffffff;
    delete[] state->ring;
    state->ring = nullptr;
    isolate->heap()->SetCourseValues(
        ReadOnlyRoots(isolate).empty_fixed_array());
    isolate->heap()->SetCourseObjects(
        ReadOnlyRoots(isolate).empty_fixed_array());
  }
  Discard(isolate);
}

void Course::Slow(Isolate* isolate) {
  CourseState* state = isolate->course_state();
  if (!state->on)
    return;
  DisallowGarbageCollection no_gc;
  if (state->text > kTextLimit) {
    state->text = 0;
    Tagged<Object> gone = ReadOnlyRoots(isolate).the_hole_value();
    constexpr uint32_t kSize = 1u << kValueBits;
    Tagged<FixedArray> values = isolate->heap()->course_values();
    for (uint32_t back = kSize / 8; back <= kSize; ++back) {
      const uint32_t place = (state->values - back) & (kSize - 1);
      for (int k = 0; k < kValues; ++k) {
        Tagged<Object> one = values->get(place * kValues + k);
        if (IsString(one) && Cast<String>(one)->length() > kSomeText) {
          values->set(place * kValues + k, gone, SKIP_WRITE_BARRIER);
        }
      }
    }
    Tagged<FixedArray> copies = isolate->heap()->course_objects();
    for (int k = 0; k < (kCopySlots << kCopyBits); ++k) {
      const uint32_t age =
          (state->copies - static_cast<uint32_t>(k / kCopySlots)) &
          ((1u << kCopyBits) - 1);
      if (age < (1u << kCopyBits) / 16)
        continue;
      Tagged<Object> one = copies->get(k);
      if (IsString(one) && Cast<String>(one)->length() > kSomeText) {
        copies->set(k, gone, SKIP_WRITE_BARRIER);
      }
    }
    return;
  }
  const double now = Now();
  const double took = now - state->turned;
  state->turned = now;
  const double full = (state->mask + 1) * 5e-6;
  if (state->level == 2) {
    if (took < full * 4) {
      state->level = 1;
      state->dropped = now;
    }
  } else if (state->level == 1) {
    if (took < full * 1.6) {
      Write(state, kGap);
      state->level = 0;
    } else if (took > full * 10) {
      state->level = 2;
    }
  } else if (took > full * 4) {
    state->level = 1;
  }
  if (state->level && state->skipped) {
    state->skipped = 0;
    Write(state, kGap);
  }
}

void Course::Fresh(Isolate* isolate) {
  CourseState* state = isolate->course_state();
  if (!state->on || state->level == 2)
    return;
  const double now = Now();
  if (now - state->dropped < 10)
    return;
  state->turned = now;
  state->level = 2;
  if (state->skipped) {
    state->skipped = 0;
    Write(state, kGap);
  }
}

void Course::Note(Isolate* isolate, const char* text, bool begin) {
  CourseState* state = isolate->course_state();
  if (!state->on)
    return;
  Fresh(isolate);
  if (!state->level)
    return;
  const uint32_t number = state->values;
  if (begin) {
    ++state->values;
    HandleScope scope(isolate);
    DirectHandle<String> kept = isolate->factory()
                                    ->NewStringFromUtf8(std::string_view(text))
                                    .ToHandleChecked();
    isolate->heap()->course_values()->set(
        (number & ((1 << kValueBits) - 1)) * kValues, *kept);
  }
  Write(state, begin ? kNote : kNoteEnd, number);
  if ((state->at & state->mask) == 0)
    Slow(isolate);
}

std::string Course::Of(Isolate* isolate,
                       uint32_t at,
                       const std::vector<std::pair<int, int>>& frames) {
  CourseState* state = isolate->course_state();
  if (!state->on || frames.empty())
    return {};
  const uint32_t size = state->mask + 1;
  const uint32_t passed = state->at - at;
  if (passed >= size)
    return {};
  const uint32_t reach = std::min(at, size - passed);
  DisallowGarbageCollection no_gc;
  Tagged<FixedArray> values = isolate->heap()->course_values();
  struct Mark {
    uint32_t position;
    uint32_t kind;
    uint32_t count;
  };
  struct Step {
    bool found = false;
    bool resumed = false;
    std::vector<Mark> marks;
    std::string args;
  };
  std::vector<Step> steps(frames.size());
  std::vector<std::pair<uint32_t, uint32_t>> closed;
  std::vector<std::string> more;
  std::string note;
  size_t now = 0;
  size_t whole = 0;
  bool gap = false;
  constexpr uint32_t kSize = 1u << kValueBits;
  const auto slot = [&](uint32_t number) {
    return static_cast<int>(number & (kSize - 1)) * kValues;
  };
  const auto kept = [&](uint32_t number) {
    return state->values - number <= kSize;
  };
  const auto tell = [&](uint32_t number, uint32_t tags, int count,
                        std::string* out) {
    Teller teller(isolate, out);
    for (int k = 0; k < count; ++k) {
      if (!out->empty())
        out->push_back(',');
      if (tags == kNotKept || !kept(number) || out->size() > kStepLimit ||
          whole > kWholeLimit) {
        out->append("{\"u\":1}");
      } else {
        const size_t before = out->size();
        teller.Value(values->get(slot(number) + k), tags >> (2 * k) & 3);
        whole += out->size() - before;
      }
    }
  };
  int after = 0;
  uint32_t met = 0;
  for (uint32_t back = 1; back <= reach; ++back) {
    if (back - met > (1u << 16))
      break;
    const uint32_t place = (at - back) & state->mask;
    const uint32_t* one = state->ring + size_t{place} * kWords;
    const auto [script, position, kind] = Read(one);
    if (kind == kGap) {
      gap = true;
      break;
    }
    if (kind == kNoteEnd) {
      closed.emplace_back(0, kNote);
      continue;
    }
    if (kind == kNote) {
      bool mine = true;
      for (size_t k = closed.size(); k-- > 0;) {
        if (closed[k] == std::pair<uint32_t, uint32_t>(0, kNote)) {
          closed.resize(k);
          mine = false;
          break;
        }
      }
      if (!mine)
        continue;
      Tagged<Object> text = kept(one[2]) ? values->get(slot(one[2]))
                                         : ReadOnlyRoots(isolate).null_value();
      if (IsString(text) && now > 0 && note.size() < kStepLimit) {
        note += note.empty() ? "[" : ",[";
        note += std::to_string(now) + ",";
        Quote(&note, Cast<String>(text), 400);
        note += "]";
      }
      if (now == frames.size())
        break;
      continue;
    }
    if (kind == kReturn || kind == kPause) {
      if (now == frames.size()) {
        if (++after > 64)
          break;
      }
      closed.emplace_back(script, position);
      continue;
    }
    if (kind == kMore) {
      if (closed.empty()) {
        std::string text;
        tell(one[2], one[3], position, &text);
        more.push_back(std::move(text));
      }
      continue;
    }
    if (kind <= 3 || kind == kResume) {
      const std::pair<uint32_t, uint32_t> own(script, position);
      if (!closed.empty()) {
        for (size_t k = closed.size(); k-- > 0;) {
          if (closed[k].second == kNote && closed[k].first == 0)
            break;
          if (closed[k] == own) {
            closed.resize(k);
            break;
          }
        }
        more.clear();
        continue;
      }
      for (size_t k = now; k < frames.size(); ++k) {
        if (static_cast<uint32_t>(frames[k].first) != own.first ||
            static_cast<uint32_t>(frames[k].second) != own.second) {
          continue;
        }
        Step& step = steps[k];
        if (k != now) {
          for (size_t j = now; j < k; ++j)
            steps[j].marks.clear();
        }
        step.found = true;
        step.resumed = kind == kResume;
        if (kind != kResume) {
          tell(one[2], one[3], kind, &step.args);
          for (size_t m = more.size(); m-- > 0;) {
            if (!step.args.empty() && !more[m].empty())
              step.args += ',';
            step.args += more[m];
          }
        }
        now = k + 1;
        met = back;
        break;
      }
      more.clear();
      continue;
    }
    if (!closed.empty() || now >= frames.size() || kind == kCatch)
      continue;
    size_t whose = frames.size();
    for (size_t k = now; k < frames.size(); ++k) {
      if (static_cast<uint32_t>(frames[k].first) != script ||
          frames[k].second < 0 ||
          static_cast<uint32_t>(frames[k].second) > position) {
        continue;
      }
      if (whose == frames.size() || frames[k].second > frames[whose].second) {
        whose = k;
      }
    }
    if (whose == frames.size())
      continue;
    std::vector<Mark>& marks = steps[whose].marks;
    auto same = std::find_if(marks.begin(), marks.end(), [&](const Mark& m) {
      return m.position == position;
    });
    if (same != marks.end()) {
      ++same->count;
    } else if (marks.size() < kMarkLimit) {
      marks.push_back({position, kind, 1});
    }
  }
  std::string out = "{\"steps\":[";
  for (size_t k = 0; k < steps.size(); ++k) {
    if (k)
      out += ',';
    const Step& step = steps[k];
    out += "{";
    if (step.found) {
      out += "\"known\":1,";
      if (step.resumed) {
        out += "\"resumed\":1,";
      } else {
        out += "\"args\":[" + step.args + "],";
      }
    }
    out += "\"start\":" + std::to_string(frames[k].second) + ",\"marks\":[";
    for (size_t m = 0; m < step.marks.size(); ++m) {
      if (m)
        out += ',';
      out += "[" + std::to_string(step.marks[m].position) + "," +
             std::to_string(step.marks[m].kind) + "," +
             std::to_string(step.marks[m].count) + "]";
    }
    out += "]}";
  }
  out += "]";
  if (!note.empty())
    out += ",\"notes\":[" + note + "]";
  if (gap)
    out += ",\"gap\":1";
  if (now < frames.size())
    out += ",\"short\":1";
  out += "}";
  return out;
}

}
