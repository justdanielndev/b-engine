#ifndef ENGINE_ROADS_H_
#define ENGINE_ROADS_H_

#include <stdint.h>

#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "content/public/browser/web_contents_observer.h"

class GURL;

namespace base {
class Time;
}

namespace engine {

using Needs = std::map<std::pair<std::string, bool>, double>;

class Road : public content::WebContentsObserver {
 public:
  explicit Road(content::WebContents* contents);
  ~Road() override;

 private:
  void DidStartNavigation(content::NavigationHandle* handle) override;
  void DidRedirectNavigation(content::NavigationHandle* handle) override;
  void DidFinishNavigation(content::NavigationHandle* handle) override;
  void ResourceLoadComplete(
      content::RenderFrameHost* frame,
      const content::GlobalRequestID& request,
      const GURL& original,
      const blink::mojom::ResourceLoadInfo& info) override;
  void DocumentOnLoadCompletedInPrimaryMainFrame() override;

  bool Learns();
  void Go(content::NavigationHandle* handle);

  bool counting_ = false;
  uint64_t turn_ = 0;
  std::string place_;
  std::string gone_;
  Needs needs_;
};

void OpenRoads();
void KeepRoads();
void ForgetRoads(std::string_view domain, base::Time from);

}

#endif
