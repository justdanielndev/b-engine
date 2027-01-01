#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_WAYS_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_WAYS_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"

namespace blink {

class WebLocalFrame;

struct WaysLink {
  void (*here)(WebLocalFrame* frame,
               const std::vector<std::string>& make,
               const std::vector<std::string>& use);
  void (*picked)(WebLocalFrame* frame,
                 base::OnceCallback<void(const std::string& id)> done);
  void (*over)(WebLocalFrame* frame,
               bool silent,
               const std::string& passkey,
               base::OnceClosure done);
  void (*look)(WebLocalFrame* frame);
  void (*told)(WebLocalFrame* frame, const std::string& id, bool has);
  void (*drop)(WebLocalFrame* frame);
};

inline const WaysLink* g_ways = nullptr;

void WaysBefore(WebLocalFrame* frame, const std::string& id);
void WaysAfter(WebLocalFrame* frame, const std::string& id);

}

#endif
