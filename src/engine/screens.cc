#include "engine/screens.h"

#include <algorithm>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/task/single_thread_task_runner.h"
#include "base/unguessable_token.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/presentation_screen_availability_listener.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "media/base/flinging_controller.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

using blink::mojom::PresentationConnectionCloseReason;
using blink::mojom::PresentationConnectionState;
using blink::mojom::PresentationErrorType;
using blink::mojom::ScreenAvailability;

constexpr size_t kMostText = 1024 * 1024;

bool g_any = false;

bool Casts(const GURL& url) {
  return url.SchemeIs("cast") ||
         (url.SchemeIs("https") && url.host() == "google.com" &&
          url.path() == "/cast");
}

Screens::Frame FrameOf(const content::PresentationRequest& request) {
  return {request.render_frame_host_id.child_id.GetUnsafeValue(),
          request.render_frame_host_id.frame_routing_id};
}

void Fail(content::PresentationConnectionErrorCallback failed,
          PresentationErrorType type,
          const char* text) {
  if (failed) {
    std::move(failed).Run(blink::mojom::PresentationError(type, text));
  }
}

}

class Screens::Line : public blink::mojom::PresentationConnection {
 public:
  Line(Screens* screens,
       EngineRequest request,
       Frame frame,
       const GURL& url,
       const std::string& id)
      : screens_(screens), request_(request), frame_(frame), url_(url), id_(id) {}

  bool from(const Frame& frame) const { return frame_ == frame; }

  blink::mojom::PresentationConnectionResultPtr Open() {
    auto result = blink::mojom::PresentationConnectionResult::New(
        blink::mojom::PresentationInfo::New(url_, id_),
        ours_.BindNewPipeAndPassRemote(), theirs_.BindNewPipeAndPassReceiver());
    ours_.set_disconnect_handler(
        base::BindOnce(&Line::Left, base::Unretained(this)));
    theirs_->DidChangeState(PresentationConnectionState::CONNECTED);
    return result;
  }

  void OnMessage(
      blink::mojom::PresentationConnectionMessagePtr message) override {
    if (message->is_message() && message->get_message().size() <= kMostText) {
      Host().play(screens_->tab(), request_, EngineCastSaid,
                  Text(message->get_message()));
    }
  }

  void DidChangeState(PresentationConnectionState state) override {}

  void DidClose(PresentationConnectionCloseReason reason) override { Left(); }

  void Say(const std::string& text) {
    theirs_->OnMessage(
        blink::mojom::PresentationConnectionMessage::NewMessage(text));
  }

  void End(bool over) {
    content::PresentationConnectionStateChangeInfo info(
        over ? PresentationConnectionState::TERMINATED
             : PresentationConnectionState::CLOSED);
    info.close_reason = PresentationConnectionCloseReason::CLOSED;
    if (over) {
      theirs_->DidChangeState(PresentationConnectionState::TERMINATED);
    } else {
      theirs_->DidClose(PresentationConnectionCloseReason::CLOSED);
    }
    if (changed_) {
      changed_.Run(info);
    }
  }

  void Listen(const content::PresentationConnectionStateChangedCallback& to) {
    changed_ = to;
  }

  const std::string& id() const { return id_; }
  const Frame& frame() const { return frame_; }
  EngineRequest request() const { return request_; }

 private:
  void Left() {
    Screens* screens = screens_;
    const EngineRequest request = request_;
    if (auto line = screens->lines_.extract(request)) {
      Host().play(screens->tab(), request, EngineCastLeft, Text(""));
    }
  }

  const raw_ptr<Screens> screens_;
  const EngineRequest request_;
  const Frame frame_;
  const GURL url_;
  const std::string id_;
  content::PresentationConnectionStateChangedCallback changed_;
  mojo::Receiver<blink::mojom::PresentationConnection> ours_{this};
  mojo::Remote<blink::mojom::PresentationConnection> theirs_;
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Screens);

Screens::Screens(content::WebContents* contents)
    : content::WebContentsUserData<Screens>(*contents) {}

Screens::~Screens() {
  const auto asked = std::exchange(asked_, {});
  for (const auto& [turn, request] : asked) {
    Forget(request);
  }
  const auto lines = std::exchange(lines_, {});
  for (const auto& [request, line] : lines) {
    Host().play(0, request, EngineCastLeft, Text(""));
  }
  const auto observers = std::exchange(observers_, {});
  for (const auto& [frame, observer] : observers) {
    observer->OnDelegateDestroyed();
  }
}

