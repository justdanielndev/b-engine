#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_STILL_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_STILL_H_

#include "third_party/blink/renderer/core/core_export.h"

namespace blink {

class Document;
class ExecutionContext;

void StillMedia(Document* document, bool on);
CORE_EXPORT bool IsStill(ExecutionContext* context);

}

#endif
