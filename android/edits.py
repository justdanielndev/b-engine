CHANGES = {
    'tab.h': [
        ('  bool IsBackForwardCacheSupported(content::WebContents& contents) override;\n',
         '  bool IsBackForwardCacheSupported(content::WebContents& contents) override;\n'
         '  int GetVirtualKeyboardHeight(content::WebContents* contents) override;\n'
         '  int GetTopControlsHeight() override;\n'
         '  bool DoBrowserControlsShrinkRendererSize(\n'
         '      content::WebContents* contents) override;\n'),
        ('  static Tab* Find(EngineTab id);\n',
         '  static Tab* Find(EngineTab id);\n'
         '  void KeyboardOver(int height) { keyboard_ = height; }\n'
         '  void BarOver(int height, bool shrinks) {\n'
         '    bar_ = height;\n'
         '    bar_shrinks_ = shrinks;\n'
         '  }\n'),
        ('  bool fullscreen_ = false;\n',
         '  bool fullscreen_ = false;\n'
         '  int keyboard_ = 0;\n'
         '  int bar_ = 0;\n'
         '  bool bar_shrinks_ = false;\n'),
    ],
    'tab.cc': [
        ('bool Tab::IsBackForwardCacheSupported(content::WebContents& contents) {\n',
         'int Tab::GetVirtualKeyboardHeight(content::WebContents* contents) {\n'
         '  return keyboard_;\n'
         '}\n'
         '\n'
         'int Tab::GetTopControlsHeight() {\n'
         '  return bar_;\n'
         '}\n'
         '\n'
         'bool Tab::DoBrowserControlsShrinkRendererSize(content::WebContents* contents) {\n'
         '  return bar_shrinks_;\n'
         '}\n'
         '\n'
         'bool Tab::IsBackForwardCacheSupported(content::WebContents& contents) {\n'),
        ('              if (path.IsAbsolute() && !path.ReferencesParent()) {\n'
         '                files.push_back(\n',
         '              std::u16string called;\n'
         '              if (path.IsContentUri()) {\n'
         '                base::MaybeGetFileDisplayName(path, &called);\n'
         '              }\n'
         '              if ((path.IsAbsolute() || path.IsContentUri()) &&\n'
         '                  !path.ReferencesParent()) {\n'
         '                files.push_back(\n'),
        ('                            path, std::u16string(),\n',
         '                            path, called,\n'),
        ('#include "base/files/file_enumerator.h"\n',
         '#include "base/android/content_uri_utils.h"\n'
         '#include "base/files/file_enumerator.h"\n'
         '#include "base/files/file_path.h"\n'),
    ],
    'serve.cc': [
        ('    const std::string body(base::as_string_view(*bytes));\n',
         '    std::string body(base::as_string_view(*bytes));\n'
         '    if (const size_t at = body.find("<title>");\n'
         '        path == "devtools_app.html" && at != std::string::npos) {\n'
         '      body.insert(at, "<meta name=\\"viewport\\" "\n'
         '                      "content=\\"width=device-width\\">");\n'
         '    }\n'),
    ],
    'capture.cc': [
        ('#include "base/mac/mac_util.h"\n',
         ''),
        ("base::mac::MacOSVersion() < 26'04'00",
         'false'),
    ],
    'client.cc': [
        ('  Bind(frame, registry);\n',
         '  Bind(frame, registry);\n'
         '  registry.AddInterface<autofill::mojom::AutofillDriver>(\n'
         '      base::BindRepeating(\n'
         '          &autofill::ContentAutofillDriverFactory::BindAutofillDriver,\n'
         '          &frame));\n'),
        ('keychain_key_provider.h',
         'posix_key_provider.h'),
        ('KeychainKeyProvider',
         'PosixKeyProvider'),
        ('#include "engine/chip.h"\n',
         ''),
        ('#include "engine/passkey.h"\n',
         ''),
        ('  Chip::Get().Stop();\n',
         ''),
        ('  return Passkey::For(frame);',
         '  return nullptr;'),
        ('  static base::NoDestructor<Passkeys> passkeys;\n'
         '  return passkeys.get();',
         '  return content::ContentBrowserClient::GetWebAuthenticationDelega'
         'te();'),
        ('      Chip::Get().Allow(on);\n',
         ''),
        ('  void WillRunMainMessageLoop(std::unique_ptr<base::RunLoop>& loop'
         ') override {\n'
         '    Quit() = loop->QuitClosure();\n',
         '  int PreMainMessageLoopRun() override {\n'
         '    Quit() = base::DoNothing();\n'),
        ('    Client::Get()->WatchLine();\n'
         '    Fresh::Get().Start();\n',
         '    Client::Get()->WatchLine();\n'
         '    Fresh::Get().Start();\n'
         '    return 0;\n'),
        ('#include "engine/accounts.h"\n',
         '#include "components/autofill/content/browser/content_autofill_driver_factory.h"\n'
         '#include "components/cdm/browser/media_drm_storage_impl.h"\n'
         '#include "components/user_prefs/user_prefs.h"\n'
         '#include "engine/accounts.h"\n'),
        ('    GiveKeys(frame, std::move(keys));\n'
         '  }\n',
         '    GiveKeys(frame, std::move(keys));\n'
         '    return;\n'
         '  }\n'
         '  auto storage = receiver.As<media::mojom::MediaDrmStorage>();\n'
         '  PrefService* prefs = user_prefs::UserPrefs::Get(frame->GetBrowse'
         'rContext());\n'
         '  if (storage && prefs && !frame->GetBrowserContext()->IsOffTheRec'
         'ord() &&\n'
         '      !frame->GetLastCommittedOrigin().opaque()) {\n'
         '    base::MakeSelfDeleting<cdm::MediaDrmStorageImpl>(\n'
         '        *frame, prefs,\n'
         '        base::BindRepeating(\n'
         '            [](cdm::MediaDrmStorageImpl::OriginIdObtainedCB done) '
         '{\n'
         '              std::move(done).Run(true, base::UnguessableToken::Cr'
         'eate());\n'
         '            }),\n'
         '        std::move(storage));\n'
         '  }\n'),
    ],
    'client.h': [
        ('  std::unique_ptr<content::AuthenticatorRequestClientDelegate>\n'
         '  GetWebAuthenticationRequestDelegate(\n'
         '      content::RenderFrameHost* frame) override;',
         '  std::unique_ptr<content::AuthenticatorRequestClientDelegate>\n'
         '  GetWebAuthenticationRequestDelegate(\n'
         '      content::RenderFrameHost* frame);'),
    ],
    'print.h': [
        ('  void GetPrintPreviewParams(',
         'override;\n',
         ''),
        ('  void SetupScriptedPrintPreview(',
         'override;\n',
         ''),
        ('  void ShowScriptedPrintPreview(',
         'override;\n',
         ''),
        ('  void RequestPrintPreview(',
         'override;\n',
         ''),
        ('  void CheckForCancel(',
         'override;\n',
         ''),
        ('  void SetAccessibilityTree(',
         'override;\n',
         ''),
        ('  void Done(',
         '  void SetupScriptedPrintAndroid(\n'
         '      SetupScriptedPrintAndroidCallback callback) override;\n'
         '  void PdfWritingDone(int pages) override {}\n'
         '\n'
         '  void Done('),
    ],
    'print.cc': [
        ('void Printer::GetPrintPreviewParams(',
         '\n'
         '}\n',
         ''),
        ('void Printer::SetupScriptedPrintPreview(',
         '\n'
         '}\n',
         ''),
        ('void Printer::ShowScriptedPrintPreview() {}\n',
         '\n',
         ''),
        ('void Printer::RequestPrintPreview(',
         '{}\n',
         ''),
        ('void Printer::CheckForCancel(',
         '\n'
         '}\n',
         ''),
        ('void Printer::SetAccessibilityTree(',
         '{}\n',
         ''),
        ('void Printer::Done(',
         'void Printer::SetupScriptedPrintAndroid(\n'
         '    SetupScriptedPrintAndroidCallback callback) {\n'
         '  std::move(callback).Run();\n'
         '}\n'
         '\n'
         'void Printer::Done('),
    ],
    'front.cc': [
        ('  params.argc = static_cast<int>(all.size());\n'
         '  params.argv = all.data();\n'
         '  return content::ContentMain(std::move(params));',
         '  return 1;'),
    ],
    'addons_program.cc': [
        ('  options.allow_new_privs = true;\n',
         ''),
    ],
    'addons_calls.cc': [
        ('  AppWindowGeometryCache::Factory::GetInstance();\n',
         ''),
        ('  AppWindowRegistry::Factory::GetInstance();\n',
         ''),
    ],
    'renderer.cc': [
        ('    new Suggestions(frame);\n',
         '    new autofill::AutofillAgent(frame, nullptr, nullptr,\n'
         '                                frame->GetAssociatedInterfaceRegistry());\n'),
        ('#include "third_party/blink/public/web/web_autofill_client.h"\n',
         '#include "components/autofill/content/renderer/autofill_agent.h"\n'
         '#include "components/autofill/content/renderer/password_autofill_agent.h"\n'
         '#include "components/autofill/content/renderer/password_generation_agent.h"\n'
         '#include "third_party/blink/public/web/web_autofill_client.h"\n'),
        ('#include "engine/renderer.h"\n',
         '#include "engine/renderer.h"\n'
         '#include "components/cdm/renderer/key_system_support_update.h"\n'),
        ('    media::KeySystemInfos systems;\n'
         '    systems.push_back(std::make_unique<Hidden>());\n'
         '    callback.Run(std::move(systems), {});\n'
         '    return nullptr;\n',
         '    return cdm::GetSupportedKeySystemsUpdates(\n'
         '        frame, true,\n'
         '        base::BindRepeating(\n'
         '            [](const media::GetSupportedKeySystemsCB& give,\n'
         '               media::KeySystemInfos systems, base::flat_set<std::'
         'string> more) {\n'
         '              systems.push_back(std::make_unique<Hidden>());\n'
         '              give.Run(std::move(systems), std::move(more));\n'
         '            },\n'
         '            std::move(callback)));\n'),
    ],
    'hidden.h': [
        ('std::unique_ptr<media::CdmFactory> HiddenKeys(\n',
         'std::unique_ptr<media::CdmFactory> HiddenKeys(\n'
         '    std::unique_ptr<media::CdmFactory> system,\n'),
    ],
    'hidden.cc': [
        ('std::unique_ptr<media::CdmFactory> HiddenKeys(\n',
         'std::unique_ptr<media::CdmFactory> HiddenKeys(\n'
         '    std::unique_ptr<media::CdmFactory> system,\n'),
        ('make_unique<Factory>(frame)',
         'make_unique<Factory>(std::move(system), frame)'),
        ('  explicit Factory(media::mojom::FrameInterfaceFactory* frame)\n'
         '      : frame_(frame) {}',
         '  Factory(std::unique_ptr<media::CdmFactory> system,\n'
         '          media::mojom::FrameInterfaceFactory* frame)\n'
         '      : system_(std::move(system)), frame_(frame) {}'),
        ('    scoped_refptr<media::ContentDecryptionModule> made;\n'
         '    if (config.key_system == kHiddenKeys',
         '    if (system_ && config.key_system != kHiddenKeys) {\n'
         '      system_->Create(config, message, closed, changed, expires,\n'
         '                      std::move(callback));\n'
         '      return;\n'
         '    }\n'
         '    scoped_refptr<media::ContentDecryptionModule> made;\n'
         '    if (config.key_system == kHiddenKeys'),
        ('  const raw_ptr<media::mojom::FrameInterfaceFactory> frame_;\n'
         '};\n'
         '\n'
         'class Decoder',
         '  const std::unique_ptr<media::CdmFactory> system_;\n'
         '  const raw_ptr<media::mojom::FrameInterfaceFactory> frame_;\n'
         '};\n'
         '\n'
         'class Decoder'),
        ('    opener_ = nullptr;\n'
         '    stuck_ = false;\n'
         '    waiting_ = waiting;',
         '    opener_ = nullptr;\n'
         '    stuck_ = false;\n'
         '    system_ = false;\n'
         '    waiting_ = waiting;'),
        ('      if (!opener_) {\n'
         '        Later(base::BindOnce(\n'
         '            std::move(init),\n'
         '            media::DecoderStatus::Codes::kUnsupportedEncryptionMod'
         'e));\n'
         '        return;\n'
         '      }\n',
         '      if (!opener_) {\n'
         '        system_ = true;\n'
         '        inner_->Initialize(config, low_delay, context, std::move(i'
         'nit), output,\n'
         '                           waiting);\n'
         '        return;\n'
         '      }\n'),
        ('        wanted, low_delay, nullptr, std::move(init),',
         '        wanted, low_delay, hidden_ ? nullptr : context, std::move('
         'init),'),
        ('      if (buffer->end_of_stream() || !buffer->decrypt_config()) {',
         '      if (system_ || buffer->end_of_stream() || !buffer->decrypt_c'
         'onfig()) {'),
        ('  bool hidden_ = false;',
         '  bool hidden_ = false;\n'
         '  bool system_ = false;'),
    ],
    'addons.cc': [
        ('  extensions::ExtensionPrefs::RegisterProfilePrefs(registry.get())'
         ';\n',
         '  cdm::MediaDrmStorageImpl::RegisterProfilePrefs(registry.get());\n'
         '  extensions::ExtensionPrefs::RegisterProfilePrefs(registry.get())'
         ';\n'),
        ('#include "components/user_prefs/user_prefs.h"\n',
         '#include "components/cdm/browser/media_drm_storage_impl.h"\n'
         '#include "components/user_prefs/user_prefs.h"\n'),
    ],
    'profile.cc': [
        ('  if (IsHarmless(type)) {\n'
         '    return PermissionStatus::GRANTED;\n'
         '  }\n',
         '  if (IsHarmless(type) ||\n'
         '      (type == PermissionType::PROTECTED_MEDIA_IDENTIFIER && !secr'
         'et_)) {\n'
         '    return PermissionStatus::GRANTED;\n'
         '  }\n'),
    ],
}

