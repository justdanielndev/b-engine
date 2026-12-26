#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "components/mirroring/browser/single_client_video_capture_host.h"
#include "components/mirroring/mojom/cast_message_channel.mojom.h"
#include "components/mirroring/mojom/mirroring_service.mojom.h"
#include "components/mirroring/mojom/resource_provider.mojom.h"
#include "components/mirroring/mojom/session_observer.mojom.h"
#include "components/mirroring/mojom/session_parameters.mojom.h"
#include "components/viz/host/gpu_client.h"
#include "content/public/browser/audio_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/desktop_media_id.h"
#include "content/public/browser/gpu_client.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/service_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/video_capture_device_launcher.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_media_capture_id.h"
#include "content/public/browser/web_contents_observer.h"
#include "engine/host.h"
#include "engine/mirror.h"
#include "engine/tab.h"
#include "media/mojo/mojom/audio_data_pipe.mojom.h"
#include "media/mojo/mojom/audio_input_stream.mojom.h"
#include "media/mojo/mojom/audio_stream_factory.mojom.h"
#include "media/mojo/services/mojo_video_encoder_metrics_provider_service.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/ip_address.h"
#include "services/audio/public/mojom/audio_service.mojom.h"
#include "services/metrics/public/cpp/ukm_source_id.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"
#include "ui/gfx/geometry/size.h"

namespace engine {
namespace {

using media::mojom::AudioInputStream;
using media::mojom::AudioInputStreamClient;
using media::mojom::AudioInputStreamObserver;

constexpr size_t kMostText = 64 * 1024;

class Deaf : public AudioInputStreamObserver {
  void DidStartRecording() override {}
};

class Mirror : public mirroring::mojom::SessionObserver,
               public mirroring::mojom::CastMessageChannel,
               public mirroring::mojom::ResourceProvider,
               public content::WebContentsObserver {
 public:
  Mirror(EngineRequest request, EngineTab tab, content::WebContents* contents)
      : content::WebContentsObserver(contents), request_(request), tab_(tab) {}

  void Start(const net::IPAddress& address,
             const std::string& name,
             const std::string& to) {
    content::ServiceProcessHost::Launch(
        service_.BindNewPipeAndPassReceiver(),
        content::ServiceProcessHost::Options()
            .WithDisplayName("Mirroring")
            .Pass());
    service_.set_disconnect_handler(
        base::BindOnce(&Mirror::Broke, base::Unretained(this), "gone"));
    auto about = mirroring::mojom::SessionParameters::New();
    about->type = mirroring::mojom::SessionType::AUDIO_AND_VIDEO;
    about->receiver_address = address;
    about->receiver_friendly_name = name;
    about->source_id = "sender-0";
    about->destination_id = to;
    service_->Start(std::move(about), gfx::Size(1920, 1080),
                    observer_.BindNewPipeAndPassRemote(),
                    provider_.BindNewPipeAndPassRemote(),
                    outbound_.BindNewPipeAndPassRemote(),
                    inbound_.BindNewPipeAndPassReceiver());
  }

  void Say(const std::string& space, const std::string& text) {
    inbound_->OnMessage(mirroring::mojom::CastMessage::New(space, text));
  }

  void OnError(mirroring::mojom::SessionError error) override {
    Broke(base::ToString(error).c_str());
  }
  void DidStart() override { Tell(EngineCastRuns, ""); }
  void DidStop() override { Broke("stopped"); }
  void LogInfoMessage(const std::string& message) override {}
  void LogErrorMessage(const std::string& message) override {}
  void OnSourceChanged() override {}
  void OnRemotingStateChanged(bool is_remoting) override {}

  void OnMessage(mirroring::mojom::CastMessagePtr message) override {
    if (message->json_format_data.size() <= kMostText) {
      Tell(EngineCastStream,
           Joined({message->message_namespace, message->json_format_data}));
    }
  }

  void BindGpu(mojo::PendingReceiver<viz::mojom::Gpu> receiver) override {
    gpu_ = content::CreateGpuClient(std::move(receiver),
                                    viz::mojom::GpuClientType::kCastMirroring);
  }

  void GetVideoCaptureHost(
      mojo::PendingReceiver<media::mojom::VideoCaptureHost> receiver) override {
    if (!web_contents()) {
      return;
    }
    content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
    content::DesktopMediaID id;
    id.type = content::DesktopMediaID::TYPE_WEB_CONTENTS;
    id.web_contents_id = content::WebContentsMediaCaptureId(
        frame->GetProcess()->GetDeprecatedID(), frame->GetRoutingID(), true);
    content::GetIOThreadTaskRunner({})->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](const std::string& id,
               mojo::PendingReceiver<media::mojom::VideoCaptureHost> receiver) {
              mojo::MakeSelfOwnedReceiver(
                  std::make_unique<mirroring::SingleClientVideoCaptureHost>(
                      id,
                      blink::mojom::MediaStreamType::GUM_TAB_VIDEO_CAPTURE,
                      base::BindRepeating(
                          &content::VideoCaptureDeviceLauncher::
                              CreateDeviceLauncherFromMediaStreamManager)),
                  std::move(receiver));
            },
            id.ToString(), std::move(receiver)));
  }

  void GetVideoEncoderMetricsProvider(
      mojo::PendingReceiver<media::mojom::VideoEncoderMetricsProvider> receiver)
      override {
    media::MojoVideoEncoderMetricsProviderService::Create(
        ukm::NoURLSourceId(), std::move(receiver));
  }

  void GetSocketFactory(
      mojo::PendingReceiver<network::mojom::SocketFactory> receiver) override {
    if (web_contents()) {
      web_contents()
          ->GetBrowserContext()
          ->GetDefaultStoragePartition()
          ->GetNetworkContext()
          ->CreateSocketFactory(std::move(receiver));
    }
  }

  void CreateAudioStream(
      mojo::PendingRemote<mirroring::mojom::AudioStreamCreatorClient> client,
      const media::AudioParameters& params,
      uint32_t segments) override {
    if (!web_contents()) {
      return;
    }
    if (!sound_) {
      content::GetAudioService().BindStreamFactory(
          sound_.BindNewPipeAndPassReceiver());
    }
    const base::UnguessableToken group = web_contents()->GetAudioGroupId();
    if (!muter_) {
      sound_->BindMuter(muter_.BindNewEndpointAndPassReceiver(), group);
    }
    mojo::PendingRemote<AudioInputStream> stream;
    mojo::PendingRemote<AudioInputStreamClient> listener;
    mojo::PendingRemote<AudioInputStreamObserver> observer;
    mojo::MakeSelfOwnedReceiver(std::make_unique<Deaf>(),
                                observer.InitWithNewPipeAndPassReceiver());
    auto out = stream.InitWithNewPipeAndPassReceiver();
    auto heard = listener.InitWithNewPipeAndPassReceiver();
    sound_->CreateLoopbackStream(
        std::move(out), std::move(listener), std::move(observer), params,
        segments, group,
        base::BindOnce(
            [](mojo::PendingRemote<mirroring::mojom::AudioStreamCreatorClient>
                   client,
               mojo::PendingRemote<AudioInputStream> stream,
               mojo::PendingReceiver<AudioInputStreamClient> heard,
               media::mojom::ReadWriteAudioDataPipePtr pipe) {
              mojo::Remote<mirroring::mojom::AudioStreamCreatorClient>(
                  std::move(client))
                  ->StreamCreated(std::move(stream), std::move(heard),
                                  std::move(pipe));
            },
            std::move(client), std::move(stream), std::move(heard)));
  }

  void ConnectToRemotingSource(
      mojo::PendingRemote<media::mojom::Remoter> remoter,
      mojo::PendingReceiver<media::mojom::RemotingSource> receiver) override {}

  void WebContentsDestroyed() override { Broke("closed"); }

  EngineTab tab() const { return tab_; }
  void Broke(const char* why);

 private:
  void Tell(EngineCast what, const std::string& text) {
    Host().play(tab_, request_, what, Text(text));
  }

  const EngineRequest request_;
  const EngineTab tab_;
  mojo::Remote<mirroring::mojom::MirroringService> service_;
  mojo::Receiver<mirroring::mojom::SessionObserver> observer_{this};
  mojo::Receiver<mirroring::mojom::ResourceProvider> provider_{this};
  mojo::Receiver<mirroring::mojom::CastMessageChannel> outbound_{this};
  mojo::Remote<mirroring::mojom::CastMessageChannel> inbound_;
  mojo::Remote<media::mojom::AudioStreamFactory> sound_;
  mojo::AssociatedRemote<media::mojom::LocalMuter> muter_;
  std::unique_ptr<viz::GpuClient, base::OnTaskRunnerDeleter> gpu_{
      nullptr, base::OnTaskRunnerDeleter(nullptr)};
};

