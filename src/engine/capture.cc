#include "engine/capture.h"

#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/mac/mac_util.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/bind_post_task.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/desktop_capture.h"
#include "content/public/browser/desktop_media_id.h"
#include "content/public/browser/media_capture_devices.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_media_capture_id.h"
#include "engine/host.h"
#include "engine/profile.h"
#include "engine/tab.h"
#include "media/mojo/mojom/display_media_information.mojom.h"
#include "services/network/public/mojom/permissions_policy/permissions_policy_feature.mojom.h"
#include "third_party/blink/public/common/mediastream/media_stream_request.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"

namespace engine {
namespace {

using blink::mojom::MediaStreamRequestResult;
using blink::mojom::MediaStreamType;

struct Running {
  EngineTab tab;
  uint32_t state;
  EngineTab shared;
  base::RepeatingClosure stop;
};

std::map<EngineRequest, Running>& All() {
  static base::NoDestructor<std::map<EngineRequest, Running>> all;
  return *all;
}

void Tell(EngineTab id) {
  if (Tab* tab = Tab::Find(id)) {
    tab->Changed(EngineCapture);
  }
}

class Session : public content::MediaStreamUI {
 public:
  Session(EngineTab tab, uint32_t state, EngineTab shared)
      : tab_(tab), state_(state), shared_(shared), id_(NextRequest()) {}

  ~Session() override {
    if (All().erase(id_)) {
      Tell(tab_);
      Tell(shared_);
    }
  }

 private:
  gfx::NativeViewId OnStarted(base::RepeatingClosure stop,
                              SourceCallback source,
                              const std::string& label,
                              std::vector<content::DesktopMediaID> screens,
                              StateChangeCallback change) override {
    All()[id_] = {tab_, state_, shared_, std::move(stop)};
    Tell(tab_);
    Tell(shared_);
    return 0;
  }

  void OnDeviceStoppedForSourceChange(const std::string& label,
                                      const content::DesktopMediaID& before,
                                      const content::DesktopMediaID& after,
                                      bool control) override {}
  void OnDeviceStopped(const std::string& label,
                       const content::DesktopMediaID& id) override {}

