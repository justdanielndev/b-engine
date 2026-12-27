#include "engine/media.h"

#include <algorithm>
#include <utility>

#include "base/containers/flat_map.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/media_session.h"
#include "content/public/browser/media_session_client.h"
#include "content/public/browser/picture_in_picture_window_controller.h"
#include "content/public/browser/video_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents.h"
#include "services/media_session/public/cpp/media_image.h"
#include "services/media_session/public/cpp/media_metadata.h"
#include "services/media_session/public/cpp/media_position.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"

namespace engine {

using media_session::mojom::MediaPlaybackState;
using media_session::mojom::MediaSessionAction;
using media_session::mojom::MediaSessionImageType;
using media_session::mojom::MediaSessionInfo;

namespace {

constexpr int kPlainSize = 64;

class Discreet : public content::MediaSessionClient {
 public:
  bool ShouldHideMetadata(content::BrowserContext* context) const override {
    return context->IsOffTheRecord();
  }
  std::u16string GetTitlePlaceholder() const override { return u"\u2026"; }
  std::u16string GetSourceTitlePlaceholder() const override { return {}; }
  std::u16string GetArtistPlaceholder() const override { return {}; }
  std::u16string GetAlbumPlaceholder() const override { return {}; }
  SkBitmap GetThumbnailPlaceholder() const override {
    SkBitmap plain;
    plain.allocN32Pixels(kPlainSize, kPlainSize);
    plain.eraseColor(SK_ColorDKGRAY);
    return plain;
  }
};

}

void SetUpMedia() {
  static base::NoDestructor<Discreet> discreet;
}

Media::Media(content::MediaSession* session, base::RepeatingClosure changed)
    : changed_(std::move(changed)) {
  session->AddObserver(receiver_.BindNewPipeAndPassRemote());
}

Media::~Media() = default;

std::string Media::Read() const {
  if (!info_ || info_->state == MediaSessionInfo::SessionState::kInactive ||
      !info_->is_controllable) {
    return std::string();
  }
  auto can = [&](MediaSessionAction action) {
    return std::ranges::contains(actions_, action);
  };
  base::DictValue text;
  text.Set("playing", info_->playback_state == MediaPlaybackState::kPlaying);
  text.Set("muted", info_->muted);
  text.Set("discreet", info_->hide_metadata);
  text.Set("next", can(MediaSessionAction::kNextTrack));
  text.Set("previous", can(MediaSessionAction::kPreviousTrack));
  text.Set("seek", can(MediaSessionAction::kSeekTo));
  text.Set("float", can(MediaSessionAction::kEnterPictureInPicture));
  if (metadata_) {
    text.Set("title", metadata_->title);
    text.Set("artist", metadata_->artist);
    text.Set("album", metadata_->album);
  }
  if (position_ && !position_->duration().is_inf()) {
    text.Set("length", position_->duration().InSecondsF());
    text.Set("at", position_->GetPositionAtTime(position_->last_updated_time())
                       .InSecondsF());
    text.Set("since", since_.InSecondsFSinceUnixEpoch());
    text.Set("speed", position_->playback_rate());
  }
  base::ListValue pictures;
  for (const media_session::MediaImage& image : images_) {
    pictures.Append(image.src.spec());
  }
  text.Set("pictures", std::move(pictures));
  return base::WriteJson(text).value_or(std::string());
}

bool Media::Do(content::WebContents* contents, EngineAction action) {
  using Suspend = content::MediaSession::SuspendType;
  content::MediaSession* session = content::MediaSession::GetIfExists(contents);
  switch (action) {
    case EnginePlay:
    case EnginePause:
    case EngineNext:
    case EnginePrevious:
    case EnginePopOut:
      break;
    case EnginePopIn:
      if (contents->HasPictureInPictureVideo()) {
        content::PictureInPictureWindowController::
            GetOrCreateVideoPictureInPictureController(contents)
                ->Close(false);
      }
      return true;
    default:
      return false;
  }
  if (!session) {
    return true;
  }
  if (action == EnginePlay) {
    session->Resume(Suspend::kUI);
  } else if (action == EnginePause) {
    session->Suspend(Suspend::kUI);
  } else if (action == EngineNext) {
    session->NextTrack();
  } else if (action == EnginePrevious) {
    session->PreviousTrack();
  } else {
    session->EnterPictureInPicture();
  }
  return true;
}

void Media::Seek(content::WebContents* contents, double seconds) {
  if (content::MediaSession* session =
          content::MediaSession::GetIfExists(contents)) {
    session->SeekTo(base::Seconds(seconds));
  }
}

void Media::Volume(content::WebContents* contents, double volume) {
  content::MediaSession* session = content::MediaSession::Get(contents);
  if (volume < 1) {
    session->SetDuckingVolumeMultiplier(std::max(volume, 0.0));
    session->StartDucking();
  } else {
    session->StopDucking();
  }
}

void Media::MediaSessionInfoChanged(
    media_session::mojom::MediaSessionInfoPtr info) {
  info_ = std::move(info);
  changed_.Run();
}

void Media::MediaSessionMetadataChanged(
    const std::optional<media_session::MediaMetadata>& metadata) {
  metadata_ = metadata;
  changed_.Run();
}

void Media::MediaSessionActionsChanged(
    const std::vector<MediaSessionAction>& actions) {
  actions_ = actions;
  changed_.Run();
}

void Media::MediaSessionImagesChanged(
    const base::flat_map<MediaSessionImageType,
                         std::vector<media_session::MediaImage>>& images) {
  auto found = images.find(MediaSessionImageType::kArtwork);
  images_ = found == images.end() ? std::vector<media_session::MediaImage>()
                                  : found->second;
  changed_.Run();
}

void Media::MediaSessionPositionChanged(
    const std::optional<media_session::MediaPosition>& position) {
  position_ = position;
  if (position_) {
    since_ = base::Time::Now() -
             (base::TimeTicks::Now() - position_->last_updated_time());
  }
  changed_.Run();
}

}
