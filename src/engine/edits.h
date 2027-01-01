#ifndef ENGINE_EDITS_H_
#define ENGINE_EDITS_H_

#include <map>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_widget_host.h"

namespace blink {
class WebMouseEvent;
}

namespace content {
class NavigationHandle;
class RenderFrameHost;
class WebContents;
}

namespace gfx {
class PointF;
}

namespace engine {

class Tab;

void Dress(content::NavigationHandle* handle);
void HideFonts(bool on);
bool HidesFonts();
void HoldFrames(content::RenderFrameHost* frame, bool on);
void StillFrame(content::RenderFrameHost* frame, bool on);

class Picking {
 public:
  explicit Picking(Tab* tab);
  ~Picking();

  const std::string& found() const { return found_; }

 private:
  void Listen();
  bool Hear(content::GlobalRenderFrameHostId id,
            const blink::WebMouseEvent& event);
  void Look(content::RenderFrameHost* frame, const gfx::PointF& at, bool chosen);
  void Found(content::GlobalRenderFrameHostId id,
             bool chosen,
             const std::string& what);

  const raw_ptr<Tab> tab_;
  std::map<content::GlobalRenderFrameHostId,
           content::RenderWidgetHost::MouseEventCallback>
      ears_;
  std::string found_;
  int asked_ = 0;
  bool busy_ = false;
  bool chosen_ = false;
  base::RepeatingTimer again_;
  base::WeakPtrFactory<Picking> weak_{this};
};

}

#endif
