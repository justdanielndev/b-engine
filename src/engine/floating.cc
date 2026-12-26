#include "engine/floating.h"

#include <algorithm>
#include <string>
#include <utility>

#include "content/public/browser/overlay_window.h"
#include "content/public/browser/video_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr int kWidth = 480;

class Floating : public content::VideoOverlayWindow {
 public:
  explicit Floating(EngineTab tab) : tab_(tab) {}

  ~Floating() override { Drop(); }

 private:
  bool IsActive() const override { return false; }
  void Close() override { Drop(); }
  void ShowInactive() override { Tell(); }
  void Hide() override { Drop(); }
  bool IsVisible() const override { return shown_; }

  gfx::Rect GetBounds() override {
    return gfx::Rect(screen_ ? screen_->Size() : Fitted());
  }

  void UpdateNaturalSize(const gfx::Size& size) override {
    if (natural_ != size) {
      natural_ = size;
      if (shown_) {
        Tell();
      }
    }
  }

  void SetSurfaceId(const viz::SurfaceId& surface) override {
    if (!screen_) {
      screen_ = MakeScreen(tab_, Fitted());
    }
    screen_->Show(surface);
  }

  void SetPlaybackState(PlaybackState state) override {}
  void SetPlayPauseButtonVisibility(bool on) override {}
  void SetSkipAdButtonVisibility(bool on) override {}
  void SetNextTrackButtonVisibility(bool on) override {}
  void SetPreviousTrackButtonVisibility(bool on) override {}
  void SetHidePictureInPictureButtonVisibility(bool on) override {}
  void SetMicrophoneMuted(bool muted) override {}
  void SetCameraState(bool on) override {}
  void SetMediaMuted(bool muted) override {}
  void SetToggleMicrophoneButtonVisibility(bool on) override {}
  void SetToggleCameraButtonVisibility(bool on) override {}
  void SetHangUpButtonVisibility(bool on) override {}
  void SetNextSlideButtonVisibility(bool on) override {}
  void SetPreviousSlideButtonVisibility(bool on) override {}
  void SetMediaPosition(const media_session::MediaPosition& at) override {}
  void SetSourceTitle(const std::u16string& title) override {}
  void SetFaviconImages(
      const std::vector<media_session::MediaImage>& images) override {}
  void SetPlaybackControlsVisibility(bool on) override {}
  void SetImmersiveVideoOptions(
      const content::ImmersiveOptions& options) override {}

  gfx::Size Fitted() const {
    return natural_.IsEmpty()
               ? gfx::Size(kWidth, kWidth * 9 / 16)
               : gfx::Size(kWidth, std::max(1, kWidth * natural_.height() /
                                                   natural_.width()));
  }

  void Tell() {
    shown_ = true;
    Host().floated(tab_, screen_ ? screen_->View() : nullptr,
                   natural_.width(), natural_.height());
  }

  void Drop() {
    if (std::exchange(shown_, false)) {
      Host().floated(tab_, nullptr, 0, 0);
    }
  }

  const EngineTab tab_;
  bool shown_ = false;
  gfx::Size natural_;
  std::unique_ptr<Screen> screen_;
};

}

std::unique_ptr<content::VideoOverlayWindow> MakeFloating(
    content::VideoPictureInPictureWindowController* controller) {
  return std::make_unique<Floating>(Tab::IdOf(controller->GetWebContents()));
}

}
