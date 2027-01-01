#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_DOM_INSERTED_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_DOM_INSERTED_H_

#include "third_party/blink/renderer/core/core_export.h"

namespace blink {

class ContainerNode;
class Node;

CORE_EXPORT extern void (*g_inserted)(ContainerNode& parent, Node& node);

}

#endif
