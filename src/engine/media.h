#ifndef ENGINE_MEDIA_H_
#define ENGINE_MEDIA_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/time/time.h"
#include "engine/engine.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "services/media_session/public/mojom/media_session.mojom.h"

namespace content {
class MediaSession;
class WebContents;
}

namespace engine {

void SetUpMedia();

class Media : public media_session::mojom::MediaSessionObserver {
 public:
  Media(content::MediaSession* session, base::RepeatingClosure changed);
  ~Media() override;

  std::string Read() const;
  static bool Do(content::WebContents* contents, EngineAction action);
  static void Seek(content::WebContents* contents, double seconds);
  static void Volume(content::WebContents* contents, double volume);

 private:
  void MediaSessionInfoChanged(
      media_session::mojom::MediaSessionInfoPtr info) override;
  void MediaSessionMetadataChanged(
      const std::optional<media_session::MediaMetadata>& metadata) override;
  void MediaSessionActionsChanged(
      const std::vector<media_session::mojom::MediaSessionAction>& actions)
      override;
  void MediaSessionImagesChanged(
      const base::flat_map<media_session::mojom::MediaSessionImageType,
                           std::vector<media_session::MediaImage>>& images)
      override;
  void MediaSessionPositionChanged(
      const std::optional<media_session::MediaPosition>& position) override;

  media_session::mojom::MediaSessionInfoPtr info_;
  std::optional<media_session::MediaMetadata> metadata_;
  std::vector<media_session::mojom::MediaSessionAction> actions_;
  std::vector<media_session::MediaImage> images_;
  std::optional<media_session::MediaPosition> position_;
  base::Time since_;
  base::RepeatingClosure changed_;
  mojo::Receiver<media_session::mojom::MediaSessionObserver> receiver_{this};
};

}

#endif
