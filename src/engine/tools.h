#ifndef ENGINE_TOOLS_H_
#define ENGINE_TOOLS_H_

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/devtools_frontend_host.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/engine.h"

namespace engine {

inline constexpr std::string_view kToolsHost = "tools.invalid";

class Tools : public content::WebContentsObserver,
              public content::WebContentsUserData<Tools>,
              public content::DevToolsAgentHostClient {
 public:
  static EngineTab Open(content::WebContents* page, int x, int y);
  static void Close(content::WebContents* page);

  ~Tools() override;

 private:
  friend class content::WebContentsUserData<Tools>;

  Tools(content::WebContents* contents,
        content::WebContents* page,
        int x,
        int y);

  static Tools* For(content::WebContents* page);

  void Attach();
  bool Secret();
  void Call(const std::string& method,
            base::Value first = {},
            base::Value second = {});
  void Acknowledge(int id, base::Value value);
  void Heard(base::DictValue message);
  void SendPreferences(int id, base::DictValue preferences);
  void Send();

  void ReadyToCommitNavigation(content::NavigationHandle* handle) override;
  void PrimaryMainDocumentElementAvailable() override;
  void WebContentsDestroyed() override;

  void DispatchProtocolMessage(content::DevToolsAgentHost* host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* host) override;

  base::WeakPtr<content::WebContents> page_;
  int x_;
  int y_;
  scoped_refptr<content::DevToolsAgentHost> host_;
  std::unique_ptr<content::DevToolsFrontendHost> frontend_;
  std::deque<std::string> waiting_;
  size_t sent_ = 0;
  std::map<std::string, size_t> latest_;
  bool taking_ = false;
  base::WeakPtrFactory<Tools> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
