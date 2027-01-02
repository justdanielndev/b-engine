#include "third_party/blink/renderer/core/inspector/course_note.h"

#include <algorithm>

#include "third_party/blink/renderer/core/dom/events/event.h"
#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/inspector/node_changes.h"
#include "third_party/blink/renderer/platform/bindings/thread_debugger.h"
#include "third_party/blink/renderer/platform/wtf/text/string_builder.h"
#include "v8/include/v8-inspector.h"

namespace blink {

void CourseNote::Begin(ExecutionContext* context,
                       const Event& event,
                       EventTarget& target) {
  if (!context) {
    return;
  }
  ThreadDebugger* debugger = ThreadDebugger::From(context->GetIsolate());
  if (!debugger || !debugger->GetV8Inspector()->courseRecorded()) {
    return;
  }
  inspector_ = debugger->GetV8Inspector();
  const String& type = event.type();
  Node* node = event.target() ? event.target()->ToNode() : nullptr;
  if (!node) {
    node = target.ToNode();
  }
  StringBuilder text;
  text.Append(StringView(type, 0, std::min(type.length(), 100u)));
  text.Append(event.isTrusted() ? " (event)\n"
                                : " (event, isTrusted: false)\n");
  text.Append(node ? NodeChanges::NameOf(*node)
                   : String(target.InterfaceName()));
  inspector_->courseNote(text.ToString().Utf8().c_str(), true);
}

void CourseNote::End() {
  inspector_->courseNote("", false);
}

}