  const EngineTab tab_;
  const uint32_t state_;
  const EngineTab shared_;
  const EngineRequest id_;
};

void Refuse(content::MediaResponseCallback callback) {
  std::move(callback).Run(blink::mojom::StreamDevicesSet(),
                          MediaStreamRequestResult::PERMISSION_DENIED, nullptr);
}

void Give(EngineTab tab,
          EngineTab shared,
          MediaStreamType video,
          MediaStreamType audio,
          media::mojom::DisplayCaptureSurfaceType surface,
          content::DesktopMediaID id,
          content::MediaResponseCallback callback) {
  auto info = media::mojom::DisplayMediaInformation::New(
      surface, true, media::mojom::CursorCaptureType::ALWAYS, nullptr, 100);
  blink::mojom::StreamDevicesSet set;
  set.stream_devices.push_back(blink::mojom::StreamDevices::New());
  blink::MediaStreamDevice picture(video, id.ToString(), id.ToString());
  picture.display_media_info = info.Clone();
  set.stream_devices[0]->video_device = std::move(picture);
  if (audio != MediaStreamType::NO_SERVICE) {
    blink::MediaStreamDevice sound(audio, id.ToString(), id.ToString());
    sound.display_media_info = std::move(info);
    set.stream_devices[0]->audio_device = std::move(sound);
  }
  std::move(callback).Run(
      set, MediaStreamRequestResult::OK,
      std::make_unique<Session>(tab, EngineIsSharing, shared));
}

void Picked(EngineTab tab,
            content::DesktopMediaID::Type type,
            MediaStreamType video,
            content::MediaResponseCallback callback,
            webrtc::DesktopCapturer::Source source) {
  content::DesktopMediaID id(type, source.id);
  id.id_type = content::DesktopMediaID::IdType::kNativePickerSession;
  Give(tab, 0, video, MediaStreamType::NO_SERVICE,
       type == content::DesktopMediaID::TYPE_SCREEN
           ? media::mojom::DisplayCaptureSurfaceType::MONITOR
           : media::mojom::DisplayCaptureSurfaceType::WINDOW,
       id, std::move(callback));
}

void ShareTab(EngineTab from,
              EngineTab id,
              bool sound,
              MediaStreamType video,
              MediaStreamType audio,
              content::MediaResponseCallback callback) {
  Tab* tab = Tab::Find(id);
  if (!tab || tab->Hidden()) {
    Refuse(std::move(callback));
    return;
  }
  content::RenderFrameHost* frame =
      tab->web_contents()->GetPrimaryMainFrame();
  Give(from, id, video, sound ? audio : MediaStreamType::NO_SERVICE,
       media::mojom::DisplayCaptureSurfaceType::BROWSER,
       content::DesktopMediaID(
           content::DesktopMediaID::TYPE_WEB_CONTENTS,
           content::DesktopMediaID::kNullId,
           content::WebContentsMediaCaptureId(
               frame->GetProcess()->GetDeprecatedID(), frame->GetRoutingID())),
       std::move(callback));
}

void ShareAnswered(EngineTab tab,
                   MediaStreamType video,
                   MediaStreamType audio,
                   content::MediaResponseCallback callback,
                   bool yes,
                   const std::string& text) {
  const std::vector<std::string> parts = base::SplitString(
      text, " ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  uint64_t shared = 0;
  if (yes && parts.size() > 1 && parts[0] == "tab" &&
      base::StringToUint64(parts[1], &shared)) {
    ShareTab(tab, shared, parts.size() > 2 && parts[2] == "audio", video,
             audio, std::move(callback));
    return;
  }
  if (!yes || (text != "screen" && text != "window") ||
      base::mac::MacOSVersion() < 26'04'00) {
    Refuse(std::move(callback));
    return;
  }
  const auto type = text == "screen" ? content::DesktopMediaID::TYPE_SCREEN
                                     : content::DesktopMediaID::TYPE_WINDOW;
  auto [picked, rest] = base::SplitOnceCallback(std::move(callback));
  auto [cancelled, failed] = base::SplitOnceCallback(std::move(rest));
  content::GetIOThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&content::desktop_capture::OpenNativeScreenCapturePicker,
                     type, base::DoNothing(),
                     base::BindPostTaskToCurrentDefault(base::BindOnce(
                         &Picked, tab, type, video, std::move(picked))),
                     base::BindPostTaskToCurrentDefault(
                         base::BindOnce(&Refuse, std::move(cancelled))),
                     base::BindPostTaskToCurrentDefault(
                         base::BindOnce(&Refuse, std::move(failed)))));
}

std::optional<blink::MediaStreamDevice> Pick(
    const blink::MediaStreamDevices& devices,
    const std::vector<std::string>& wanted) {
  for (const std::string& id : wanted) {
    for (const blink::MediaStreamDevice& device : devices) {
      if (device.id == id) {
        return device;
      }
    }
  }
  return devices.empty() ? std::nullopt
                         : std::optional<blink::MediaStreamDevice>(devices[0]);
}

void DeviceAnswered(EngineTab tab,
                    content::MediaStreamRequest request,
                    bool audio,
                    bool video,
                    content::MediaResponseCallback callback,
                    bool yes,
                    const std::string&) {
  auto* frame = content::RenderFrameHost::FromID(request.render_process_id,
                                                 request.render_frame_id);
  if (yes && frame) {
    auto* kept = static_cast<Permissions*>(
        frame->GetBrowserContext()->GetPermissionControllerDelegate());
    for (const auto& [wanted, type] :
         {std::pair(audio, blink::PermissionType::AUDIO_CAPTURE),
          std::pair(video, blink::PermissionType::VIDEO_CAPTURE)}) {
      if (wanted) {
        kept->Hear(frame, request.url_origin, type);
      }
    }
  }
  if (!yes) {
    Refuse(std::move(callback));
    return;
  }
  blink::mojom::StreamDevicesSet set;
  auto* capture = content::MediaCaptureDevices::GetInstance();
  auto devices = blink::mojom::StreamDevices::New();
  if (audio) {
    devices->audio_device = Pick(capture->GetAudioCaptureDevices(),
                                 request.requested_audio_device_ids);
  }
  if (video) {
    devices->video_device = Pick(capture->GetVideoCaptureDevices(),
                                 request.requested_video_device_ids);
  }
  if ((audio && !devices->audio_device) || (video && !devices->video_device)) {
    std::move(callback).Run(set, MediaStreamRequestResult::NO_HARDWARE,
                            nullptr);
    return;
  }
  set.stream_devices.push_back(std::move(devices));
  std::move(callback).Run(
      set, MediaStreamRequestResult::OK,
      std::make_unique<Session>(tab,
                                (audio ? EngineUsesMicrophone : 0) |
                                    (video ? EngineUsesCamera : 0),
                                0));
}

}

