#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_NODE_CHANGES_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_NODE_CHANGES_H_

#include <optional>

#include "base/functional/function_ref.h"
#include "base/time/time.h"
#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {

class Element;
class Node;

class CORE_EXPORT NodeChanges final : public GarbageCollected<NodeChanges> {
 public:
  enum class Kind { kAttribute, kChildList, kCharacterData };
  using Value = base::FunctionRef<std::optional<String>()>;

  struct Change {
    Kind kind;
    String name;
    String before;
    String after;
    base::TimeTicks time;
    String stack;
    bool partial = false;
  };

  class Entry final : public GarbageCollected<Entry> {
   public:
    void Trace(Visitor*) const {}
    Vector<Change> list;
  };

  static String NameOf(const Node&);
  static std::optional<String> StyleOf(const Element&);

  void Add(Node*, Kind, const String& name, Value before, Value after);
  const Vector<Change>* Of(Node*) const;
  void Trace(Visitor*) const;

 private:
  HeapHashMap<WeakMember<Node>, Member<Entry>> entries_;
  base::TimeTicks window_;
  base::TimeDelta spent_;
};

}

#endif