PATCHES = [
    ('third_party/angle/src/libANGLE/renderer/gl/TextureGL.cpp',
     '        if (!needsAllocation && features.recreateMipmapLevelsBeforeGenerate.enabled &&\n',
     '        if (!needsAllocation && !mState.getImmutableFormat() &&\n'
     '            features.recreateMipmapLevelsBeforeGenerate.enabled &&\n'),
    ('build/config/compiler/BUILD.gn',
     '  clang_use_default_sample_profile =\n'
     '      chrome_pgo_phase == 0 &&',
     '  arm_newer_only = false\n'
     '\n'
     '  clang_use_default_sample_profile =\n'
     '      chrome_pgo_phase == 0 &&'),
    ('build/config/compiler/BUILD.gn',
     '  asmflags = cflags\n'
     '\n'
     '  if (is_desktop_android && current_cpu == "arm64") {\n',
     '  asmflags = cflags\n'
     '\n'
     '  if (arm_newer_only && is_desktop_android && current_cpu == "arm64") {\n'),
    ('gpu/command_buffer/service/shared_image/dawn_egl_image_representation.cc',
     '#include "build/build_config.h"\n',
     '#include <dawn/native/DawnNative.h>\n'
     '#include <dawn/native/OpenGLBackend.h>\n'
     '\n'
     '#include "build/build_config.h"\n'),
    ('gpu/command_buffer/service/shared_image/dawn_egl_image_representation.cc',
     '#include <dawn/native/OpenGLBackend.h>\n'
     '\n'
     'namespace {\n',
     'namespace {\n'),
    ('gpu/command_buffer/service/shared_image/dawn_egl_image_representation.cc',
     '  if (dawn::native::IsTextureSubresourceInitialized(texture_.Get(), 0, 1, 0,\n'
     '                                                    1)) {\n'
     '    SetCleared();\n',
     '  if (!IsCleared() && dawn::native::IsTextureSubresourceInitialized(\n'
     '                          texture_.Get(), 0, 1, 0, 1)) {\n'
     '    if (!dawn::native::IsDeviceLost(device_.Get())) {\n'
     '      device_.GetQueue().Submit(0, nullptr);\n'
     '    }\n'
     '    if (!dawn::native::IsDeviceLost(device_.Get())) {\n'
     '      SetCleared();\n'
     '    }\n'),
    ('gpu/command_buffer/service/shared_image/dawn_gl_texture_representation.cc',
     '#include <dawn/native/OpenGLBackend.h>\n',
     '#include <dawn/native/DawnNative.h>\n'
     '#include <dawn/native/OpenGLBackend.h>\n'),
    ('gpu/command_buffer/service/shared_image/dawn_gl_texture_representation.cc',
     '  if (dawn::native::IsTextureSubresourceInitialized(texture_.Get(), 0, 1, 0,\n'
     '                                                    1)) {\n'
     '    SetCleared();\n',
     '  if (!IsCleared() && dawn::native::IsTextureSubresourceInitialized(\n'
     '                          texture_.Get(), 0, 1, 0, 1)) {\n'
     '    if (!dawn::native::IsDeviceLost(device_.Get())) {\n'
     '      device_.GetQueue().Submit(0, nullptr);\n'
     '    }\n'
     '    if (!dawn::native::IsDeviceLost(device_.Get())) {\n'
     '      SetCleared();\n'
     '    }\n'),
    ('gpu/command_buffer/service/shared_image/egl_image_backing.cc',
     '      use_passthrough_(use_passthrough) {\n',
     '      use_passthrough_(use_passthrough),\n'
     '      check_graphics_reset_status_after_readback_(\n'
     '          workarounds.check_graphics_reset_status_after_readback) {\n'),
    ('gpu/command_buffer/service/shared_image/egl_image_backing.cc',
     '        format(), plane, size(), use_passthrough_, nullptr);\n',
     '        format(), plane, size(), use_passthrough_, nullptr,\n'
     '        check_graphics_reset_status_after_readback_);\n'),
    ('gpu/command_buffer/service/shared_image/egl_image_backing.h',
     '};\n',
     '  const bool check_graphics_reset_status_after_readback_;\n'
     '};\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     '#include <optional>\n',
     '#include <algorithm>\n'
     '#include <optional>\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     '#include "base/memory/raw_ptr.h"\n',
     '#include "base/containers/span.h"\n'
     '#include "base/memory/raw_ptr.h"\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     '#include "ui/gl/gl_context.h"\n',
     '#include "ui/gfx/skia_span_util.h"\n'
     '#include "ui/gl/gl_context.h"\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     'GLTextureHolder::GLTextureHolder(viz::SharedImageFormat format,\n'
     '                                 int plane_index,\n'
     '                                 const gfx::Size& size,\n'
     '                                 bool is_passthrough,\n'
     '                                 gl::ProgressReporter* progress_reporter)\n',
     'GLTextureHolder::GLTextureHolder(\n'
     '    viz::SharedImageFormat format,\n'
     '    int plane_index,\n'
     '    const gfx::Size& size,\n'
     '    bool is_passthrough,\n'
     '    gl::ProgressReporter* progress_reporter,\n'
     '    bool check_graphics_reset_status_after_readback)\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     '      progress_reporter_(progress_reporter) {\n',
     '      check_graphics_reset_status_after_readback_(\n'
     '          check_graphics_reset_status_after_readback),\n'
     '      progress_reporter_(progress_reporter) {\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.cc',
     '  if (!unpack_buffer.empty()) {\n',
     '  if (check_graphics_reset_status_after_readback_ &&\n'
     '      context_->CheckStickyGraphicsResetStatus() != GL_NO_ERROR) {\n'
     '    SetContextLost();\n'
     '    DCHECK(pixmap.writable_addr());\n'
     '    std::ranges::fill(gfx::SkPixmapToWritableSpan(pixmap), 0);\n'
     '    return false;\n'
     '  }\n'
     '\n'
     '  if (!unpack_buffer.empty()) {\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.h',
     '                  gl::ProgressReporter* progress_reporter);\n',
     '                  gl::ProgressReporter* progress_reporter,\n'
     '                  bool check_graphics_reset_status_after_readback = false);\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_holder.h',
     '\n'
     '  raw_ptr<gles2::Texture> texture_ = nullptr;\n',
     '  const bool check_graphics_reset_status_after_readback_;\n'
     '\n'
     '  raw_ptr<gles2::Texture> texture_ = nullptr;\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_image_backing.cc',
     '    bool framebuffer_attachment_angle) {\n',
     '    bool framebuffer_attachment_angle,\n'
     '    bool check_graphics_reset_status_after_readback) {\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_image_backing.cc',
     '        format(), plane, size(), is_passthrough_, progress_reporter));\n',
     '        format(), plane, size(), is_passthrough_, progress_reporter,\n'
     '        check_graphics_reset_status_after_readback));\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_image_backing.h',
     '      bool framebuffer_attachment_angle);\n',
     '      bool framebuffer_attachment_angle,\n'
     '      bool check_graphics_reset_status_after_readback);\n'),
    ('gpu/command_buffer/service/shared_image/gl_texture_image_backing_factory.cc',
     '  result->InitializeGLTexture(GetFormatInfo(si_info.format), pixel_data,\n'
     '                              progress_reporter_, framebuffer_attachment_angle);\n',
     '  result->InitializeGLTexture(\n'
     '      GetFormatInfo(si_info.format), pixel_data, progress_reporter_,\n'
     '      framebuffer_attachment_angle,\n'
     '      workarounds_.check_graphics_reset_status_after_readback);\n'),
    ('mojo/core/channel.cc',
     "    delegate_ = nullptr;\n  }\n  delayed_messages_.clear();\n}\n",
     "    delegate_ = nullptr;\n  }\n}\n"),
    ('mojo/core/channel.cc',
     "Channel::DelayedMessage::DelayedMessage() = default;\n",
     "void Channel::ClearDelayedMessagesOnIOThread() {\n  delayed_messages_.clear();\n}\n\nChannel::DelayedMessage::DelayedMessage() = default;\n"),
    ('mojo/core/channel.h',
     "  bool DispatchDelayedMessages();\n",
     "  bool DispatchDelayedMessages();\n\n  void ClearDelayedMessagesOnIOThread();\n"),
    ('mojo/core/channel_posix.cc',
     '    } else {\n      socket_.reset();\n    }\n  }\n',
     '    } else {\n      socket_.reset();\n    }\n  }\n  ClearDelayedMessagesOnIOThread();\n'),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "    VkRenderingInfoKHR renderInfo;\n",
     "    VkRenderingInfoKHR renderInfo = {};\n"),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "        auto& colorAttachment = colorAttachments[i];\n        colorAttachment.sType",
     "        auto& colorAttachment = colorAttachments[i];\n        colorAttachment = {};\n        colorAttachment.sType"),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "    VkRenderingAttachmentInfoKHR depthAttachment;\n    VkRenderingAttachmentInfoKHR stencilAttachment;\n",
     "    VkRenderingAttachmentInfoKHR depthAttachment = {};\n    VkRenderingAttachmentInfoKHR stencilAttachment = {};\n"),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "            VkClearValue clearValue;\n            clearValue.depthStencil.depth",
     "            VkClearValue clearValue = {};\n            clearValue.depthStencil.depth"),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "                    VkFramebufferCreateInfo createInfo;\n",
     "                    VkFramebufferCreateInfo createInfo = {};\n"),
    ('third_party/dawn/src/dawn/native/vulkan/CommandBufferVk.cpp',
     "    VkRenderPassBeginInfo beginInfo;\n",
     "    VkRenderPassBeginInfo beginInfo = {};\n"),
    ('base/version_info/version_info.cc',
     '  return base::android::apk_info::package_version_name();\n',
     '  return "@VERSION@";\n'),
    ('ui/base/resource/resource_bundle.cc',
     '    data = GetRawDataResource(resource_id);\n'
     '    if (data->empty()) {\n',
     '    data = GetRawDataResource(resource_id);\n'
     '    if (data->empty()) {\n'
     '      return std::u16string();\n'
     '    }\n'
     '    if (data->empty()) {\n'),
    ('media/mojo/services/gpu_mojo_media_client.cc',
     '  return engine::HiddenKeys(frame_interfaces);\n',
     '  return engine::HiddenKeys(CreatePlatformCdmFactory(frame_interfa'
     'ces),\n'
     '                            frame_interfaces);\n'),
    ('components/cdm/browser/BUILD.gn',
     '      "//chromecast/*",\n',
     '      "//chromecast/*",\n'
     '      "//engine/*",\n'),
    ('components/cdm/common/BUILD.gn',
     '    "//chromecast/*",\n',
     '    "//chromecast/*",\n'
     '    "//engine/*",\n'),
    ('components/cdm/renderer/BUILD.gn',
     '    "//chromecast/*",\n',
     '    "//chromecast/*",\n'
     '    "//engine/*",\n'),
    ('components/viz/common/features.cc',
     '  return std::ranges::contains(allowlist, soc);\n',
     '  return soc_allowlist == "*" || std::ranges::contains(allowlist, '
     'soc);\n'),
    ('components/viz/common/features.cc',
     '    &kAdpf, "soc_manufacturer_allowlist", "Google"};',
     '    &kAdpf, "soc_manufacturer_allowlist", "*"};'),
    ('build/timestamp.gni',
     '  if (!enable_android_secondary_abi) {\n'
     '    assert(',
     '  if (false) {\n'
     '    assert('),
]
