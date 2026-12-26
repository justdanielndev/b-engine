#ifndef ENGINE_PANE_H_
#define ENGINE_PANE_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "content/public/browser/frame_tree_node_id.h"
#include "engine/engine.h"

namespace base {
class FilePath;
}

namespace content {
class NavigationThrottleRegistry;
class RenderFrameHost;
class URLLoaderRequestInterceptor;
class WebContents;
}

namespace gfx {
class Rect;
}

namespace engine {

bool SetPaned(const std::string& id, bool on, bool save);
bool IsPaned(std::string_view id);
bool AnyPaned();

bool IsPane(content::WebContents* contents);
content::WebContents* BehindPane(content::WebContents* contents);
content::WebContents* ForAddon(content::WebContents* contents,
                               std::string_view id);

void StartPane(content::RenderFrameHost* frame);
void LeavePane(content::WebContents* contents);
void KeepPane(content::NavigationThrottleRegistry& registry);
bool IsPanePartition(const base::FilePath& path);
std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerPane(
    content::FrameTreeNodeId frame);

class PaneView {
 public:
  virtual ~PaneView() = default;
  virtual void Open(const std::vector<gfx::Rect>& boxes) = 0;
};

std::unique_ptr<PaneView> PlacePane(content::WebContents* page,
                                    content::WebContents* pane);
content::WebContents* PaneOf(EngineTab tab);
void ShowPane(EngineTab tab);
void DetachPane(EngineTab tab);

}

#endif
