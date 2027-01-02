#ifndef ENGINE_MATE_H_
#define ENGINE_MATE_H_

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/weak_ptr.h"
#include "content/public/browser/weak_document_ptr.h"
#include "base/timer/timer.h"
#include "base/time/time.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/engine.h"
#include "ui/gfx/geometry/point_f.h"

namespace engine {

class Mate : public content::WebContentsObserver,
             public content::WebContentsUserData<Mate>,
             public content::DevToolsAgentHostClient {
 public:
  using Done = base::OnceCallback<void(const std::string&)>;

  static bool Join(content::WebContents* contents, bool on);
  static Mate* Of(content::WebContents* contents);

  ~Mate() override;

  void Look(Done done);
  void Act(base::DictValue what, Done done);

 private:
  friend class content::WebContentsUserData<Mate>;

  struct Task {
    base::DictValue what;
    Done done;
  };

  struct Sight {
    std::string address;
    std::string title;
    std::vector<std::string> lines;
  };

  using Heard = base::OnceCallback<void(base::DictValue)>;
  using Seen = base::OnceCallback<void(Sight)>;

  explicit Mate(content::WebContents* contents);

  void Send(const std::string& method, base::DictValue params, Heard heard);
  void Tell(const std::string& method, base::DictValue params);
  void See(Seen seen, int tries = 3);

  void Next();
  void Begin();
  void Find(bool again);
  void Found(bool again, base::Value value);
  void Reach(base::DictValue at);
  void Press(const std::string& button, int count);
  void Type();
  void Key(const std::string& name);
  void Settle(int last, base::TimeTicks since);
  void Settled(Sight sight);
  void Finish(base::DictValue result);
  void Refuse(const std::string& why);
  void Late();
  std::string Text(const char* name);
  content::RenderFrameHost* Frame(const std::string& on);

  void DidGetUserInteraction(const blink::WebInputEvent& event) override;
  void WebContentsDestroyed() override;
  void DispatchProtocolMessage(content::DevToolsAgentHost* host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* host) override;

  scoped_refptr<content::DevToolsAgentHost> host_;
  base::ScopedClosureRunner awake_;
  int next_ = 1;
  std::map<int, Heard> waiting_;
  std::vector<std::string> before_;
  std::deque<Task> tasks_;
  bool busy_ = false;
  base::TimeTicks touched_;
  base::TimeTicks asked_;
  gfx::PointF at_;
  bool pointed_ = false;
  std::vector<content::WeakDocumentPtr> shown_;
  content::WeakDocumentPtr target_;
  base::OneShotTimer late_;
  base::WeakPtrFactory<Mate> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
