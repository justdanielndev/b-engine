#ifndef ENGINE_HIDDEN_H_
#define ENGINE_HIDDEN_H_

#include <memory>

#include "media/base/cdm_factory.h"
#include "media/base/supported_video_decoder_config.h"
#include "media/base/video_decoder.h"

namespace media::mojom {
class FrameInterfaceFactory;
}

namespace engine {

inline constexpr char kHiddenKeys[] = "page.shield";

std::unique_ptr<media::CdmFactory> HiddenKeys(
    media::mojom::FrameInterfaceFactory* frame);
std::unique_ptr<media::VideoDecoder> HiddenDecoder(
    std::unique_ptr<media::VideoDecoder> decoder);
media::SupportedVideoDecoderConfigs HiddenConfigs(
    media::SupportedVideoDecoderConfigs configs);

}

#endif