uint32_t Capturing(EngineTab tab) {
  uint32_t state = 0;
  for (const auto& [id, one] : All()) {
    if (one.tab == tab) {
      state |= one.state;
    }
  }
  return state;
}

void StopCapture(EngineTab tab, bool shown) {
  std::vector<base::RepeatingClosure> stops;
  for (const auto& [id, one] : All()) {
    if ((shown ? one.shared : one.tab) == tab && one.stop) {
      stops.push_back(one.stop);
    }
  }
  for (const auto& stop : stops) {
    stop.Run();
  }
}

void Capture(EngineTab tab,
             content::WebContents* contents,
             const content::MediaStreamRequest& request,
             content::MediaResponseCallback callback) {
  using Feature = network::mojom::PermissionsPolicyFeature;
  const std::string site = request.url_origin.Serialize();
  auto* frame = content::RenderFrameHost::FromID(request.render_process_id,
                                                 request.render_frame_id);
  const auto lacks = [frame](Feature feature) {
    return !frame->IsFeatureEnabled(feature);
  };
  if (!frame || !frame->IsActive() ||
      (request.audio_type == MediaStreamType::DEVICE_AUDIO_CAPTURE &&
       lacks(Feature::kMicrophone)) ||
      (request.video_type == MediaStreamType::DEVICE_VIDEO_CAPTURE &&
       lacks(Feature::kCamera)) ||
      ((request.video_type == MediaStreamType::DISPLAY_VIDEO_CAPTURE ||
        request.video_type ==
            MediaStreamType::DISPLAY_VIDEO_CAPTURE_THIS_TAB) &&
       lacks(Feature::kDisplayCapture))) {
    Refuse(std::move(callback));
    return;
  }
  if (request.video_type == MediaStreamType::DISPLAY_VIDEO_CAPTURE ||
      request.video_type ==
          MediaStreamType::DISPLAY_VIDEO_CAPTURE_THIS_TAB) {
    const bool sound =
        request.audio_type == MediaStreamType::DISPLAY_AUDIO_CAPTURE;
    const bool here = request.video_type ==
                      MediaStreamType::DISPLAY_VIDEO_CAPTURE_THIS_TAB;
    Ask(tab, EngineAskScreen, site,
        Joined({here ? "this" : "any", sound ? "audio" : ""}),
        base::BindOnce(&ShareAnswered, tab, request.video_type,
                       request.audio_type, std::move(callback)));
    return;
  }
  const bool audio =
      request.audio_type == MediaStreamType::DEVICE_AUDIO_CAPTURE;
  const bool video =
      request.video_type == MediaStreamType::DEVICE_VIDEO_CAPTURE;
  if ((!audio && !video) ||
      (!audio && request.audio_type != MediaStreamType::NO_SERVICE) ||
      (!video && request.video_type != MediaStreamType::NO_SERVICE)) {
    std::move(callback).Run(blink::mojom::StreamDevicesSet(),
                            MediaStreamRequestResult::NOT_SUPPORTED, nullptr);
    return;
  }
  Ask(tab, EngineAskPermission, site,
      audio && video ? "microphone,camera"
      : audio        ? "microphone"
                     : "camera",
      base::BindOnce(&DeviceAnswered, tab, request, audio, video,
                     std::move(callback)));
}

}
