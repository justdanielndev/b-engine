#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_STILL_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_STILL_H_

#include "third_party/blink/public/platform/web_common.h"

namespace blink {

class WebLocalFrame;

BLINK_EXPORT void HoldStill(WebLocalFrame* frame, bool on);

}

#endif
