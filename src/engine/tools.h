#ifndef ENGINE_TOOLS_H_
#define ENGINE_TOOLS_H_

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/devtools_frontend_host.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/engine.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {

inline constexpr std::string_view kToolsHost = "tools.invalid";

class Tools : public content::WebContentsObserver,
              public content::WebContentsUserData<Tools>,
              public content::DevToolsAgentHostClient {
 public:
  static EngineTab Open(content::WebContents* page, int x, int y);
  static void Close(content::WebContents* page);
  static void Unstage(content::WebContents* page);
  static const Tools* Around(content::WebContents* contents);

  ~Tools() override;

  void Color(uint32_t color);
  void Corner(int radius);
  void Tell(std::string_view text);
  content::WebContents* Stage(std::unique_ptr<content::WebContents> contents);
  void Unstage();
  bool dark() const { return dark_; }

 private:
  friend class content::WebContentsUserData<Tools>;

  Tools(content::WebContents* contents,
        content::WebContents* page,
        int x,
        int y);

  class Page;

  static Tools* For(content::WebContents* page);

  SkColor Ground() const;
  void Paint();
  void Leave();
  void Place(const base::ListValue& bounds);

  void Attach();
  bool Secret();
  void Call(const std::string& method,
            base::Value first = {},
            base::Value second = {});
  void Acknowledge(int id, base::Value value);
  void Refuse(const std::string& asked);
  void Heard(base::DictValue message);
  void SendPreferences(int id, base::DictValue preferences);
  void Send();
  void Release();

  void ReadyToCommitNavigation(content::NavigationHandle* handle) override;
  void PrimaryMainDocumentElementAvailable() override;
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override;
  void WebContentsDestroyed() override;

  void DispatchProtocolMessage(content::DevToolsAgentHost* host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* host) override;
  void WhenReady(base::OnceClosure done) override;

  base::WeakPtr<content::WebContents> page_;
  std::unique_ptr<Page> watch_;
  std::optional<SkColor> told_;
  SkColor ground_ = SK_ColorTRANSPARENT;
  EngineTab self_ = 0;
  EngineTab seen_ = 0;
  EngineTab stage_ = 0;
  gfx::Rect placed_;
  int corner_ = 16;
  bool dark_ = true;
  bool ready_ = false;
  int x_;
  int y_;
  scoped_refptr<content::DevToolsAgentHost> host_;
  std::unique_ptr<content::DevToolsFrontendHost> frontend_;
  std::deque<std::string> waiting_;
  size_t sent_ = 0;
  size_t size_ = 0;
  std::vector<base::OnceClosure> held_;
  base::OneShotTimer late_;
  std::map<std::string, size_t> latest_;
  bool taking_ = false;
  base::WeakPtrFactory<Tools> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
