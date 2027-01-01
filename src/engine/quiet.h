#ifndef ENGINE_QUIET_H_
#define ENGINE_QUIET_H_

#include <map>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace engine {

class Quiet : public content::WebContentsObserver,
              public content::WebContentsUserData<Quiet>,
              public content::DevToolsAgentHostClient {
 public:
  static void Begin(content::WebContents* page);
  static void End(content::WebContents* page);

  ~Quiet() override;

  void Still(bool on);

 private:
  friend class content::WebContentsUserData<Quiet>;
  explicit Quiet(content::WebContents* page);

  static bool Keeps(content::RenderWidgetHost* widget);

  void Listen();
  bool Hear(const blink::WebMouseEvent& event);
  void Tell(const std::string& method, base::DictValue params);
  void Keep();
  void Asked(base::Value open);
  void GoOn();
  void Rest();

  void OnVisibilityChanged(content::Visibility visibility) override;
  void DidStartNavigation(content::NavigationHandle* handle) override;
  void RenderFrameHostChanged(content::RenderFrameHost* before,
                              content::RenderFrameHost* now) override;
  void DispatchProtocolMessage(content::DevToolsAgentHost* host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* host) override;

  bool on_ = true;
  bool still_ = false;
  bool kept_ = false;
  int last_ = 0;
  scoped_refptr<content::DevToolsAgentHost> host_;
  std::map<content::GlobalRenderFrameHostId,
           content::RenderWidgetHost::MouseEventCallback>
      ears_;
  base::RepeatingTimer again_;
  base::WeakPtrFactory<Quiet> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