EngineTab Screens::tab() {
  return Tab::IdOf(&GetWebContents());
}

void Screens::Tell(bool any) {
  if (std::exchange(g_any, any) == any) {
    return;
  }
  Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
    if (Screens* screens = FromWebContents(contents)) {
      screens->Told();
    }
  }));
}

void Screens::Drop() {
  Tell(false);
  Tab::ForEach(base::BindRepeating([](content::WebContents* contents) {
    if (Screens* screens = FromWebContents(contents)) {
      auto lines = std::exchange(screens->lines_, {});
      for (auto& [request, line] : lines) {
        line->End(false);
      }
    }
  }));
}

Screens* Screens::With(EngineRequest request) {
  Screens* found = nullptr;
  Tab::ForEach(base::BindRepeating(
      [](Screens** found, EngineRequest request,
         content::WebContents* contents) {
        Screens* screens = FromWebContents(contents);
        if (screens && screens->lines_.contains(request)) {
          *found = screens;
        }
      },
      base::Unretained(&found), request));
  return found;
}

bool Screens::Offer() {
  if (!usual_ || starting_) {
    return false;
  }
  Start(*usual_, std::string(),
        base::BindOnce(
            [](content::DefaultPresentationConnectionCallback done,
               blink::mojom::PresentationConnectionResultPtr result) {
              done.Run(std::move(result));
            },
            usual_done_),
        base::DoNothing());
  return true;
}

void Screens::Say(EngineRequest request, const std::string& text) {
  auto it = lines_.find(request);
  if (it != lines_.end()) {
    it->second->Say(text);
  }
}

void Screens::End(EngineRequest request, bool over) {
  if (auto line = lines_.extract(request)) {
    line.mapped()->End(over);
  }
}

void Screens::AddObserver(int process, int frame, Observer* observer) {
  observers_[{process, frame}] = observer;
}

void Screens::RemoveObserver(int process, int frame) {
  observers_.erase({process, frame});
}

void Screens::Reset(int process, int frame) {
  const Frame which(process, frame);
  if (usual_ && FrameOf(*usual_) == which) {
    usual_.reset();
    usual_done_.Reset();
  }
  std::erase_if(listeners_,
                [&](const auto& one) { return one.second == which; });
  std::vector<EngineRequest> gone;
  for (const auto& [request, line] : lines_) {
    if (line->frame() == which) {
      gone.push_back(request);
    }
  }
  for (const EngineRequest request : gone) {
    lines_.erase(request);
    Host().play(tab(), request, EngineCastLeft, Text(""));
  }
}

void Screens::Told() {
  const auto all = listeners_;
  for (const auto& [listener, frame] : all) {
    if (listeners_.contains(listener)) {
      listener->OnScreenAvailabilityChanged(
          g_any && Casts(listener->GetAvailabilityUrl())
              ? ScreenAvailability::AVAILABLE
              : ScreenAvailability::UNAVAILABLE);
    }
  }
}

bool Screens::AddScreenAvailabilityListener(
    int process,
    int frame,
    content::PresentationScreenAvailabilityListener* listener) {
  const GURL url = listener->GetAvailabilityUrl();
  if (!Casts(url)) {
    listener->OnScreenAvailabilityChanged(
        ScreenAvailability::SOURCE_NOT_SUPPORTED);
    return false;
  }
  if (!listeners_.emplace(listener, Frame(process, frame)).second) {
    return false;
  }
  Host().play(tab(), 0, EngineCastWanted, Text(url.spec()));
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&Screens::Told, weak_.GetWeakPtr()));
  return true;
}

void Screens::RemoveScreenAvailabilityListener(
    int process,
    int frame,
    content::PresentationScreenAvailabilityListener* listener) {
  listeners_.erase(listener);
}

void Screens::SetDefaultPresentationUrls(
    const content::PresentationRequest& request,
    content::DefaultPresentationConnectionCallback callback) {
  if (request.presentation_urls.empty()) {
    usual_.reset();
    usual_done_.Reset();
    return;
  }
  usual_ = request;
  usual_done_ = std::move(callback);
}

