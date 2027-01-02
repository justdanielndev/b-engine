#include "third_party/blink/renderer/core/inspector/node_changes.h"

#include <algorithm>

#include "third_party/blink/renderer/core/dom/character_data.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/space_split_string.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/html_names.h"
#include "third_party/blink/renderer/core/inspector/v8_inspector_string.h"
#include "third_party/blink/renderer/platform/bindings/thread_debugger.h"
#include "third_party/blink/renderer/platform/wtf/text/string_builder.h"
#include "v8/include/v8-inspector.h"

namespace blink {

namespace {

constexpr wtf_size_t kNameLimit = 200;
constexpr wtf_size_t kPartLimit = 100;
constexpr wtf_size_t kValueLimit = 1000;
constexpr wtf_size_t kListLimit = 40;

constexpr base::TimeDelta kBurst = base::Milliseconds(25);
constexpr double kShare = 0.03;

base::TimeTicks g_ready;
base::TimeDelta g_read;

String Cut(const String& text, wtf_size_t limit) {
  return text.length() > limit ? StringView(text, 0, limit).ToString() : text;
}

void Put(StringBuilder& out, const String& text) {
  out.Append(StringView(text, 0, std::min(text.length(), kPartLimit)));
}

}

String NodeChanges::NameOf(const Node& node) {
  StringBuilder out;
  if (const auto* element = DynamicTo<Element>(node)) {
    Put(out, element->localName());
    if (element->HasID()) {
      out.Append('#');
      Put(out, element->GetIdAttribute());
    }
    if (element->HasClass()) {
      const SpaceSplitString& names = element->ClassNames();
      for (wtf_size_t k = 0; k < names.size() && k < 3; ++k) {
        out.Append('.');
        Put(out, names[k]);
      }
    }
  } else if (const auto* text = DynamicTo<CharacterData>(node)) {
    Put(out, node.nodeName());
    out.Append(' ');
    Put(out, text->data());
  } else {
    Put(out, node.nodeName());
  }
  return out.ToString();
}

std::optional<String> NodeChanges::StyleOf(const Element& element) {
  const base::TimeTicks begin = base::TimeTicks::Now();
  if (begin < g_ready) {
    return std::nullopt;
  }
  String text = element.getAttribute(html_names::kStyleAttr).GetString();
  g_read += base::TimeTicks::Now() - begin;
  return text;
}

void NodeChanges::Add(Node* node,
                      Kind kind,
                      const String& full,
                      Value before,
                      Value after) {
  if (!node || !node->GetExecutionContext()) {
    return;
  }
  v8::Isolate* isolate = node->GetExecutionContext()->GetIsolate();
  if (!isolate || !isolate->InContext()) {
    return;
  }
  ThreadDebugger* debugger = ThreadDebugger::From(isolate);
  if (!debugger || !debugger->GetV8Inspector()->courseRecorded()) {
    return;
  }
  const base::TimeTicks begin = base::TimeTicks::Now();
  spent_ -= (begin - window_) * kShare;
  spent_ = std::max(spent_, base::TimeDelta()) + g_read;
  g_read = base::TimeDelta();
  window_ = begin;
  Change change{kind, Cut(full, kNameLimit)};
  change.time = begin;
  if (spent_ < kBurst) {
    v8_inspector::V8StackTraceId id =
        debugger->GetV8Inspector()->storeCurrentStackTrace(
            ToV8InspectorStringView(change.name));
    if (id.IsInvalid()) {
      return;
    }
    change.stack = ToCoreString(id.ToString());
    const std::optional<String> old = before();
    change.partial = !old;
    change.before = Cut(old.value_or(String()), kValueLimit);
    change.after = Cut(after().value_or(String()), kValueLimit);
  } else if (!entries_.Contains(node)) {
    return;
  }
  auto result = entries_.insert(node, nullptr);
  if (result.is_new_entry) {
    result.stored_value->value = MakeGarbageCollected<Entry>();
  }
  Vector<Change>& list = result.stored_value->value->list;
  for (wtf_size_t k = 0; k < list.size(); ++k) {
    if (list[k].kind == kind && list[k].name == change.name) {
      list.EraseAt(k);
      break;
    }
  }
  if (list.size() > kListLimit) {
    list.EraseAt(0);
  }
  list.push_back(std::move(change));
  const base::TimeTicks end = base::TimeTicks::Now();
  spent_ += end - begin;
  if (spent_ >= kBurst) {
    g_ready = end + (spent_ - kBurst) / kShare;
  }
}

const Vector<NodeChanges::Change>* NodeChanges::Of(Node* node) const {
  auto it = entries_.find(node);
  return it == entries_.end() ? nullptr : &it->value->list;
}

void NodeChanges::Trace(Visitor* visitor) const {
  visitor->Trace(entries_);
}

}
