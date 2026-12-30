CHANGES = {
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