void Screens::Start(const content::PresentationRequest& request,
                    const std::string& id,
                    content::PresentationConnectionCallback done,
                    content::PresentationConnectionErrorCallback failed) {
  if (id.empty() && starting_) {
    Fail(std::move(failed), PresentationErrorType::PREVIOUS_START_IN_PROGRESS,
         "One is starting already.");
    return;
  }
  std::vector<std::string> parts = {id};
  for (const GURL& url : request.presentation_urls) {
    if (Casts(url)) {
      parts.push_back(url.spec());
    }
  }
  if (parts.size() < 2) {
    Fail(std::move(failed), PresentationErrorType::NO_AVAILABLE_SCREENS,
         "No screens found.");
    return;
  }
  const int turn = ++turn_;
  if (id.empty()) {
    starting_ = turn;
  }
  asked_[turn] =
      Ask(tab(), EngineAskCast, request.frame_origin.Serialize(), Joined(parts),
          base::BindOnce(&Screens::Answered, weak_.GetWeakPtr(), turn, request,
                         id, std::move(done), std::move(failed)));
}

void Screens::Answered(int turn,
                       const content::PresentationRequest& request,
                       const std::string& id,
                       content::PresentationConnectionCallback done,
                       content::PresentationConnectionErrorCallback failed,
                       bool yes,
                       const std::string& text) {
  auto asked = asked_.extract(turn);
  const EngineRequest number = asked ? asked.mapped() : 0;
  if (starting_ == turn) {
    starting_ = 0;
  }
  if (!yes) {
    Fail(std::move(failed),
         id.empty() ? PresentationErrorType::PRESENTATION_REQUEST_CANCELLED
                    : PresentationErrorType::NO_PRESENTATION_FOUND,
         id.empty() ? "Dialog closed." : "No matching presentation found.");
    return;
  }
  GURL url(text);
  if (!std::ranges::contains(request.presentation_urls, url)) {
    url = request.presentation_urls.front();
  }
  auto line = std::make_unique<Line>(
      this, number,
      FrameOf(request),
      url,
      id.empty() || id == "auto-join"
          ? base::UnguessableToken::Create().ToString()
          : id);
  Line* open = line.get();
  lines_[number] = std::move(line);
  std::move(done).Run(open->Open());
}

void Screens::StartPresentation(
    const content::PresentationRequest& request,
    content::PresentationConnectionCallback done,
    content::PresentationConnectionErrorCallback failed) {
  Start(request, std::string(), std::move(done), std::move(failed));
}

void Screens::ReconnectPresentation(
    const content::PresentationRequest& request,
    const std::string& id,
    content::PresentationConnectionCallback done,
    content::PresentationConnectionErrorCallback failed) {
  Start(request, id.empty() ? "auto-join" : id, std::move(done),
        std::move(failed));
}

Screens::Line* Screens::Find(int process, int frame, const std::string& id) {
  for (const auto& [request, line] : lines_) {
    if (line->id() == id && line->from(Frame(process, frame))) {
      return line.get();
    }
  }
  return nullptr;
}

void Screens::CloseConnection(int process, int frame, const std::string& id) {
  if (Line* line = Find(process, frame, id)) {
    const EngineRequest request = line->request();
    End(request, false);
    Host().play(tab(), request, EngineCastLeft, Text(""));
  }
}

void Screens::Terminate(int process, int frame, const std::string& id) {
  if (Line* line = Find(process, frame, id)) {
    const EngineRequest request = line->request();
    End(request, true);
    Host().play(tab(), request, EngineCastEnded, Text(""));
  }
}

std::unique_ptr<media::FlingingController> Screens::GetFlingingController(
    int process,
    int frame,
    const std::string& id) {
  return nullptr;
}

void Screens::ListenForConnectionStateChange(
    int process,
    int frame,
    const blink::mojom::PresentationInfo& connection,
    const content::PresentationConnectionStateChangedCallback& changed) {
  if (Line* line = Find(process, frame, connection.id)) {
    line->Listen(changed);
  }
}

}

void EngineScreens(bool any) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Screens::Tell(any);
}

bool EngineCastTo(EngineTab tab) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  engine::Screens* screens =
      found ? engine::Screens::FromWebContents(found->web_contents()) : nullptr;
  return screens && screens->Offer();
}

void EngineCastSay(EngineRequest request, EngineText text) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (engine::Screens* screens = engine::Screens::With(request)) {
    screens->Say(request, std::string(engine::View(text)));
  }
}

void EngineCastEnd(EngineRequest request, bool over) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (engine::Screens* screens = engine::Screens::With(request)) {
    screens->End(request, over);
  }
}
