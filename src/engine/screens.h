#ifndef ENGINE_SCREENS_H_
#define ENGINE_SCREENS_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "content/public/browser/presentation_request.h"
#include "content/public/browser/presentation_service_delegate.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/engine.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/mojom/presentation/presentation.mojom.h"

namespace engine {

class Screens : public content::ControllerPresentationServiceDelegate,
                public content::WebContentsUserData<Screens> {
 public:
  using Frame = std::pair<int, int>;

  ~Screens() override;

  static void Tell(bool any);
  static void Drop();
  static Screens* With(EngineRequest request);

  bool Offer();
  void Say(EngineRequest request, const std::string& text);
  void End(EngineRequest request, bool over);

  void AddObserver(int process, int frame, Observer* observer) override;
  void RemoveObserver(int process, int frame) override;
  void Reset(int process, int frame) override;
  bool AddScreenAvailabilityListener(
      int process,
      int frame,
      content::PresentationScreenAvailabilityListener* listener) override;
  void RemoveScreenAvailabilityListener(
      int process,
      int frame,
      content::PresentationScreenAvailabilityListener* listener) override;
  void SetDefaultPresentationUrls(
      const content::PresentationRequest& request,
      content::DefaultPresentationConnectionCallback callback) override;
  void StartPresentation(
      const content::PresentationRequest& request,
      content::PresentationConnectionCallback done,
      content::PresentationConnectionErrorCallback failed) override;
  void ReconnectPresentation(
      const content::PresentationRequest& request,
      const std::string& id,
      content::PresentationConnectionCallback done,
      content::PresentationConnectionErrorCallback failed) override;
  void CloseConnection(int process, int frame, const std::string& id) override;
  void Terminate(int process, int frame, const std::string& id) override;
  std::unique_ptr<media::FlingingController> GetFlingingController(
      int process,
      int frame,
      const std::string& id) override;
  void ListenForConnectionStateChange(
      int process,
      int frame,
      const blink::mojom::PresentationInfo& connection,
      const content::PresentationConnectionStateChangedCallback& changed)
      override;

 private:
  friend class content::WebContentsUserData<Screens>;

  class Line;

  explicit Screens(content::WebContents* contents);

  EngineTab tab();
  void Start(const content::PresentationRequest& request,
             const std::string& id,
             content::PresentationConnectionCallback done,
             content::PresentationConnectionErrorCallback failed);
  void Answered(int turn,
                const content::PresentationRequest& request,
                const std::string& id,
                content::PresentationConnectionCallback done,
                content::PresentationConnectionErrorCallback failed,
                bool yes,
                const std::string& text);
  void Told();
  Line* Find(int process, int frame, const std::string& id);

  std::map<Frame, raw_ptr<Observer>> observers_;
  std::map<raw_ptr<content::PresentationScreenAvailabilityListener>, Frame>
      listeners_;
  std::optional<content::PresentationRequest> usual_;
  content::DefaultPresentationConnectionCallback usual_done_;
  std::map<int, EngineRequest> asked_;
  int turn_ = 0;
  int starting_ = 0;
  std::map<EngineRequest, std::unique_ptr<Line>> lines_;
  base::WeakPtrFactory<Screens> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
