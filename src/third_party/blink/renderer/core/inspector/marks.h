#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_MARKS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_INSPECTOR_MARKS_H_

#include <memory>

#include "third_party/blink/renderer/core/inspector/protocol/protocol.h"

namespace blink {

class Node;

std::unique_ptr<protocol::DictionaryValue> BuildMarks(Node*,
                                                      float scale,
                                                      bool leads);
bool MarksMove();

}

#endif