base::flat_map<EngineRequest, std::unique_ptr<Mirror>>& Mirrors() {
  static base::NoDestructor<
      base::flat_map<EngineRequest, std::unique_ptr<Mirror>>>
      all;
  return *all;
}

void Mirror::Broke(const char* why) {
  auto it = Mirrors().find(request_);
  if (it == Mirrors().end()) {
    return;
  }
  std::unique_ptr<Mirror> me = std::move(it->second);
  Mirrors().erase(it);
  service_.reset();
  observer_.reset();
  Tell(EngineCastFailed, why);
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                             std::move(me));
}

}

void DropMirrors() {
  Mirrors().clear();
}

void StopMirrors(EngineTab tab) {
  std::vector<EngineRequest> all;
  for (const auto& [request, mirror] : Mirrors()) {
    if (mirror->tab() == tab) {
      all.push_back(request);
    }
  }
  for (const EngineRequest request : all) {
    if (auto it = Mirrors().find(request); it != Mirrors().end()) {
      it->second->Broke("hidden");
    }
  }
}

}

EngineRequest EngineMirror(EngineTab tab,
                           EngineText address,
                           EngineText name,
                           EngineText to) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  net::IPAddress where;
  if (!found || found->Hidden() ||
      !where.AssignFromIPLiteral(engine::View(address))) {
    return 0;
  }
  const EngineRequest request = engine::NextRequest();
  auto mirror =
      std::make_unique<engine::Mirror>(request, tab, found->web_contents());
  engine::Mirror* started = mirror.get();
  engine::Mirrors()[request] = std::move(mirror);
  started->Start(where, std::string(engine::View(name)),
                 std::string(engine::View(to)));
  return request;
}

void EngineMirrorSay(EngineRequest request, EngineText space, EngineText text) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto it = engine::Mirrors().find(request);
  if (it != engine::Mirrors().end()) {
    it->second->Say(std::string(engine::View(space)),
                    std::string(engine::View(text)));
  }
}

void EngineMirrorEnd(EngineRequest request) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Mirrors().erase(request);
}
