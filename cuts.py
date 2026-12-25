#!/usr/bin/env python3
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL = '#include "third_party/tflite/src/tensorflow/lite/model_builder.h"\n'
SHIM = '''  _configs = configs
  configs = []
  configs = [ "//third_party/tflite:tflite_shim_config" ] + _configs
'''
FILES = '''      "$root_out_dir/vk_intermediates/libvk_swiftshader.dylib",
      "$root_out_dir/vk_intermediates/vk_swiftshader_icd.json",
'''
COPY = '    public_deps = [ "//ui/gl:swiftshader_vk_library_copy" ]\n'
SHARED = ('services/network/pervasive_resources/'
          'shared_resource_checker_patterns.h')
HEADER = '''#ifndef SERVICES_NETWORK_PERVASIVE_RESOURCES_PATTERNS_H_
#define SERVICES_NETWORK_PERVASIVE_RESOURCES_PATTERNS_H_

#include <stdint.h>

#include "base/time/time.h"

namespace network::internal {
inline constexpr base::Time::Exploded kPervasivePatternsExpiration = {
    .year = 2099, .month = 1, .day_of_month = 1};
inline constexpr uint8_t kPervasivePatternsZstd[] = {%s};
}

#endif
'''

CUTS = {
    '.gn': [
        ('buildconfig = "//build/config/BUILDCONFIG.gn"\n',
         'buildconfig = "//build/config/BUILDCONFIG.gn"\n'
         'root = "//engine"\n'),
    ],
    'media/webrtc/BUILD.gn': [
        (SHIM, ''),
        ('''  if (!is_fuchsia) {
    deps += [ "//components/optimization_guide/core/inference:op_resolver" ]
  }
''', ''),
        ('public_deps = [ "//third_party/tflite" ]', 'public_deps = []'),
    ],
    'media/webrtc/ml_model_handle.h': [
        (MODEL, ''),
        ('  virtual const tflite::FlatBufferModel& Get() = 0;\n', ''),
    ],
    'media/webrtc/audio_processor.h': [(MODEL, '')],
    'media/webrtc/audio_processor.cc': [(MODEL, '')],
    'media/webrtc/helpers.cc': [
        ('#include "third_party/webrtc/api/audio/'
         'neural_residual_echo_estimator_creator.h"\n', ''),
        ('#include "third_party/webrtc/api/audio/tflite_model_handle.h"\n',
         ''),
        ('#include "components/optimization_guide/core/tflite_op_resolver.h"',
         '\n', ''),
        ('class ChromeTfliteModelHandle', '\n};\n', ''),
        ('  std::unique_ptr<webrtc::NeuralResidualEchoEstimator> '
         'echo_estimator;\n', ''),
        ('  if (residual_echo_estimator_model) {',
         'neural residual echo estimator.";\n    }\n  }\n', ''),
        ('  apm_builder.SetNeuralResidualEchoEstimator('
         'std::move(echo_estimator));\n', ''),
    ],
    'media/webrtc/voice_isolation/BUILD.gn': [
        ('    "tflite_voice_isolation.cc",\n    "tflite_voice_isolation.h",\n',
         ''),
        ('''  deps = [
    "//third_party/tflite:buildflags",
    "//third_party/tflite:tflite_public_headers",
  ]
''', ''),
        ('''    "//components/optimization_guide/core/inference:op_resolver",
    "//media",
    "//third_party/pffft",
    "//third_party/tflite",
''', '''    "//media",
    "//third_party/pffft",
'''),
    ],
    'media/webrtc/voice_isolation/voice_isolation.h': [
        (MODEL, 'namespace tflite {\nclass FlatBufferModel;\n}\n'),
    ],
    'media/webrtc/voice_isolation/voice_isolation.cc': [
        ('#include "media/webrtc/voice_isolation/tflite_voice_isolation.h"\n',
         ''),
        (MODEL, ''),
        ('CreateVoiceIsolation(const tflite::FlatBufferModel* model) {',
         '\n}\n',
         'CreateVoiceIsolation(const tflite::FlatBufferModel* model) {\n'
         '  return base::unexpected(\n'
         '      VoiceIsolationCreationResult::kIncompatibleModel);\n}\n'),
    ],
    'services/audio/BUILD.gn': [
        ('source_set("audio") {\n' + SHIM, 'source_set("audio") {\n'),
        ('''      "//media/webrtc",
      "//third_party/tflite",
''', '      "//media/webrtc",\n'),
    ],
    'services/audio/ml_model_manager_impl.cc': [
        (MODEL, ''),
        ('class MlModelHandleImpl', '\n};\n', ''),
        ('scoped_refptr<media::MlModelHandle> ReadModelContents('
         'base::File model_file) {', '\n}\n',
         'scoped_refptr<media::MlModelHandle> ReadModelContents('
         'base::File model_file) {\n  return nullptr;\n}\n'),
    ],
    'services/audio/voice_isolation_handler.cc': [
        ('CreateComponent(&model_handle->Get())', 'CreateComponent(nullptr)'),
    ],
    'content/utility/BUILD.gn': [
        ('    "//content/utility/on_device_model:'
         'on_device_model_sandbox_init",\n', ''),
        ('    "//services/on_device_model:on_device_model_service",\n', ''),
    ],
    'content/utility/services.cc': [
        ('#include "content/utility/on_device_model/'
         'on_device_model_sandbox_init.h"\n', ''),
        ('#include "services/on_device_model/on_device_model_service.h"\n',
         ''),
        ('auto RunOnDeviceModel(', '\n}\n', ''),
        ('  services.Add(RunOnDeviceModel);\n', ''),
    ],
    'content/utility/utility_main.cc': [
        ('#include "content/utility/on_device_model/'
         'on_device_model_sandbox_init.h"\n', ''),
        ('  if (utility_sub_type == '
         'on_device_model::mojom::OnDeviceModelService::Name_) {\n'
         '    CHECK(on_device_model::PreSandboxInit());\n  }\n', ''),
        ('  if (utility_sub_type == '
         'on_device_model::mojom::OnDeviceModelService::Name_) {\n'
         '    CHECK(on_device_model::Shutdown());\n  }\n', ''),
    ],
    'chrome/BUILD.gn': [(COPY, ''), (FILES, '      "//LICENSE",\n')],
    'content/shell/BUILD.gn': [(COPY, ''), (FILES, '      "//LICENSE",\n')],
    'media/cdm/library_cdm/cdm_paths.gni': [
        ('assert(enable_library_cdms)\n', ''),
    ],
    'components/download/internal/common/BUILD.gn': [
        ('  if (safe_browsing_mode > 0 && !is_fuchsia) {', '\n  }\n', ''),
    ],
    'third_party/blink/common/global_privacy_control/'
    'global_privacy_control_util.cc': [
        ('  return base::FeatureList::IsEnabled('
         'features::kGlobalPrivacyControlForce) ||\n'
         '         base::FeatureList::IsEnabled('
         'features::kGlobalPrivacyControlApi);\n',
         '  return true;\n'),
    ],
    'third_party/blink/renderer/platform/media/'
    'web_encrypted_media_client_impl.cc': [
        ('void WebEncryptedMediaClientImpl::OnConfigSelected(\n',
         'extern void (*g_refused_keys)('
         'const WebSecurityOrigin&, const WebString&);\n'
         'void (*g_refused_keys)('
         'const WebSecurityOrigin&, const WebString&) = nullptr;\n\n'
         'void WebEncryptedMediaClientImpl::OnConfigSelected(\n'),
        ('      request.RequestNotSupported('
         'kUnsupportedKeySystemOrConfigMessage);\n',
         '      if (g_refused_keys) {\n'
         '        g_refused_keys(request.GetSecurityOrigin(), '
         'request.KeySystem());\n'
         '      }\n'
         '      request.RequestNotSupported('
         'kUnsupportedKeySystemOrConfigMessage);\n'),
    ],
    'third_party/blink/renderer/modules/mediasource/media_source.cc': [
        ('#include "base/feature_list.h"\n',
         '#include "base/command_line.h"\n#include "base/feature_list.h"\n'),
        ('  String codecs = content_type.Parameter("codecs");\n'
         '  ContentType filtered_content_type = content_type;\n',
         '  String codecs = content_type.Parameter("codecs");\n'
         '  ContentType filtered_content_type = content_type;\n\n'
         '  if (enforce_codec_specificity && codecs.contains("av01") &&\n'
         '      base::CommandLine::ForCurrentProcess()->HasSwitch('
         '"light-video")) {\n'
         '    return false;\n'
         '  }\n'),
    ],
    'third_party/blink/renderer/modules/media_capabilities/'
    'media_capabilities.cc': [
        ('#include "base/feature_list.h"\n',
         '#include "base/command_line.h"\n#include "base/feature_list.h"\n'),
        ('  const std::string codec_ascii = codec.Ascii();\n',
         '  const std::string codec_ascii = codec.Ascii();\n'
         '  if (codec_ascii.starts_with("av01") &&\n'
         '      base::CommandLine::ForCurrentProcess()->HasSwitch('
         '"light-video")) {\n'
         '    return false;\n'
         '  }\n'),
    ],
    'third_party/blink/renderer/core/canvas_interventions/noise_helper.h': [
        ('                             const int height);\n',
         '                             const int height);\n\n'
         'class ExecutionContext;\n'
         'class StaticBitmapImage;\n\n'
         'CORE_EXPORT scoped_refptr<StaticBitmapImage> Disguised(\n'
         '    scoped_refptr<StaticBitmapImage> image,\n'
         '    const ExecutionContext* context);\n'),
        ('#include "base/containers/span.h"\n',
         '#include "base/containers/span.h"\n'
         '#include "base/memory/scoped_refptr.h"\n'),
    ],
    'third_party/blink/renderer/core/canvas_interventions/noise_helper.cc': [
        ('#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_hash.h"\n',
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_hash.h"\n'
         '#include "third_party/blink/renderer/core/execution_context/'
         'execution_context.h"\n'
         '#include "third_party/blink/renderer/platform/graphics/'
         'unaccelerated_static_bitmap_image.h"\n'
         '#include "third_party/skia/include/core/SkBitmap.h"\n'
         '#include "third_party/skia/include/core/SkColorSpace.h"\n'
         '#include "third_party/skia/include/core/SkImage.h"\n'),
        ('void NoisePixels(const NoiseHash& token_hash,\n',
         'scoped_refptr<StaticBitmapImage> Disguised(\n'
         '    scoped_refptr<StaticBitmapImage> image,\n'
         '    const ExecutionContext* context) {\n'
         '  constexpr uint64_t kMost = 500 * 250;\n'
         '  if (!image || !context || !context->CanvasNoiseToken() ||\n'
         '      image->Size().Area64() > kMost || image->Size().IsEmpty()) {\n'
         '    return image;\n'
         '  }\n'
         '  const SkImageInfo info = SkImageInfo::Make(\n'
         '      image->Size().width(), image->Size().height(),\n'
         '      kRGBA_8888_SkColorType, kUnpremul_SkAlphaType,\n'
         '      image->PaintImageForCurrentFrame()'
         '.GetSkImageInfo().refColorSpace());\n'
         '  SkBitmap bitmap;\n'
         '  if (!bitmap.tryAllocPixels(info, info.minRowBytes()) ||\n'
         '      !image->PaintImageForCurrentFrame().readPixels('
         'bitmap.pixmap(), 0, 0)) {\n'
         '    return image;\n'
         '  }\n'
         '  NoisePixels(NoiseHash(*context->CanvasNoiseToken()),\n'
         '              UNSAFE_BUFFERS(base::span('
         'static_cast<uint8_t*>(bitmap.getPixels()),\n'
         '                                        '
         'bitmap.computeByteSize())),\n'
         '              info.width(), info.height());\n'
         '  bitmap.setImmutable();\n'
         '  return UnacceleratedStaticBitmapImage::Create(bitmap.asImage());\n'
         '}\n\n'
         'void NoisePixels(const NoiseHash& token_hash,\n'),
    ],
    'third_party/blink/renderer/core/html/canvas/html_canvas_element.cc': [
        ('    image_bitmap = CreateTransparentImage();\n  }\n\n'
         '  return image_bitmap;\n',
         '    image_bitmap = CreateTransparentImage();\n  }\n\n'
         '  return Disguised(std::move(image_bitmap), GetExecutionContext());\n'),
        ('#include "third_party/blink/renderer/core/dom/document.h"\n',
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'
         '#include "third_party/blink/renderer/core/dom/document.h"\n'),
    ],
    'third_party/blink/renderer/modules/canvas/canvas2d/'
    'base_rendering_context_2d.cc': [
        ('  validate_and_create_params.zero_initialize = false;\n',
         '  snapshot = Disguised(std::move(snapshot), '
         'GetTopExecutionContext());\n'
         '  validate_and_create_params.zero_initialize = false;\n'),
        ('#include "base/trace_event/process_memory_dump.h"\n',
         '#include "base/trace_event/process_memory_dump.h"\n'
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'),
    ],
    'third_party/blink/renderer/core/loader/document_loader.cc': [
        ('  frame_->DomWindow()->SetCanvasNoiseToken(std::nullopt);\n',
         '  std::optional<NoiseToken> noise;\n'
         '  if (const std::string seed =\n'
         '          base::CommandLine::ForCurrentProcess()->'
         'GetSwitchValueASCII("noise");\n'
         '      !seed.empty()) {\n'
         '    const std::string site = seed + frame_->Tree()\n'
         '                                        .Top()\n'
         '                                        .GetSecurityContext()\n'
         '                                        ->GetSecurityOrigin()\n'
         '                                        ->RegistrableDomain()\n'
         '                                        .Utf8();\n'
         '    noise.emplace((static_cast<uint64_t>('
         'base::PersistentHash(site)) << 32) |\n'
         '                  base::PersistentHash(site + seed));\n'
         '  }\n'
         '  frame_->DomWindow()->SetCanvasNoiseToken(noise);\n'),
        ('#include "base/auto_reset.h"\n',
         '#include "base/auto_reset.h"\n#include "base/command_line.h"\n'),
        ('#include "base/feature_list.h"\n',
         '#include "base/feature_list.h"\n#include "base/hash/hash.h"\n'),
        ('#include "third_party/blink/public/common/features.h"\n',
         '#include "third_party/blink/public/common/features.h"\n'
         '#include "third_party/blink/public/common/fingerprinting_protection/'
         'noise_token.h"\n'),
    ],
    'net/socket/socks5_client_socket.h': [
        ('#include <string>\n', '#include <string>\n#include <utility>\n'),
        ('  ~SOCKS5ClientSocket() override;\n',
         '  ~SOCKS5ClientSocket() override;\n\n'
         '  void UseLogin(std::string login) { login_ = std::move(login); }\n'),
        ('  std::unique_ptr<StreamSocket> transport_socket_;\n',
         '  std::unique_ptr<StreamSocket> transport_socket_;\n\n'
         '  std::string login_;\n'),
    ],
    'net/socket/socks_connect_job.cc': [
        ('namespace net {\n',
         'namespace net {\n\n'
         'std::pair<std::string, std::string>& Socks5Login();\n'),
        ('    socket_ = std::make_unique<SOCKS5ClientSocket>(\n'
         '        transport_connect_job_->PassSocket(), '
         'socks_params_->destination(),\n'
         '        socks_params_->traffic_annotation());\n',
         '    auto socket = std::make_unique<SOCKS5ClientSocket>(\n'
         '        transport_connect_job_->PassSocket(), '
         'socks_params_->destination(),\n'
         '        socks_params_->traffic_annotation());\n'
         '    const auto* server = std::get_if<HostPortPair>(\n'
         '        &socks_params_->transport_params()->destination());\n'
         '    if (server && server->ToString() == Socks5Login().second) {\n'
         '      socket->UseLogin(Socks5Login().first);\n'
         '    }\n'
         '    socket_ = std::move(socket);\n'),
    ],
    'net/socket/socks5_client_socket.cc': [
        ('#include "net/socket/socks5_client_socket.h"\n',
         '#include "net/socket/socks5_client_socket.h"\n\n'
         '#include <string>\n'),
        ('#include "base/numerics/byte_conversions.h"\n',
         '#include "base/no_destructor.h"\n'
         '#include "base/numerics/byte_conversions.h"\n'),
        ('namespace net {\n',
         'namespace net {\n\n'
         'std::pair<std::string, std::string>& Socks5Login();\n'
         'std::pair<std::string, std::string>& Socks5Login() {\n'
         '  static base::NoDestructor<std::pair<std::string, std::string>> '
         'login;\n'
         '  return *login;\n'
         '}\n\n'
         'namespace {\n\n'
         'constexpr std::array<uint8_t, 4> kSOCKS5GreetLoginData{\n'
         '    0x05, 0x02, 0x00, 0x02};\n\n'
         '}\n'),
        ('        base::MakeRefCounted<WrappedIOBuffer>'
         '(kSOCKS5GreetWriteData);\n',
         '        base::MakeRefCounted<WrappedIOBuffer>(\n'
         '            !login_.empty()\n'
         '                ? base::span<const uint8_t>(kSOCKS5GreetLoginData)\n'
         '                : base::span<const uint8_t>'
         '(kSOCKS5GreetWriteData));\n'),
        ('  if (read_data[0] != kSOCKS5Version) {\n'
         '    net_log_.AddEventWithIntParams('
         'NetLogEventType::SOCKS_UNEXPECTED_VERSION,\n'
         '                                   "version", read_data[0]);\n'
         '    return ERR_SOCKS_CONNECTION_FAILED;\n  }\n'
         '  if (read_data[1] != 0x00) {\n',
         '  if (read_data[0] == kSOCKS5Version && read_data[1] == 0x02 &&\n'
         '      !login_.empty()) {\n'
         '    auto login = base::MakeRefCounted<StringIOBuffer>(login_);\n'
         '    const size_t size = login->size();\n'
         '    write_buf_ = base::MakeRefCounted<DrainableIOBuffer>'
         '(std::move(login), size);\n'
         '    read_buf_.reset();\n'
         '    next_state_ = STATE_GREET_WRITE;\n'
         '    return OK;\n'
         '  }\n'
         '  if (read_data[0] == 0x01 && !login_.empty()) {\n'
         '    if (read_data[1] != 0x00) {\n'
         '      return ERR_PROXY_AUTH_UNSUPPORTED;\n'
         '    }\n'
         '    read_buf_.reset();\n'
         '    next_state_ = STATE_HANDSHAKE_WRITE;\n'
         '    return OK;\n'
         '  }\n'
         '  if (read_data[0] != kSOCKS5Version) {\n'
         '    net_log_.AddEventWithIntParams('
         'NetLogEventType::SOCKS_UNEXPECTED_VERSION,\n'
         '                                   "version", read_data[0]);\n'
         '    return ERR_SOCKS_CONNECTION_FAILED;\n  }\n'
         '  if (read_data[1] != 0x00) {\n'),
    ],
    'services/network/network_service_proxy_delegate.cc': [
        ('#include "base/feature_list.h"\n',
         '#include "base/base64.h"\n#include "base/feature_list.h"\n'),
        ('#include "base/strings/strcat.h"\n',
         '#include "base/strings/strcat.h"\n'
         '#include "base/strings/string_split.h"\n'),
        ('namespace network {\nnamespace {\n',
         'namespace net {\n'
         'std::pair<std::string, std::string>& Socks5Login();\n'
         'std::map<std::string, std::vector<IPAddress>>& KeptNames();\n'
         '}\n\n'
         'namespace network {\nnamespace {\n\n'
         'GURL PageOf(const GURL& url, '
         'const net::NetworkAnonymizationKey& key) {\n'
         '  const std::optional<net::SchemefulSite>& site = '
         'key.GetTopFrameSite();\n'
         '  return site && !site->opaque() ? site->GetURL() : url;\n'
         '}\n\n'
         'void Learn(mojom::CustomProxyConfig& config) {\n'
         '  net::HttpRequestHeaders& headers = '
         'config.connect_tunnel_headers;\n'
         '  net::Socks5Login() = {};\n'
         '  if (const auto login = headers.GetHeader("Kept-Login")) {\n'
         '    const auto parts = base::SplitStringOnce(*login, \':\');\n'
         '    std::string message;\n'
         '    if (parts && base::Base64Decode(parts->first, &message)) {\n'
         '      net::Socks5Login() = {std::move(message), '
         'std::string(parts->second)};\n'
         '    }\n'
         '    headers.RemoveHeader("Kept-Login");\n'
         '  }\n'
         '  net::KeptNames().clear();\n'
         '  if (const auto names = headers.GetHeader("Kept-Names")) {\n'
         '    for (std::string_view one :\n'
         '         base::SplitStringPiece(*names, ";", '
         'base::TRIM_WHITESPACE,\n'
         '                                base::SPLIT_WANT_NONEMPTY)) {\n'
         '      const std::vector<std::string_view> parts =\n'
         '          base::SplitStringPiece(one, ",", '
         'base::TRIM_WHITESPACE,\n'
         '                                 base::SPLIT_WANT_NONEMPTY);\n'
         '      std::vector<net::IPAddress> addresses;\n'
         '      for (size_t i = 1; i < parts.size(); ++i) {\n'
         '        net::IPAddress address;\n'
         '        if (address.AssignFromIPLiteral(parts[i])) {\n'
         '          addresses.push_back(address);\n'
         '        }\n'
         '      }\n'
         '      if (!addresses.empty()) {\n'
         '        net::KeptNames()[std::string(parts[0])] = '
         'std::move(addresses);\n'
         '      }\n'
         '    }\n'
         '    headers.RemoveHeader("Kept-Names");\n'
         '  }\n'
         '}\n'),
        ('    proxy_config_ = mojom::CustomProxyConfig::New();\n  }\n',
         '    proxy_config_ = mojom::CustomProxyConfig::New();\n  }\n'
         '  Learn(*proxy_config_);\n'),
        ('  proxy_config_ = std::move(proxy_config);\n',
         '  proxy_config_ = std::move(proxy_config);\n'
         '  Learn(*proxy_config_);\n'),
        ('  if (ApplyProxyConfigToProxyInfo(proxy_config_->rules, '
         'proxy_retry_info, url,\n',
         '  if (ApplyProxyConfigToProxyInfo(proxy_config_->rules, '
         'proxy_retry_info,\n'
         '                                  PageOf(url, '
         'network_anonymization_key),\n'),
        ('#include "net/base/proxy_server.h"\n',
         '#include "net/base/proxy_server.h"\n'
         '#include "net/base/schemeful_site.h"\n'),
        ('#include "net/base/net_errors.h"\n',
         '#include "net/base/ip_address.h"\n'
         '#include "net/base/net_errors.h"\n'
         '#include "net/base/network_anonymization_key.h"\n'),
    ],
    'net/dns/host_resolver_manager.cc': [
        ('  std::optional<HostCache::Entry> resolved =\n'
         '      ServeLocalhost(job_key.host.GetHostname(), '
         'job_key.query_types,\n',
         '  if (const auto kept = '
         'KeptNames().find(std::string(job_key.host.GetHostname()));\n'
         '      kept != KeptNames().end()) {\n'
         '    std::vector<IPEndPoint> endpoints;\n'
         '    for (const IPAddress& one : kept->second) {\n'
         '      if (job_key.query_types.Has('
         'AddressFamilyToDnsQueryType(GetAddressFamily(one)))) {\n'
         '        endpoints.emplace_back(one, 0);\n'
         '      }\n'
         '    }\n'
         '    if (!endpoints.empty()) {\n'
         '      return HostCache::Entry(OK, std::move(endpoints), '
         'base::flat_set<std::string>(),\n'
         '                              HostCache::Entry::SOURCE_UNKNOWN);\n'
         '    }\n'
         '  }\n'
         '  std::optional<HostCache::Entry> resolved =\n'
         '      ServeLocalhost(job_key.host.GetHostname(), '
         'job_key.query_types,\n'),
        ('HostCache::Entry HostResolverManager::ResolveLocally(\n',
         'std::map<std::string, std::vector<IPAddress>>& KeptNames();\n'
         'std::map<std::string, std::vector<IPAddress>>& KeptNames() {\n'
         '  static base::NoDestructor<std::map<std::string, '
         'std::vector<IPAddress>>> names;\n'
         '  return *names;\n'
         '}\n\n'
         'HostCache::Entry HostResolverManager::ResolveLocally(\n'),
        ('  return hostname.ends_with(".local") || '
         'hostname.ends_with(".local.");\n',
         '  if (hostname.ends_with(".")) {\n'
         '    hostname.remove_suffix(1);\n'
         '  }\n'
         '  if (hostname.find(".") == std::string_view::npos) {\n'
         '    return true;\n'
         '  }\n'
         '  for (std::string_view end :\n'
         '       {".local", ".lan", ".home", ".home.arpa", ".internal", '
         '".intranet",\n'
         '        ".localdomain", ".private", ".ts.net", ".fritz.box"}) {\n'
         '    if (hostname.ends_with(end)) {\n'
         '      return true;\n'
         '    }\n'
         '  }\n'
         '  return false;\n'),
    ],
    'services/network/network_context.cc': [
        ('  if (params_->initial_custom_proxy_config ||\n'
         '      params_->custom_proxy_config_client_receiver) {\n'
         '    builder.set_proxy_delegate(',
         '  std::optional<net::DnsOverHttpsConfig> resolver;\n'
         '  if (params_->initial_custom_proxy_config) {\n'
         '    net::HttpRequestHeaders& headers =\n'
         '        params_->initial_custom_proxy_config'
         '->connect_tunnel_headers;\n'
         '    if (const auto servers = headers.GetHeader("Kept-Resolver")) {\n'
         '      resolver = net::DnsOverHttpsConfig::FromString(*servers);\n'
         '      headers.RemoveHeader("Kept-Resolver");\n'
         '    }\n'
         '  }\n'
         '  if (params_->initial_custom_proxy_config ||\n'
         '      params_->custom_proxy_config_client_receiver) {\n'
         '    builder.set_proxy_delegate('),
        ('    builder.set_host_resolver_manager(\n'
         '        network_service_->host_resolver_manager());\n'
         '    builder.set_host_resolver_factory(\n'
         '        network_service_->host_resolver_factory());\n',
         '    if (resolver) {\n'
         '      net::HostResolver::ManagerOptions options;\n'
         '      options.insecure_dns_mode = '
         'net::InsecureDnsMode::kEnabledBuiltIn;\n'
         '      options.additional_types_via_insecure_dns_enabled = false;\n'
         '      options.dns_config_overrides.dns_over_https_config = '
         '*resolver;\n'
         '      options.dns_config_overrides.secure_dns_mode =\n'
         '          net::SecureDnsMode::kSecure;\n'
         '      builder.set_host_resolver(\n'
         '          network_service_->host_resolver_factory()\n'
         '              ->CreateStandaloneResolver(net_log, '
         'std::move(options), "",\n'
         '                                         true, false));\n'
         '    } else {\n'
         '      builder.set_host_resolver_manager(\n'
         '          network_service_->host_resolver_manager());\n'
         '      builder.set_host_resolver_factory(\n'
         '          network_service_->host_resolver_factory());\n'
         '    }\n'),
    ],
    'services/network/BUILD.gn': [
        ('    deps += [ "//components/enterprise/platform_auth:'
         'enterprise_platform_auth" ]\n', ''),
    ],
    'services/network/pervasive_resources/shared_resource_checker.cc': [
        ('      request.destination != mojom::RequestDestination::kStyle &&\n',
         '      request.destination != mojom::RequestDestination::kStyle &&\n'
         '      request.destination != mojom::RequestDestination::kFont &&\n'),
    ],
    'services/network/url_loader_util.cc': [
        ('#include "services/network/pervasive_resources/'
         'shared_resource_checker.h"\n',
         '#include "net/base/network_change_notifier.h"\n'
         '#include "services/network/pervasive_resources/'
         'shared_resource_checker.h"\n'),
        ('  url_request.SetLoadFlags(request.load_flags);\n',
         '  url_request.SetLoadFlags(\n'
         '      url_request.is_shared_resource() &&\n'
         '              net::NetworkChangeNotifier::IsOffline()\n'
         '          ? request.load_flags | net::LOAD_SKIP_CACHE_VALIDATION\n'
         '          : request.load_flags);\n'),
    ],
    'third_party/blink/renderer/platform/runtime_enabled_features.json5': [
        ('      name: "AudioVideoTracks",\n      status: "experimental",\n',
         '      name: "AudioVideoTracks",\n      status: "stable",\n'),
    ],
    'components/enterprise/buildflags/BUILD.gn': [
        ('"ENTERPRISE_WATERMARK=$enterprise_watermark"',
         '"ENTERPRISE_WATERMARK=false"'),
    ],
    'components/services/print_compositor/public/mojom/BUILD.gn': [
        ('  if (enterprise_watermark) {', '  if (false) {'),
    ],
    'components/services/print_compositor/BUILD.gn': [
        ('  if (enterprise_watermark) {\n    sources +=',
         '  if (false) {\n    sources +='),
    ],
    'components/printing/browser/BUILD.gn': [
        ('  if (enterprise_watermark) {', '  if (false) {'),
    ],
    'components/printing/browser/print_composite_client.cc': [
        ('.WithDisplayName(IDS_PRINT_COMPOSITOR_SERVICE_DISPLAY_NAME)',
         '.WithDisplayName(u"Printing")'),
    ],
    'components/printing/renderer/BUILD.gn': [
        ('    "//components/resources",\n', ''),
    ],
    'components/printing/renderer/print_render_frame_helper.cc': [
        ('#include "components/grit/components_resources.h"\n', ''),
        ('  base::Value html(\n', 'IDR_PRINT_HEADER_FOOTER_TEMPLATE_PAGE));\n',
         '  base::Value html((std::string()));\n'),
    ],
    'components/site_isolation/BUILD.gn': [
        ('    "//components/resources:components_resources_grit",\n'
         '    "//components/user_prefs",\n',
         '    "//components/user_prefs",\n'),
    ],
    'components/site_isolation/preloaded_isolated_origins.cc': [
        ('#include "components/grit/components_resources.h"\n', ''),
        ('  if (content::SiteIsolationPolicy::'
         'ArePreloadedIsolatedOriginsEnabled()) {', '\n  }\n', ''),
    ],
    'services/device/public/cpp/device_features.cc': [
        ('device::mojom::LocationProviderManagerMode::kHybridPlatform,\n'
         '        &location',
         'device::mojom::LocationProviderManagerMode::kPlatformOnly,\n'
         '        &location'),
    ],
    'components/soda/BUILD.gn': [
        ('    "//components/language/core/browser",\n', ''),
    ],
    'components/autofill/core/common/BUILD.gn': [
        ('    "//google_apis",\n    "//ui/base",\n    "//ui/gfx/geometry",\n',
         '    "//ui/base",\n    "//ui/gfx/geometry",\n'),
    ],
    'components/domain_reliability/google_configs.cc': [
        ('  bool is_www_subdomain =', '  return nullptr;\n}\n',
         '  return nullptr;\n}\n'),
        ('  for (const auto& [hostname, params] : kGoogleConfigs) {',
         '  return configs_out;', '  return configs_out;'),
    ],
    'device/fido/BUILD.gn': [('      "//components/trusted_vault",\n', '')],
    'services/network/network_service.cc': [
        ('#include "components/enterprise/platform_auth/'
         'url_session_url_loader_bridge.h"\n', ''),
        ('  if (use_mock_url_session_url_loader_for_testing_) {\n'
         '    CHECK_IS_TEST();',
         'std::move(client_remote));\n  }\n', ''),
    ],
    'third_party/blink/renderer/modules/ai/BUILD.gn': [
        ('    "//components/language_detection/content/renderer",\n', ''),
        ('    "//components/language_detection/core",\n', ''),
    ],
    'components/os_crypt/common/keychain_password_mac.mm': [
        ('"Chromium Safe Storage"', '"Engine Safe Storage"'),
        ('kDefaultAccountName[] = "Chromium"',
         'kDefaultAccountName[] = "Engine"'),
    ],
    'content/browser/BUILD.gn': [
        ('    "//components/webauthn/core/browser",\n', ''),
        ('    "//google_apis",\n', ''),
        ('    "//components/metrics/dwa:dwa_builders",\n', ''),
        ('    "//components/metrics/private_metrics",\n', ''),
        ('    "//components/optimization_guide/core",\n', ''),
        ('        "speech/on_device_speech_recognition_engine_impl.cc",\n'
         '        "speech/on_device_speech_recognition_engine_impl.h",\n', ''),
        ('      "speech/network_speech_recognition_engine_impl.cc",\n'
         '      "speech/network_speech_recognition_engine_impl.h",\n', ''),
    ],
    'content/browser/renderer_host/render_process_host_impl.cc': [
        ('#include "google_apis/gaia/gaia_config.h"\n', ''),
        ('#include "google_apis/gaia/gaia_switches.h"\n', ''),
        ('      switches::kGaiaUrl,\n', ''),
        ('  if (GaiaConfig::GetInstance()) {', '  }\n', ''),
    ],
    'content/browser/speech/speech_recognition_manager_impl.cc': [
        ('#include "content/browser/speech/'
         'network_speech_recognition_engine_impl.h"\n', ''),
        ('#include "content/browser/speech/'
         'on_device_speech_recognition_engine_impl.h"\n', ''),
        ('''    if (IsOptimizationGuideSpeechModel(config)) {
      speech_recognition_engine =
          std::make_unique<OnDeviceSpeechRecognitionEngine>(config);
    } else {
''', '    {\n'),
        ('  if (!speech_recognition_engine) {',
         'std::move(google_remote_engine);\n  }\n',
         '  if (!speech_recognition_engine) {\n    return 0;\n  }\n'),
        ('  if (error != media::mojom::SpeechRecognitionErrorCode::kNone) {\n',
         '  error = media::mojom::SpeechRecognitionErrorCode::'
         'kServiceNotAllowed;\n'
         '  if (error != media::mojom::SpeechRecognitionErrorCode::kNone) {\n'),
    ],
    'content/public/browser/BUILD.gn': [
        ('    "//components/language_detection/content/browser",\n', ''),
        ('    "//components/language_detection/core/browser:'
         'language_detection_model_service",\n', ''),
    ],
    'content/public/browser/content_browser_client.cc': [
        ('#include "components/language_detection/content/browser/'
         'content_language_detection_driver.h"\n', ''),
        ('#include "components/language_detection/core/browser/'
         'language_detection_model_provider.h"\n', ''),
        ('const base::FeatureParam<std::string> '
         'kLanguageDetectionLocalFileModelPath{',
         '  return *driver.get();\n}\n', ''),
        ('  if (base::FeatureList::IsEnabled('
         'blink::features::kLanguageDetectionAPI)) {\n',
         'AddReceiver(std::move(receiver));\n  }\n', ''),
    ],
    'services/image_annotation/public/cpp/BUILD.gn': [
        ('''    "//base",
    "//services/image_annotation:lib",
    "//services/image_annotation/public/mojom",
''', '''    "//base",
    "//services/image_annotation/public/mojom",
'''),
    ],
    'services/image_annotation/public/cpp/image_processor.cc': [
        ('#include "services/image_annotation/image_annotation_metrics.h"\n',
         ''),
        ('  ReportSourcePixelCount(num_pixels);\n', ''),
        ('    ReportEncodedJpegSize(0u);\n', ''),
        ('  ReportEncodedJpegSize(encoded->size());\n', ''),
    ],
    'third_party/webrtc_overrides/BUILD.gn': [
        ('  "//third_party/webrtc/api/audio:'
         'neural_residual_echo_estimator_creator",\n', ''),
        ('  "//third_party/webrtc/api/audio:tflite_model_handle",\n', ''),
    ],
    'third_party/blink/renderer/platform/BUILD.gn': [
        ('    "//components/language_detection/core",\n', ''),
        ('    "//components/language_detection/content/renderer",\n', ''),
        ('    "//components/translate/core/language_detection",\n', ''),
    ],
    'third_party/blink/renderer/platform/language_detection/'
    'language_detection_model.h': [
        ('#include "components/language_detection/core/'
         'language_detection_model.h"\n', ''),
        ('namespace blink {\n', '''namespace language_detection {
struct Prediction {
  std::string language;
  float score;
  bool operator<(const Prediction& other) const { return score < other.score; }
};
}

namespace blink {
'''),
        ('  void DetectLanguageImpl(',
         '  language_detection::LanguageDetectionModel '
         'language_detection_model_;\n', ''),
    ],
    'third_party/blink/renderer/platform/language_detection/'
    'language_detection_model.cc': [
        ('#include "components/language_detection/content/renderer/'
         'language_detection_model_manager.h"\n', ''),
        ('#include "components/language_detection/core/'
         'chinese_script_classifier.h"\n', ''),
        ('#include "components/language_detection/core/'
         'language_detection_model.h"\n', ''),
        ('  language_detection_model_.UpdateWithFileAsync(',
         'std::move(callback)));\n',
         '  std::move(callback).Run(\n'
         '      base::unexpected(DetectLanguageError::kUnavailable));\n'),
        ('  if (!language_detection_model_.IsAvailable()) {\n'
         '    std::move(on_complete)', 'std::move(on_complete)));\n',
         '  std::move(on_complete)\n'
         '      .Run(base::unexpected(DetectLanguageError::kUnavailable));\n'),
        ('void LanguageDetectionModel::DetectLanguageImpl(', '\n}\n', ''),
        ('  if (!language_detection_model_.IsAvailable()) {\n    return 0;',
         'GetModelSize();\n', '  return 0;\n'),
    ],
    'media/mojo/services/BUILD.gn': [
        ('  deps = [\n    "//gpu/ipc/service",\n',
         '  deps = [\n    "//engine:hidden",\n    "//gpu/ipc/service",\n'),
    ],
    'media/mojo/services/gpu_mojo_media_client.cc': [
        ('#include "gpu/ipc/service/gpu_channel.h"\n',
         '#include "engine/hidden.h"\n'
         '#include "gpu/ipc/service/gpu_channel.h"\n'),
        ('      supported_config_cache_ = '
         'GetPlatformSupportedVideoDecoderConfigs();\n',
         '      supported_config_cache_ = engine::HiddenConfigs(\n'
         '          GetPlatformSupportedVideoDecoderConfigs().value_or(\n'
         '              SupportedVideoDecoderConfigs{}));\n'),
        ('  return CreatePlatformVideoDecoder(traits);\n',
         '  return engine::HiddenDecoder(CreatePlatformVideoDecoder(traits));\n'),
        ('  return CreatePlatformCdmFactory(frame_interfaces);\n',
         '  return engine::HiddenKeys(frame_interfaces);\n'),
    ],
    'media/mojo/clients/mojo_video_decoder.cc': [
        ('#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(USE_CHROMEOS_PROTECTED_MEDIA)\n'
         '  return true;\n#else\n  return false;\n#endif\n',
         '  return true;\n'),
    ],
    'media/gpu/mac/video_toolbox_decompression_metadata.h': [
        ('  bool discard = false;\n',
         '  bool discard = false;\n  bool hidden = false;\n'),
    ],
    'media/gpu/mac/video_toolbox_video_decoder.cc': [
        ('  if (config.is_encrypted()) {', '\n  }\n', ''),
        ('  metadata->duration = active_decode_->duration();\n',
         '  metadata->duration = active_decode_->duration();\n'
         '  metadata->hidden = config_.is_encrypted();\n'),
    ],
    'media/gpu/mac/video_toolbox_frame_converter.cc': [
        ('  gfx::ColorSpace color_space = '
         'GetImageBufferColorSpace(image.get());\n',
         '  if (metadata->hidden) {\n'
         '    shared_image_usage = gpu::SHARED_IMAGE_USAGE_DISPLAY_READ |\n'
         '                         gpu::SHARED_IMAGE_USAGE_SCANOUT |\n'
         '                         gpu::SHARED_IMAGE_USAGE_VIDEO_DECODE;\n'
         '  }\n'
         '  gfx::ColorSpace color_space = '
         'GetImageBufferColorSpace(image.get());\n'),
        ('    shared_image_usage.RemoveAll(gpu::SHARED_IMAGE_USAGE_SCANOUT);\n',
         '    if (!metadata->hidden) {\n'
         '      shared_image_usage.RemoveAll('
         'gpu::SHARED_IMAGE_USAGE_SCANOUT);\n'
         '    }\n'),
    ],
    'third_party/blink/renderer/core/frame/local_frame_mojo_handler.cc': [
        ('mojom::blink::PromiseResultOption::kDoNotWait',
         'mojom::blink::PromiseResultOption::kAwait'),
    ],
    'content/browser/web_contents/web_contents_impl.cc': [
        ('      site_instance = SiteInstance::Create(GetBrowserContext());\n',
         '      site_instance =\n'
         '          partition_config.is_default()\n'
         '              ? SiteInstance::Create(GetBrowserContext())\n'
         '              : SiteInstance::CreateForFixedStoragePartition(\n'
         '                    GetBrowserContext(),\n'
         '                    GURL("https://space.invalid/"), '
         'partition_config);\n'),
    ],
    'content/browser/preloading/prefetch/prefetch_service.cc': [
        ('  if (delegate_ && !delegate_->IsOriginOutsideRetryAfterWindow('
         'params.url)) {\n',
         '  if (params.request().IsCrossSiteRequest('
         'url::Origin::Create(params.url))) {\n'
         '    return std::move(params).Finish('
         'PreloadingEligibility::kCrossOrigin);\n'
         '  }\n\n'
         '  if (delegate_ && !delegate_->IsOriginOutsideRetryAfterWindow('
         'params.url)) {\n'),
    ],
    'content/browser/renderer_host/'
    'view_transition_commit_deferring_condition.cc': [
        ('namespace content {\n',
         'namespace content {\n\n'
         'extern bool (*g_related_pages)(NavigationHandle&, '
         'const url::Origin&, const url::Origin&);\n'
         'bool (*g_related_pages)(NavigationHandle&, const url::Origin&, '
         'const url::Origin&) = nullptr;\n'),
        ('  if (current_request_origin != new_request_origin) {\n',
         '  if (current_request_origin != new_request_origin &&\n'
         '      !(g_related_pages &&\n'
         '        g_related_pages(navigation_request, current_request_origin, '
         'new_request_origin))) {\n'),
    ],
    'content/browser/renderer_host/navigation_request.cc': [
        ('void NavigationRequest::'
         'UpdateViewTransitionStateForDestinationOrigin(\n',
         'extern bool (*g_related_pages)(NavigationHandle&, '
         'const url::Origin&, const url::Origin&);\n'
         'extern void (*g_moving_page)(int64_t);\n'
         'void (*g_moving_page)(int64_t) = nullptr;\n\n'
         'void NavigationRequest::'
         'UpdateViewTransitionStateForDestinationOrigin(\n'),
        ('  if (!view_transition_source_origin_.IsSameOriginWith(origin)) {\n',
         '  if (!view_transition_source_origin_.IsSameOriginWith(origin) &&\n'
         '      !(g_related_pages &&\n'
         '        g_related_pages(*this, view_transition_source_origin_, '
         'origin))) {\n'),
        ('    blink::ViewTransitionState view_transition_state) {\n',
         '    blink::ViewTransitionState view_transition_state) {\n'
         '  if (g_moving_page) {\n    g_moving_page(GetNavigationId());\n  }\n'),
        ('  if (!is_same_origin) {\n    return nullptr;\n  }\n\n'
         '  auto page_swap_event_params =',
         '  if (!is_same_origin &&\n'
         '      !(g_related_pages &&\n'
         '        g_related_pages(*this, frame_tree_node_->current_origin(),\n'
         '                        is_running_potential_prerender_activation_'
         'checks_\n'
         '                            ? GetTentativeOriginAtRequestTime()\n'
         '                            : *GetOriginToCommit()))) {\n'
         '    return nullptr;\n  }\n\n'
         '  auto page_swap_event_params ='),
    ],
    'content/browser/media/session/media_session_impl.cc': [
        ('  ducking_volume_multiplier_ = std::clamp(multiplier, 0.0, 1.0);\n',
         '  ducking_volume_multiplier_ = std::clamp(multiplier, 0.0, 1.0);\n'
         '  if (is_ducking_) {\n'
         '    UpdateVolumeMultiplier();\n'
         '  }\n'),
    ],
    'content/browser/storage_partition_impl.cc': [
        ('      context_params->file_paths->shared_dictionary_directory =\n'
         '          partition_path_.Append('
         'FILE_PATH_LITERAL("Shared Dictionary"));\n',
         '      const base::FilePath own =\n'
         '          context_params->file_paths->data_directory.path();\n'
         '      context_params->file_paths->shared_dictionary_directory =\n'
         '          (own.empty() ? partition_path_ : own.DirName())\n'
         '              .Append(FILE_PATH_LITERAL("Shared Dictionary"));\n'),
    ],
    'content/browser/browser_main_loop.cc': [
        ('    RegisterContentWebUIConfigs();\n', ''),
    ],
}


def cut(text, edit):
    start, *end, new = edit
    if text.count(start) != 1:
        return None
    i = text.index(start)
    j = i + len(start)
    if end:
        j = text.find(end[0], j)
        if j < 0:
            return None
        j += len(end[0])
    return text[:i] + new + text[j:]


def shared_files():
    with open(os.path.join(HERE, 'shared.txt'), 'rb') as f:
        data = f.read()
    frame = (b'\x28\xb5\x2f\xfd\xa0' + len(data).to_bytes(4, 'little') +
             (len(data) << 3 | 1).to_bytes(3, 'little') + data)
    return HEADER % ','.join(map(str, frame))


def apply(source):
    texts = {}
    lost = []
    for name, edits in CUTS.items():
        with open(os.path.join(source, name)) as f:
            text = f.read()
        for edit in edits:
            done = cut(text, edit)
            if done is None:
                lost.append(f'{name}: {edit[0].strip()[:60]}')
            else:
                text = done
        texts[name] = text
    if lost:
        raise SystemExit('\n'.join(lost))
    texts[SHARED] = shared_files()
    for name, text in texts.items():
        with open(os.path.join(source, name), 'w') as f:
            f.write(text)
    ours = os.path.join(HERE, 'src')
    shutil.copytree(ours, source, dirs_exist_ok=True)
    return [*texts, *(os.path.relpath(os.path.join(root, name), ours)
                      for root, _, names in os.walk(ours) for name in names)]


if __name__ == '__main__':
    apply(os.path.join(os.path.abspath(sys.argv[1]), 'src'))
