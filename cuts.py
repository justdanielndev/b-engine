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
    'tools/gritsettings/resource_ids.spec': [
        ('  "SRCDIR": "../..",\n', '  "SRCDIR":  "../..",\n'),
    ],
    'extensions/BUILD.gn': [
        ('    "//build:chromeos_buildflags",\n    "//chrome/common:buildflags",\n',
         '    "//build:chromeos_buildflags",\n'),
    ],
    'extensions/browser/guest_view/web_view/web_view_guest.cc': [
        ('#include "components/page_load_metrics/browser/metrics_web_contents_observer.h"\n', ''),
        ('#include "components/permissions/permission_util.h"\n', ''),
        ('''  if (IsOwnedByControlledFrameEmbedder()) {
    page_load_metrics::MetricsWebContentsObserver::RecordFeatureUsage(
        owner_rfh, blink::mojom::WebFeature::kHTMLControlledFrameElement);
  }
''', ''),
        ('''  CHECK(permissions::PermissionUtil::IsPermission(type));
  const blink::PermissionType permission_type =
      permissions::PermissionUtil::ContentSettingsTypeToPermissionType(type);
''', '''  const blink::PermissionType permission_type =
      blink::PermissionType::NUM;
'''),
        ('''  blink::PermissionType permission_type;
  if (!permissions::PermissionUtil::GetPermissionType(type, &permission_type)) {
    return std::nullopt;
  }
''', '''  blink::PermissionType permission_type = blink::PermissionType::NUM;
'''),
    ],
    'extensions/browser/guest_view/web_view/web_view_permission_helper.cc': [
        ('#include "components/permissions/permission_util.h"\n', ''),
        ('''    blink::PermissionType permission_type;
    if (!permissions::PermissionUtil::GetPermissionType(type,
                                                        &permission_type)) {
      return''', '''    blink::PermissionType permission_type = blink::PermissionType::NUM;
    if (permission_type == blink::PermissionType::NUM) {
      return'''),
    ],
    'extensions/browser/extensions_browser_client.cc': [
        ('#include "components/update_client/configurator.h"\n#include "components/update_client/update_client.h"\n', ''),
        ('''scoped_refptr<update_client::UpdateClient>
ExtensionsBrowserClient::CreateUpdateClient(
    scoped_refptr<update_client::Configurator> configurator) {
  return scoped_refptr<update_client::UpdateClient>(nullptr);
}
''',''),
        ('''scoped_refptr<update_client::Configurator>
ExtensionsBrowserClient::CreateUpdateClientConfigurator(
    content::BrowserContext* context) {
  return scoped_refptr<update_client::Configurator>(nullptr);
}
''',''),
    ],
    'extensions/browser/extensions_browser_client.h': [
        ('''  virtual scoped_refptr<update_client::UpdateClient> CreateUpdateClient(
      scoped_refptr<update_client::Configurator> configurator);
''',''),
        ('''  virtual scoped_refptr<update_client::Configurator>
  CreateUpdateClientConfigurator(content::BrowserContext* context);
''',''),
        ('  virtual ScriptExecutor* GetScriptExecutorForTab(\n',
         '  virtual content::WebContents* ForAddon(content::WebContents* contents,\n'
         '                                         const std::string& id) {\n'
         '    return contents;\n'
         '  }\n'
         '  virtual ScriptExecutor* GetScriptExecutorForTab(\n'),
    ],
    'extensions/common/permissions/permissions_data.h': [
        ('  virtual ~PermissionsData();\n',
         '  virtual ~PermissionsData();\n\n'
         '  const ExtensionId& extension_id() const { return extension_id_; }\n'),
    ],
    'third_party/blink/public/platform/web_font_description.h': [
        ('namespace blink {\n', 'namespace blink {\n\nvoid ShowOwnFonts(bool on);\n'),
    ],
    'third_party/blink/renderer/platform/fonts/mac/font_cache_mac.mm': [
        ('bool IsLastResortFont(CTFontRef font) {\n',
         'std::atomic<bool>& OwnFonts() {\n'
         '  static std::atomic<bool> on(\n'
         '      !base::CommandLine::ForCurrentProcess()->HasSwitch('
         '"plain-fonts"));\n'
         '  return on;\n'
         '}\n\n'
         'bool IsHiddenFont(CTFontRef font) {\n'
         '  if (OwnFonts()) {\n'
         '    return false;\n'
         '  }\n'
         '  ScopedCFTypeRef<CFTypeRef> url(\n'
         '      CTFontCopyAttribute(font, kCTFontURLAttribute));\n'
         '  NSString* path =\n'
         '      base::apple::ObjCCast<NSURL>((__bridge id)url.get()).path;\n'
         '  if (!path || [path hasPrefix:@"/System/"]) {\n'
         '    return false;\n'
         '  }\n'
         '  for (NSString* folder in\n'
         '       @[ @"/System/Library/Fonts", @"/System/Library/Fonts/Supplemental" ]) {\n'
         '    NSString* twin =\n'
         '        [folder stringByAppendingPathComponent:path.lastPathComponent];\n'
         '    if (access(twin.fileSystemRepresentation, F_OK) == 0) {\n'
         '      return false;\n'
         '    }\n'
         '  }\n'
         '  return true;\n'
         '}\n\n'
         'bool IsLastResortFont(CTFontRef font) {\n'),
        ('  if (!substitute_font || IsLastResortFont(substitute_font.get())) {\n',
         '  if (!substitute_font || IsLastResortFont(substitute_font.get()) ||\n'
         '      IsHiddenFont(substitute_font.get())) {\n'),
        ('const FontPlatformData* FontCache::CreateFontPlatformData(\n',
         'void ShowOwnFonts(bool on) {\n'
         '  if (OwnFonts().exchange(on) != on) {\n'
         '    FontCache::InvalidateFromAnyThread();\n'
         '  }\n'
         '}\n\n'
         'const FontPlatformData* FontCache::CreateFontPlatformData(\n'),
        ('        font_description.Style(), font_description.Stretch(), size);\n'
         '  }\n'
         '  if (!matched_font)\n'
         '    return nullptr;\n',
         '        font_description.Style(), font_description.Stretch(), size);\n'
         '  }\n'
         '  if (!matched_font)\n'
         '    return nullptr;\n'
         '  if (creation_params.Family() != font_family_names::kSystemUi &&\n'
         '      IsHiddenFont(matched_font.get())) {\n'
         '    return nullptr;\n'
         '  }\n'),
        ('#include <memory>\n', '#include <unistd.h>\n\n#include <atomic>\n#include <memory>\n'),
        ('#include "third_party/blink/public/platform/platform.h"\n',
         '#include "third_party/blink/public/platform/platform.h"\n'
         '#include "third_party/blink/public/platform/web_font_description.h"\n'
         '#include "base/command_line.h"\n'),
    ],
    'third_party/boringssl/src/crypto/cipher/e_aesgcmsiv.cc': [
        ('#include <assert.h>\n',
         '#include <assert.h>\n\n'
         '#if defined(__aarch64__)\n'
         '#include <arm_neon.h>\n'
         '#endif\n'),
        ('void gcm_siv_crypt(Span<const CRYPTO_IOVEC> iovecs,\n',
         '#if defined(OPENSSL_AARCH64)\n'
         '__attribute__((target("aes"))) size_t CryptWide(const uint8_t *in,\n'
         '                                                uint8_t *out,\n'
         '                                                size_t len,\n'
         '                                                uint8_t counter[16],\n'
         '                                                const AES_KEY *key) {\n'
         '  const unsigned rounds = key->rounds;\n'
         '  uint8x16_t keys[AES_MAXNR + 1];\n'
         '  for (unsigned r = 0; r <= rounds; r++) {\n'
         '    keys[r] = vreinterpretq_u8_u32(vld1q_u32(key->rd_key + 4 * r));\n'
         '  }\n'
         '  const uint32x4_t base = vreinterpretq_u32_u8(vld1q_u8(counter));\n'
         '  uint32_t n = vgetq_lane_u32(base, 0);\n'
         '  size_t done = 0;\n'
         '  for (; len - done >= 128; done += 128, n += 8) {\n'
         '    uint8x16_t block[8];\n'
         '    for (uint32_t i = 0; i < 8; i++) {\n'
         '      block[i] = vreinterpretq_u8_u32(vsetq_lane_u32(n + i, base, 0));\n'
         '    }\n'
         '    for (unsigned r = 0; r + 1 < rounds; r++) {\n'
         '      for (uint8x16_t &one : block) {\n'
         '        one = vaesmcq_u8(vaeseq_u8(one, keys[r]));\n'
         '      }\n'
         '    }\n'
         '    for (size_t i = 0; i < 8; i++) {\n'
         '      const uint8x16_t mask =\n'
         '          veorq_u8(vaeseq_u8(block[i], keys[rounds - 1]), keys[rounds]);\n'
         '      vst1q_u8(out + done + 16 * i,\n'
         '               veorq_u8(mask, vld1q_u8(in + done + 16 * i)));\n'
         '    }\n'
         '  }\n'
         '  CRYPTO_store_u32_le(counter, n);\n'
         '  return done;\n'
         '}\n'
         '#endif\n'
         '\n'
         'void gcm_siv_crypt(Span<const CRYPTO_IOVEC> iovecs,\n'),
        ('    for (size_t done = 0; done < len;) {\n'
         '      uint8_t keystream[AES_BLOCK_SIZE];\n',
         '    size_t done = 0;\n'
         '#if defined(OPENSSL_AARCH64)\n'
         '    if (enc_block == aes_hw_encrypt) {\n'
         '      done = CryptWide(in, out, len, counter, key);\n'
         '    }\n'
         '#endif\n'
         '    while (done < len) {\n'
         '      uint8_t keystream[AES_BLOCK_SIZE];\n'),
        ('    OPENSSL_memcpy(buf, in, todo);\n'
         '    in += todo;\n'
         '    in_len -= todo;\n'
         '\n'
         '    size_t blocks = todo / 16;\n'
         '    for (size_t i = 0; i < blocks; i++) {\n'
         '      byte_reverse(buf + 16 * i);\n'
         '    }\n',
         '#if defined(OPENSSL_AARCH64)\n'
         '    for (size_t i = 0; i < todo; i += 16) {\n'
         '      const uint8x16_t one = vrev64q_u8(vld1q_u8(in + i));\n'
         '      vst1q_u8(buf + i, vextq_u8(one, one, 8));\n'
         '    }\n'
         '#else\n'
         '    OPENSSL_memcpy(buf, in, todo);\n'
         '    for (size_t i = 0; i < todo; i += 16) {\n'
         '      byte_reverse(buf + i);\n'
         '    }\n'
         '#endif\n'
         '    in += todo;\n'
         '    in_len -= todo;\n'),
    ],
    'base/apple/foundation_util.mm': [
        ('  NSBundle* bundle = apple::FrameworkBundle();\n'
         '  NSURL* resource_url = [bundle URLForResource:@(resource_name)\n',
         '  if (const FilePath path = apple::FrameworkBundlePath();\n'
         '      path.MatchesExtension(".framework")) {\n'
         '    return path.Append("Resources").Append(resource_name);\n'
         '  }\n'
         '  NSBundle* bundle = apple::FrameworkBundle();\n'
         '  NSURL* resource_url = [bundle URLForResource:@(resource_name)\n'),
    ],
    'components/remote_cocoa/app_shim/application_bridge.mm': [
        ('  receiver_.Bind(std::move(receiver),\n',
         '  receiver_.reset();\n  receiver_.Bind(std::move(receiver),\n'),
    ],
    'third_party/leveldatabase/env_chromium.h': [
        ('class LEVELDB_EXPORT ChromiumEnv : public leveldb::Env {\n',
         'struct Sealed {\n'
         '  std::array<uint8_t, 32> salt = {};\n'
         '  uint64_t blocks = 0;\n'
         '  uint64_t size = 0;\n'
         '  uint64_t end = 0;\n'
         '  bool begun = false;\n'
         '};\n\n'
         'class Seal {\n'
         ' public:\n'
         '  virtual ~Seal() = default;\n'
         '  virtual Sealed Look(base::File& file) = 0;\n'
         '  virtual leveldb::SequentialFile* Read(base::File file) = 0;\n'
         '  virtual leveldb::RandomAccessFile* Read(\n'
         '      leveldb::RandomAccessFile* file) = 0;\n'
         '  virtual leveldb::WritableFile* Write(leveldb::WritableFile* file,\n'
         '                                       const Sealed& past,\n'
         '                                       bool table) = 0;\n'
         '  virtual std::optional<size_t> Read(base::File& file,\n'
         '                                     uint64_t offset,\n'
         '                                     base::span<uint8_t> out) = 0;\n'
         '};\n\n'
         'inline Seal* g_seal = nullptr;\n'
         'inline std::array<uint8_t, 32> g_seal_key = {};\n'
         'inline void (*g_start_seal)(base::span<const uint8_t, 32> key) =\n'
         '    nullptr;\n\n'
         'class LEVELDB_EXPORT ChromiumEnv : public leveldb::Env {\n'),
        ('#include <memory>\n',
         '#include <array>\n#include <memory>\n#include <optional>\n'),
    ],
    'content/browser/indexed_db/file_stream_reader_to_data_pipe.cc': [
        ('        file_.Read(offset_ + transferred_bytes_, buffer);\n',
         '        leveldb_env::g_seal\n'
         '            ? leveldb_env::g_seal->Read(file_, offset_ + transferred_bytes_,\n'
         '                                        buffer)\n'
         '            : file_.Read(offset_ + transferred_bytes_, buffer);\n'),
        ('#include "services/network/public/cpp/net_adapters.h"\n',
         '#include "services/network/public/cpp/net_adapters.h"\n'
         '#include "third_party/leveldatabase/env_chromium.h"\n'),
    ],
    'content/browser/indexed_db/instance/leveldb/backing_store.cc': [
        ('          backing_store_->bucket_context_->blob_storage_context()\n'
         '              ->WriteBlobToFile(std::move(pending_blob),\n',
         '          if (g_seal_blob && !backing_store_->in_memory()) {\n'
         '            g_seal_blob(std::move(pending_blob),\n'
         '                        backing_store_->GetBlobFileName(\n'
         '                            database_id(), entry.blob_number()),\n'
         '                        BackingStore::ShouldSyncOnCommit(durability_),\n'
         '                        entry.size(), write_result_callback);\n'
         '            break;\n'
         '          }\n'
         '          backing_store_->bucket_context_->blob_storage_context()\n'
         '              ->WriteBlobToFile(std::move(pending_blob),\n'),
        ('std::string WriteBlobToFileResultToString(\n',
         '}\n\n'
         'void (*g_seal_blob)(\n'
         '    mojo::PendingRemote<blink::mojom::Blob>,\n'
         '    const base::FilePath&,\n'
         '    bool,\n'
         '    uint64_t,\n'
         '    base::OnceCallback<void(storage::mojom::WriteBlobToFileResult)>) =\n'
         '    nullptr;\n\n'
         'namespace {\n\n'
         'std::string WriteBlobToFileResultToString(\n'),
    ],
    'components/services/storage/public/mojom/storage_service.mojom': [
        ('      mojo_base.mojom.FilePath path, pending_remote<Directory> directory);\n',
         '      mojo_base.mojom.FilePath path, pending_remote<Directory> directory,\n'
         '      array<uint8> key);\n'),
    ],
    'components/services/storage/storage_service_impl.h': [
        ('      mojo::PendingRemote<mojom::Directory> directory) override;\n',
         '      mojo::PendingRemote<mojom::Directory> directory,\n'
         '      const std::vector<uint8_t>& key) override;\n'),
    ],
    'components/services/storage/storage_service_impl.cc': [
        ('    mojo::PendingRemote<mojom::Directory> directory) {\n'
         '  remote_data_directory_path_ = path;\n',
         '    mojo::PendingRemote<mojom::Directory> directory,\n'
         '    const std::vector<uint8_t>& key) {\n'
         '  if (const auto whole = base::span(key).to_fixed_extent<32>();\n'
         '      whole && leveldb_env::g_start_seal) {\n'
         '    leveldb_env::g_start_seal(*whole);\n'
         '  }\n'
         '  remote_data_directory_path_ = path;\n'),
    ],
    'third_party/leveldatabase/env_chromium.cc': [
        ('  if (!file_.WriteAtCurrentPosAndCheck(base::as_byte_span(data))) {\n'
         '    base::File::Error error = base::File::GetLastFileError();\n',
         '  const int64_t length = leveldb_env::g_seal ? file_.GetLength() : 0;\n'
         '  if (!file_.WriteAtCurrentPosAndCheck(base::as_byte_span(data))) {\n'
         '    base::File::Error error = base::File::GetLastFileError();\n'
         '    if (leveldb_env::g_seal && length >= 0) {\n'
         '      file_.SetLength(length);\n'
         '      file_.Seek(base::File::FROM_BEGIN, length);\n'
         '    }\n'),
        ('  } else {\n'
         '    *size = static_cast<uint64_t>(info->size);\n',
         '  } else if (g_seal) {\n'
         '    ASSIGN_OR_RETURN(base::File file,\n'
         '                     filesystem_->OpenFile(\n'
         '                         base::FilePath::FromUTF8Unsafe(fname),\n'
         '                         base::File::FLAG_OPEN | base::File::FLAG_READ),\n'
         '                     MakeIOError, fname, "Could not determine file size.",\n'
         '                     kGetFileSize);\n'
         '    *size = g_seal->Look(file).size;\n'
         '  } else {\n'
         '    *size = static_cast<uint64_t>(info->size);\n'),
        ('                              leveldb::Logger** result) {\n'
         '  *result = nullptr;\n'
         '  FilePath path = FilePath::FromUTF8Unsafe(fname);\n',
         '                              leveldb::Logger** result) {\n'
         '  *result = nullptr;\n'
         '  FilePath path = FilePath::FromUTF8Unsafe(fname);\n'
         '  if (g_seal) {\n'
         '    filesystem_->DeleteFile(path);\n'
         '    filesystem_->DeleteFile(path.AddExtensionASCII("old"));\n'
         '    return Status::NotSupported(fname);\n'
         '  }\n'),
        ('  *result = new ChromiumSequentialFile(fname, std::move(open_result));\n',
         '  *result = g_seal\n'
         '                ? g_seal->Read(std::move(open_result))\n'
         '                : new ChromiumSequentialFile(fname, std::move(open_result));\n'),
        ('        new ChromiumRandomAccessFile(std::move(file_path), std::move(file));\n'
         '  }\n',
         '        new ChromiumRandomAccessFile(std::move(file_path), std::move(file));\n'
         '  }\n'
         '  if (g_seal) {\n'
         '    *result = g_seal->Read(*result);\n'
         '  }\n'),
        ('  *result = new ChromiumWritableFile(fname, std::move(open_result.value()),\n'
         '                                     filesystem_.get());\n',
         '  *result = new ChromiumWritableFile(fname, std::move(open_result.value()),\n'
         '                                     filesystem_.get());\n'
         '  if (g_seal) {\n'
         '    *result = g_seal->Write(*result, Sealed(),\n'
         '                            path.MatchesExtension(table_extension));\n'
         '  }\n'),
        ('  ASSIGN_OR_RETURN(base::File open_result,\n'
         '                   filesystem_->OpenFile(path, base::File::FLAG_OPEN_ALWAYS |\n'
         '                                                   base::File::FLAG_APPEND),\n',
         '  Sealed past;\n'
         '  if (g_seal) {\n'
         '    ASSIGN_OR_RETURN(\n'
         '        base::File file,\n'
         '        filesystem_->OpenFile(path, base::File::FLAG_OPEN_ALWAYS |\n'
         '                                        base::File::FLAG_READ |\n'
         '                                        base::File::FLAG_WRITE),\n'
         '        MakeIOError, fname, "Unable to create appendable file",\n'
         '        kNewAppendableFile);\n'
         '    past = g_seal->Look(file);\n'
         '    if (static_cast<uint64_t>(file.GetLength()) != past.end &&\n'
         '        !file.SetLength(past.end)) {\n'
         '      return MakeIOError(fname, "Unable to create appendable file",\n'
         '                         kNewAppendableFile);\n'
         '    }\n'
         '  }\n'
         '  ASSIGN_OR_RETURN(base::File open_result,\n'
         '                   filesystem_->OpenFile(path, base::File::FLAG_OPEN_ALWAYS |\n'
         '                                                   base::File::FLAG_APPEND),\n'),
        ('  *result = new ChromiumWritableFile(fname, std::move(open_result),\n'
         '                                     filesystem_.get());\n',
         '  *result = new ChromiumWritableFile(fname, std::move(open_result),\n'
         '                                     filesystem_.get());\n'
         '  if (g_seal) {\n'
         '    *result = g_seal->Write(*result, past, false);\n'
         '  }\n'),
    ],
    'extensions/browser/scripting_utils.cc': [
        ('  ScriptExecutor* script_executor =\n'
         '      browser_client->GetScriptExecutorForTab(*web_contents);\n',
         '  web_contents =\n'
         '      browser_client->ForAddon(web_contents, permissions.extension_id());\n'
         '  ScriptExecutor* script_executor =\n'
         '      web_contents ? browser_client->GetScriptExecutorForTab(*web_contents)\n'
         '                   : nullptr;\n'),
    ],
    'extensions/browser/api/messaging/message_service.cc': [
        ('  if (!receiver_contents || receiver_contents->GetController().NeedsReload()) {\n',
         '  receiver_contents = ExtensionsBrowserClient::Get()->ForAddon(\n'
         '      receiver_contents, extension_id);\n'
         '  if (!receiver_contents || receiver_contents->GetController().NeedsReload()) {\n'),
    ],
    'extensions/browser/network_permissions_updater.cc': [
        ('''  SetCorsOriginAccessListForExtensionHelper(
      target_contexts, extension, CreateCorsOriginAccessAllowList(extension),
      CreateCorsOriginAccessBlockList(extension),
      std::move(completion_callback));
''', '''  std::vector<network::mojom::CorsOriginPatternPtr> closed =
      CreateCorsOriginAccessBlockList(extension);
  ExtensionsAPIClient::Get()->AddClosedSites(&closed);
  SetCorsOriginAccessListForExtensionHelper(
      target_contexts, extension, CreateCorsOriginAccessAllowList(extension),
      std::move(closed), std::move(completion_callback));
'''),
        ('#include "extensions/browser/extension_registry.h"\n',
         '#include "extensions/browser/api/extensions_api_client.h"\n'
         '#include "extensions/browser/extension_registry.h"\n'),
    ],
    'extensions/common/api/_permission_features.json': [
        ('''    "location": "policy",
    "min_manifest_version": 3
  }],
  "webRequestAuthProvider": {''', '''    "min_manifest_version": 3
  }],
  "webRequestAuthProvider": {'''),
    ],
    'extensions/common/api/_api_features.json': [
        ('  "webstorePrivate": [{\n    "channel": "stable",\n',
         '  "webstorePrivate": [{\n    "channel": "trunk",\n'),
        ('''      "chrome://settings/*"
    ]
  }, {
    "channel": "stable",
    "contexts": ["web_page"],
''', '''      "chrome://settings/*"
    ]
  }, {
    "channel": "trunk",
    "contexts": ["web_page"],
'''),
    ],
    'extensions/browser/api/web_request/extension_web_request_event_router.h': [
        ('''  void ResolvePendingTarget(BlockedRequest& blocked_request,
                            const DispatchTargetKey& target_key,
                            const std::string& event_name,
                            uint64_t request_id);
''', '''  void ResolvePendingTarget(BlockedRequest& blocked_request,
                            const DispatchTargetKey& target_key,
                            const std::string& event_name,
                            uint64_t request_id);
  void GiveUp(const std::string& event_name,
              uint64_t request_id,
              base::Time since);
  bool IsStuck(const ExtensionId& extension_id);
'''),
        ('  BlockedRequestMap blocked_requests_;\n',
         '  BlockedRequestMap blocked_requests_;\n'
         '  std::map<ExtensionId, base::TimeTicks> stuck_;\n'),
    ],
    'extensions/browser/api/web_request/extension_web_request_event_router.cc': [
        ('          response->extension_install_time, response->cancel, old_headers,\n'
         '          new_headers, extra_info_spec);\n',
         '          response->extension_install_time, response->cancel, old_headers,\n'
         '          new_headers,\n'
         '          ExtensionsAPIClient::Get()->ShouldHideResponseHeader(\n'
         '              blocked_request->request->url, "cookie")\n'
         '              ? extra_info_spec & ~ExtraInfoSpec::EXTRA_HEADERS\n'
         '              : extra_info_spec);\n'),
        ('#include "base/strings/string_util.h"\n#include "base/trace_event',
         '#include "base/strings/string_util.h"\n'
         '#include "base/task/sequenced_task_runner.h"\n#include "base/trace_event'),
        ('''    blocked_request.blocking_time = base::Time::Now();
    return true;
''', '''    blocked_request.blocking_time = base::Time::Now();
    const std::string event_name =
        EventRouter::GetBaseEventName(listeners[0]->id.sub_event_name);
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&WebRequestEventRouter::GiveUp,
                       weak_ptr_factory_.GetWeakPtr(), event_name, request->id,
                       blocked_request.blocking_time),
        event_name == keys::kOnAuthRequiredEvent
            ? base::Seconds(30)
            : base::Seconds(3));
    return true;
'''),
        ('        await_response = true;\n', '        await_response = !IsStuck(key.extension_id);\n'),
        ('''void WebRequestEventRouter::OnEventHandlingDone(
    content::BrowserContext* browser_context,
    const ExtensionId& extension_id,
    const std::string& event_name,
    uint64_t request_id,
    content::ChildProcessId render_process_id,
    int web_view_instance_id,
    int worker_thread_id,
    int64_t service_worker_version_id) {
''', '''void WebRequestEventRouter::OnEventHandlingDone(
    content::BrowserContext* browser_context,
    const ExtensionId& extension_id,
    const std::string& event_name,
    uint64_t request_id,
    content::ChildProcessId render_process_id,
    int web_view_instance_id,
    int worker_thread_id,
    int64_t service_worker_version_id) {
  stuck_.erase(extension_id);
'''),
        ('''  const BrowserContextID worker_context_id =
      GetBrowserContextID(&browser_context);
  ResolvePending''', '''  stuck_.erase(worker_id.extension_id);
  const BrowserContextID worker_context_id =
      GetBrowserContextID(&browser_context);
  ResolvePending'''),
        ('''  CHECK(should_collapse_initiator);

  if (ShouldHideEvent(browser_context, *request)) {
''', '''  CHECK(should_collapse_initiator);

  if (original_response_headers &&
      (request->web_request_type == WebRequestResourceType::MAIN_FRAME ||
       request->web_request_type == WebRequestResourceType::SUB_FRAME)) {
    if (ExtensionsAPIClient::Get()->SawPage(
            browser_context, request->url, *original_response_headers,
            request->web_request_type == WebRequestResourceType::MAIN_FRAME)) {
      return net::OK;
    }
  }
  if (ShouldHideEvent(browser_context, *request)) {
'''),
        ('''    const content::ChildProcessTerminationInfo& info) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
''', '''    const content::ChildProcessTerminationInfo& info) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
  stuck_.clear();
'''),
        ('void WebRequestEventRouter::ResolvePendingTarget(\n', '''bool WebRequestEventRouter::IsStuck(const ExtensionId& extension_id) {
  auto found = stuck_.find(extension_id);
  if (found == stuck_.end()) {
    return false;
  }
  if (base::TimeTicks::Now() - found->second < base::Seconds(30)) {
    return true;
  }
  stuck_.erase(found);
  return false;
}

void WebRequestEventRouter::GiveUp(const std::string& event_name,
                                   uint64_t request_id,
                                   base::Time since) {
  BlockedRequest* blocked_request =
      GetBlockedRequestForEvent(request_id, event_name);
  if (!blocked_request || blocked_request->blocking_time != since) {
    return;
  }
  std::vector<DispatchTargetKey> keys;
  for (const auto& [key, spec] : blocked_request->pending_targets) {
    keys.push_back(key);
  }
  for (const DispatchTargetKey& key : keys) {
    stuck_.insert_or_assign(key.extension_id, base::TimeTicks::Now());
    blocked_request = GetBlockedRequestForEvent(request_id, event_name);
    if (!blocked_request) {
      return;
    }
    ResolvePendingTarget(*blocked_request, key, event_name, request_id);
  }
}

void WebRequestEventRouter::ResolvePendingTarget(
'''),
    ],
    'extensions/browser/api/extensions_api_client.cc': [
        ('bool ExtensionsAPIClient::ShouldHideBrowserNetworkRequest(\n',
         'bool ExtensionsAPIClient::SawPage('
         'content::BrowserContext* context,\n'
         '                                  const GURL& url,\n'
         '                                  '
         'const net::HttpResponseHeaders& headers,\n'
         '                                  bool main) {\n'
         '  return false;\n'
         '}\n\n'
         'bool ExtensionsAPIClient::ShouldHideBrowserNetworkRequest(\n'),
    ],
    'extensions/browser/api/web_request/web_request_event_details.cc': [
        ('    base::ListValue request_headers = request_headers_->Clone();\n',
         '    base::ListValue request_headers = request_headers_->Clone();\n'
         '    const std::string* at = dict_.FindString(keys::kUrlKey);\n'
         '    const bool closed =\n'
         '        at && ExtensionsAPIClient::Get()->ShouldHideResponseHeader('
         'GURL(*at),\n'
         '                                                                   '
         '"cookie");\n'),
        ('                   base::BindRepeating('
         'helpers::ShouldHideRequestHeader,\n'
         '                                       '
         'browser_context, extra_info_spec));\n',
         '                   base::BindRepeating(\n'
         '                       helpers::ShouldHideRequestHeader, '
         'browser_context,\n'
         '                       closed ? extra_info_spec & '
         '~ExtraInfoSpec::EXTRA_HEADERS\n'
         '                              : extra_info_spec));\n'),
    ],
    'extensions/browser/api/extensions_api_client.h': [
        ('#include "extensions/common/extension_id.h"\n',
         '#include "extensions/common/extension_id.h"\n'
         '#include "services/network/public/mojom/cors_origin_pattern.mojom-forward.h"\n'),
        ('class GURL;\nclass KeyedServiceBaseFactory;\n', 'class GURL;\nclass KeyedServiceBaseFactory;\n\nnamespace net {\nclass HttpResponseHeaders;\n}\n'),
        ('''  virtual bool ShouldHideBrowserNetworkRequest(
      content::BrowserContext* context,
      const WebRequestInfo& request) const;
''', '''  virtual bool ShouldHideBrowserNetworkRequest(
      content::BrowserContext* context,
      const WebRequestInfo& request) const;
  virtual bool SawPage(content::BrowserContext* context,
                       const GURL& url,
                       const net::HttpResponseHeaders& headers,
                       bool main);
  virtual void AddClosedSites(
      std::vector<network::mojom::CorsOriginPatternPtr>* list) {}
'''),
    ],
    'extensions/browser/api/permissions/permissions_api.cc': [
        ('''  if (!native_window && g_dialog_action == DialogAction::kDefault) {
    return RespondNow(Error("Could not find an active window."));
  }

''', ''),
    ],
    'extensions/browser/api/cookies/cookies_api.cc': [
        ('''  if (extension->permissions_data()->GetPageAccess(
          url, extension_misc::kUnknownTabId, /*error=*/nullptr) !=
      PermissionsData::PageAccess::kAllowed) {
''', '''  if (extension->permissions_data()->GetPageAccess(
          url, extension_misc::kUnknownTabId, /*error=*/nullptr) !=
          PermissionsData::PageAccess::kAllowed ||
      ExtensionsAPIClient::Get()->ShouldHideResponseHeader(url,
                                                           "Set-Cookie")) {
'''),
        ('''      !change.cookie.PartitionKey()->IsSerializeable()) {
    return;
  }
''', '''      !change.cookie.PartitionKey()->IsSerializeable()) {
    return;
  }
  if (ExtensionsAPIClient::Get()->ShouldHideResponseHeader(
          cookies_helpers::GetURLFromCanonicalCookie(change.cookie),
          "Set-Cookie")) {
    return;
  }
'''),
    ],
    'extensions/browser/api/cookies/cookies_helpers.cc': [
        ('#include "extensions/browser/extensions_browser_client.h"\n',
         '#include "extensions/browser/api/extensions_api_client.h"\n'
         '#include "extensions/browser/extensions_browser_client.h"\n'),
        ('''          cookie_domain_url, extension_misc::kUnknownTabId, nullptr) !=
      PermissionsData::PageAccess::kAllowed) {
''', '''          cookie_domain_url, extension_misc::kUnknownTabId, nullptr) !=
          PermissionsData::PageAccess::kAllowed ||
      ExtensionsAPIClient::Get()->ShouldHideResponseHeader(cookie_domain_url,
                                                           "Set-Cookie")) {
'''),
    ],
    'extensions/browser/extension_host.cc': [
        ('#include "components/javascript_dialogs/app_modal_dialog_manager.h"\n', ''),
        ('  return javascript_dialogs::AppModalDialogManager::GetInstance();\n',
         '  return nullptr;\n'),
    ],
    'extensions/browser/BUILD.gn': [
        ('    "//components/javascript_dialogs",\n', ''),
        ('    "//components/permissions",\n', ''),
        ('    deps += [ "//components/resources:components_resources_grit" ]\n', ''),
        ('      "//components/page_load_metrics/browser",\n', ''),
        ('    "//components/update_client",\n    "//components/url_pattern_index",\n',
         '    "//components/url_pattern_index",\n'),
        ('if (enable_desktop_android_extensions) {\n  import("//build/config/android/rules.gni")',
         'if (is_android) {\n  import("//build/config/android/rules.gni")'),
        ('if (enable_desktop_android_extensions) {\n  java_cpp_enum',
         'if (is_android) {\n  java_cpp_enum'),
        ('source_set("browser_sources") {\n  visibility = [ "./*" ]\n',
         'source_set("browser_sources") {\n  visibility = [\n    "./*",\n    "//engine/*",\n  ]\n'),
    ],
    'extensions/renderer/BUILD.gn': [
        ('    "//chrome:resources",\n', ''),
    ],
    'extensions/renderer/extensions_renderer_client.h': [
        ('  virtual bool IsIncognitoProcess() const = 0;\n',
         '  virtual bool IsIncognitoProcess() const = 0;\n\n'
         '  virtual bool MayRunIn(content::RenderFrame* frame) const { return true; }\n'
         '  virtual void WillRunIn(content::RenderFrame* frame) {}\n'
         '  virtual const std::string* Bounds(const std::string& id) const {\n'
         '    return nullptr;\n'
         '  }\n'
         '  virtual bool MustWait(content::RenderFrame* frame,\n'
         '                        const std::string& id) const {\n'
         '    return false;\n'
         '  }\n'),
    ],
    'extensions/renderer/extension_frame_helper.cc': [
        ('#include "extensions/renderer/dispatcher.h"\n',
         '#include "extensions/renderer/dispatcher.h"\n'
         '#include "extensions/renderer/extensions_renderer_client.h"\n'),
        ('''    delayed_main_world_script_initialization_ = false;
  }
  extension_dispatcher_->DidCreateScriptContext(render_frame()->GetWebFrame(),
''','''    delayed_main_world_script_initialization_ = false;
  } else if (world_id <
             ExtensionsRendererClient::Get()->GetLowestIsolatedWorldId()) {
    return;
  }
  extension_dispatcher_->DidCreateScriptContext(render_frame()->GetWebFrame(),
'''),
    ],
    'extensions/renderer/isolated_world_manager.cc': [
        ('  blink::SetIsolatedWorldInfo(world_id, blink_info);\n',
         '  if (const std::string* bounds =\n'
         '          ExtensionsRendererClient::Get()->Bounds('
         'world_info.host_id)) {\n'
         '    blink_info.is_restricted = true;\n'
         '    blink_info.content_security_policy =\n'
         '        blink::WebString::FromUtf8(*bounds);\n'
         '  }\n'
         '  blink::SetIsolatedWorldInfo(world_id, blink_info);\n'),
        ('#include "extensions/renderer/isolated_world_manager.h"\n',
         '#include "extensions/renderer/isolated_world_manager.h"\n\n'
         '#include "extensions/renderer/extensions_renderer_client.h"\n'),
    ],
    'extensions/renderer/script_injection_manager.h': [
        ('  void OnRenderFrameCreated(content::RenderFrame* render_frame);\n',
         '  void OnRenderFrameCreated(content::RenderFrame* render_frame);\n\n'
         '  void Wake(content::RenderFrame* frame);\n'),
    ],
    'extensions/renderer/script_injection_manager.cc': [
        ('void ScriptInjectionManager::InjectScripts('
         'content::RenderFrame* frame,\n',
         'void ScriptInjectionManager::Wake(content::RenderFrame* frame) {\n'
         '  const auto found = frame_statuses_.find(frame);\n'
         '  if (found != frame_statuses_.end() &&\n'
         '      ExtensionsRendererClient::Get()->MayRunIn(frame)) {\n'
         '    InjectScripts(frame, found->second);\n'
         '  }\n'
         '}\n\n'
         'void ScriptInjectionManager::InjectScripts('
         'content::RenderFrame* frame,\n'),
        ('    iter = frame_injections.erase(iter);\n',
         '    iter = frame_injections.erase(iter);\n'
         '    if (ExtensionsRendererClient::Get()->MustWait('
         'frame, injection->host_id().id)) {\n'
         '      pending_injections_.push_back(std::move(injection));\n'
         '      continue;\n'
         '    }\n'),
        ('  switch (injection->TryToInject(\n',
         '  ExtensionsRendererClient::Get()->WillRunIn(injection->render_frame());\n'
         '  switch (injection->TryToInject(\n'),
        ('#include "extensions/renderer/extension_injection_host.h"\n',
         '#include "extensions/renderer/extension_injection_host.h"\n'
         '#include "extensions/renderer/extensions_renderer_client.h"\n'),
        ('    mojom::RunLocation run_location) {\n  auto iter = frame_statuses_.find(frame);\n',
         '    mojom::RunLocation run_location) {\n'
         '  if (!ExtensionsRendererClient::Get()->MayRunIn(frame)) {\n    return;\n  }\n'
         '  auto iter = frame_statuses_.find(frame);\n'),
        ('    content::RenderFrame* render_frame) {\n  std::unique_ptr<const InjectionHost> injection_host;\n',
         '    content::RenderFrame* render_frame) {\n'
         '  if (!ExtensionsRendererClient::Get()->MayRunIn(render_frame)) {\n'
         '    std::move(callback).Run(std::string(), GURL(), std::nullopt);\n    return;\n  }\n'
         '  std::unique_ptr<const InjectionHost> injection_host;\n'),
    ],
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
        ('void WebEncryptedMediaClientImpl::RequestMediaKeySystemAccess(\n'
         '    WebEncryptedMediaRequest request) {\n',
         'extern void (*g_wanted_keys)(const WebString&);\n'
         'void (*g_wanted_keys)(const WebString&) = nullptr;\n\n'
         'void WebEncryptedMediaClientImpl::RequestMediaKeySystemAccess(\n'
         '    WebEncryptedMediaRequest request) {\n'
         '  if (g_wanted_keys) {\n'
         '    g_wanted_keys(request.KeySystem());\n'
         '  }\n'),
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
    'third_party/blink/renderer/core/css/style_engine.cc': [
        ('  ScopedStyleResolver* font_rebuild_resolver = nullptr;\n\n'
         '  ActiveSheetsChange change = CompareActiveStyleSheets(\n'
         '      old_style_sheets, new_style_sheets, /*diffs=*/{}, changed_rule_sets);\n\n'
         '  if (change == kNoActiveSheetsChanged) {\n'
         '    return;\n'
         '  }\n',
         '  ScopedStyleResolver* font_rebuild_resolver = nullptr;\n\n'
         '  ActiveSheetsChange change = CompareActiveStyleSheets(\n'
         '      old_style_sheets, new_style_sheets, /*diffs=*/{}, changed_rule_sets);\n\n'
         '  if (change == kNoActiveSheetsChanged) {\n'
         '    return;\n'
         '  }\n'
         '  MarkAllElementsForStyleRecalc(StyleChangeReasonForTracing::Create(\n'
         '      style_change_reason::kActiveStylesheetsUpdate));\n'),
    ],
    'third_party/blink/renderer/core/canvas_interventions/noise_helper.h': [
        ('                             const int height);\n',
         '                             const int height);\n\n'
         'class ExecutionContext;\n'
         'class SecurityOrigin;\n'
         'class StaticBitmapImage;\n\n'
         'CORE_EXPORT std::optional<NoiseToken> NoiseFor('
         'const SecurityOrigin* top);\n\n'
         'CORE_EXPORT std::optional<NoiseToken> NoiseIn(\n'
         '    const ExecutionContext* context);\n\n'
         'CORE_EXPORT scoped_refptr<StaticBitmapImage> Disguised(\n'
         '    scoped_refptr<StaticBitmapImage> image,\n'
         '    const ExecutionContext* context);\n\n'
         'CORE_EXPORT bool IsSmallDrawing(const gfx::Size& size);\n\n'
         'CORE_EXPORT void DisguiseRead(base::span<uint8_t> pixels,\n'
         '                              int width,\n'
         '                              int height,\n'
         '                              const ExecutionContext* context);\n'),
        ('#include "base/containers/span.h"\n',
         '#include <optional>\n\n'
         '#include "base/containers/span.h"\n'
         '#include "base/memory/scoped_refptr.h"\n'
         '#include "third_party/blink/public/common/fingerprinting_protection/'
         'noise_token.h"\n'
         '#include "ui/gfx/geometry/size.h"\n'),
    ],
    'third_party/blink/renderer/core/offscreencanvas/offscreen_canvas.cc': [
        ('  scoped_refptr<StaticBitmapImage> image_bitmap = '
         'context_->GetImage();\n  if (image_bitmap) {\n'
         '    auto* resolver =',
         '  scoped_refptr<StaticBitmapImage> image_bitmap =\n'
         '      Disguised(context_->GetImage(), '
         'ExecutionContext::From(script_state));\n  if (image_bitmap) {\n'
         '    auto* resolver ='),
        ('#include "third_party/blink/renderer/core/offscreencanvas/'
         'offscreen_canvas.h"\n',
         '#include "third_party/blink/renderer/core/offscreencanvas/'
         'offscreen_canvas.h"\n\n'
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'),
    ],
    'third_party/blink/renderer/modules/webcodecs/video_frame.cc': [
        ('  const auto paint_image = image->PaintImageForCurrentFrame();\n'
         '  const auto sk_image_info =',
         '  if (image_source->IsCanvasElement() || '
         'image_source->IsOffscreenCanvas()) {\n'
         '    image = Disguised(static_cast<StaticBitmapImage*>(image.get()),\n'
         '                      ExecutionContext::From(script_state));\n'
         '  }\n'
         '  const auto paint_image = image->PaintImageForCurrentFrame();\n'
         '  const auto sk_image_info ='),
        ('#include "third_party/blink/renderer/core/frame/deprecation/'
         'deprecation.h"\n',
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'
         '#include "third_party/blink/renderer/core/frame/deprecation/'
         'deprecation.h"\n'),
    ],
    'third_party/blink/renderer/modules/webgl/'
    'webgl_rendering_context_base.cc': [
        ('    ContextGL()->ReadPixels(x, y, width, height, format, type, '
         'data);\n  }\n}\n',
         '    ContextGL()->ReadPixels(x, y, width, height, format, type, '
         'data);\n  }\n'
         '  const auto packed = GetPackPixelStoreParams();\n'
         '  if (!framebuffer && format == GL_RGBA && type == GL_UNSIGNED_BYTE &&\n'
         '      data && width > 0 && height > 0 &&\n'
         '      int64_t{width} * height >= 1024 &&\n'
         '      (!packed.row_length || packed.row_length == width) &&\n'
         '      !packed.skip_pixels && !packed.skip_rows) {\n'
         '    DisguiseRead(UNSAFE_TODO(base::span(\n'
         '                     data, static_cast<size_t>(width) * height * 4)),\n'
         '                 width, height, Host()->GetTopExecutionContext());\n'
         '  }\n}\n'),
        ('#include "third_party/blink/renderer/core/execution_context/'
         'execution_context.h"\n',
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'
         '#include "third_party/blink/renderer/core/execution_context/'
         'execution_context.h"\n'),
    ],
    'third_party/blink/renderer/core/canvas_interventions/noise_helper.cc': [
        ('#include "base/check_op.h"\n',
         '#include "base/check_op.h"\n#include "base/command_line.h"\n'),
        ('#include "base/containers/span_writer.h"\n',
         '#include "base/containers/span_writer.h"\n'
         '#include "base/hash/hash.h"\n'),
        ('#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_hash.h"\n',
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_hash.h"\n'
         '#include "third_party/blink/renderer/core/execution_context/'
         'execution_context.h"\n'
         '#include "third_party/blink/renderer/core/workers/'
         'worker_global_scope.h"\n'
         '#include "third_party/blink/renderer/platform/graphics/'
         'unaccelerated_static_bitmap_image.h"\n'
         '#include "third_party/blink/renderer/platform/weborigin/'
         'security_origin.h"\n'
         '#include "third_party/skia/include/core/SkBitmap.h"\n'
         '#include "third_party/skia/include/core/SkColorSpace.h"\n'
         '#include "third_party/skia/include/core/SkImage.h"\n'),
        ('void NoisePixels(const NoiseHash& token_hash,\n',
         'std::optional<NoiseToken> NoiseFor(const SecurityOrigin* top) {\n'
         '  const std::string seed =\n'
         '      base::CommandLine::ForCurrentProcess()->'
         'GetSwitchValueASCII("noise");\n'
         '  if (seed.empty() || !top) {\n'
         '    return std::nullopt;\n'
         '  }\n'
         '  const std::string site = seed + top->RegistrableDomain().Utf8();\n'
         '  return NoiseToken((static_cast<uint64_t>('
         'base::PersistentHash(site)) << 32) |\n'
         '                    base::PersistentHash(site + seed));\n'
         '}\n\n'
         'std::optional<NoiseToken> NoiseIn(const ExecutionContext* context) {\n'
         '  if (!context || context->CanvasNoiseToken() ||\n'
         '      !context->IsWorkerGlobalScope()) {\n'
         '    return context ? context->CanvasNoiseToken() : std::nullopt;\n'
         '  }\n'
         '  const SecurityOrigin* top =\n'
         '      To<WorkerGlobalScope>(context)->'
         'top_level_frame_security_origin();\n'
         '  return NoiseFor(top ? top : context->GetSecurityOrigin());\n'
         '}\n\n'
         'bool IsSmallDrawing(const gfx::Size& size) {\n'
         '  return size.Area64() <= 500 * 250;\n'
         '}\n\n'
         'void DisguiseRead(base::span<uint8_t> pixels,\n'
         '                  int width,\n'
         '                  int height,\n'
         '                  const ExecutionContext* context) {\n'
         '  const std::optional<NoiseToken> noise = NoiseIn(context);\n'
         '  if (noise) {\n'
         '    NoisePixels(NoiseHash(*noise), pixels, width, height);\n'
         '  }\n'
         '}\n\n'
         'scoped_refptr<StaticBitmapImage> Disguised(\n'
         '    scoped_refptr<StaticBitmapImage> image,\n'
         '    const ExecutionContext* context) {\n'
         '  constexpr uint64_t kMost = 4096 * 4096;\n'
         '  const std::optional<NoiseToken> noise = NoiseIn(context);\n'
         '  if (!image || !noise || image->Size().Area64() > kMost ||\n'
         '      image->Size().IsEmpty()) {\n'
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
         '  NoisePixels(NoiseHash(*noise),\n'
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
        ('  image_pool_.reset();\n'
         '  resource_.reset();\n',
         '  image_pool_.reset();\n'
         '  counted_.reset();\n'
         '  resource_.reset();\n'),
        ('      base::MakeRefCounted<base::RefCountedData<bool>>(true);\n'
         '\n'
         '  resource_ = NewOrRecycledResource();\n',
         '      base::MakeRefCounted<base::RefCountedData<bool>>(true);\n'
         '  counted_.emplace();\n'
         '\n'
         '  resource_ = NewOrRecycledResource();\n'),
        ('  CreateSoftwareSurface();\n'
         '  if (!surface_) {\n'
         '    ResetSharedImagePool();\n',
         '  counted_.emplace();\n'
         '  CreateSoftwareSurface();\n'
         '  if (!surface_) {\n'
         '    ResetSharedImagePool();\n'),
        ('  if (snapshot) {\n'
         '    gfx::Rect snapshot_rect{snapshot->Size()};\n',
         '  const bool partly = snapshot && '
         '!IsSmallDrawing(snapshot->Size()) &&\n'
         '                      image_data->GetSkPixmap().colorType() ==\n'
         '                          kRGBA_8888_SkColorType;\n'
         '  if (!partly) {\n'
         '    snapshot = Disguised(std::move(snapshot), '
         'GetTopExecutionContext());\n'
         '  }\n'
         '  if (snapshot) {\n'
         '    gfx::Rect snapshot_rect{snapshot->Size()};\n'),
        ('      DCHECK(!bounds.intersect('
         'SkIRect::MakeXYWH(sx, sy, sw, sh)));\n    }\n',
         '      DCHECK(!bounds.intersect('
         'SkIRect::MakeXYWH(sx, sy, sw, sh)));\n    }\n'
         '    if (partly) {\n'
         '      const SkPixmap pixels = image_data->GetSkPixmap();\n'
         '      DisguiseRead(UNSAFE_TODO(base::span(\n'
         '                       static_cast<uint8_t*>('
         'pixels.writable_addr()),\n'
         '                       pixels.computeByteSize())),\n'
         '                   pixels.width(), pixels.height(),\n'
         '                   GetTopExecutionContext());\n'
         '    }\n'),
        ('#include "base/trace_event/process_memory_dump.h"\n',
         '#include "base/trace_event/process_memory_dump.h"\n'
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'),
    ],
    'third_party/blink/renderer/core/fragment_directive/'
    'text_fragment_handler.cc': [
        ('kRequestedBeforeReady;\n\n'
         '  if (!shared_highlighting::ShouldOfferLinkToText(\n',
         'kRequestedBeforeReady;\n\n'
         '  if (!GetFrame()->Selection().IsAvailable() ||\n'
         '      !shared_highlighting::ShouldOfferLinkToText(\n'),
    ],
    'third_party/blink/renderer/core/loader/document_loader.cc': [
        ('  frame_->DomWindow()->SetCanvasNoiseToken(std::nullopt);\n',
         '  frame_->DomWindow()->SetCanvasNoiseToken(NoiseFor(\n'
         '      frame_->Tree().Top().GetSecurityContext()->'
         'GetSecurityOrigin()));\n'),
        ('#include "third_party/blink/public/common/features.h"\n',
         '#include "third_party/blink/public/common/features.h"\n'
         '#include "third_party/blink/renderer/core/canvas_interventions/'
         'noise_helper.h"\n'),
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
         'GURL SiteOf(const GURL& url) {\n'
         '  const std::string host(url.GetHost());\n'
         '  if (host.size() < 2 || !host.ends_with(\'.\')) {\n'
         '    return net::SchemefulSite(url).GetURL();\n'
         '  }\n'
         '  const std::string bare = host.substr(0, host.size() - 1);\n'
         '  GURL::Replacements change;\n'
         '  change.SetHostStr(bare);\n'
         '  return net::SchemefulSite(url.ReplaceComponents(change)).GetURL();\n'
         '}\n\n'
         'GURL PageOf(const GURL& url,\n'
         '            const net::NetworkAnonymizationKey& key,\n'
         '            const net::ProxyConfig::ProxyRules& rules) {\n'
         '  const GURL own = SiteOf(url);\n'
         '  const std::optional<net::SchemefulSite>& site = '
         'key.GetTopFrameSite();\n'
         '  if (!site || !rules.bypass_rules.Matches(own, true)) {\n'
         '    return own;\n'
         '  }\n'
         '  const GURL page = SiteOf(site->GetInternalOriginForTesting()\n'
         '                               .GetTupleOrPrecursorTupleIfOpaque()\n'
         '                               .GetURL());\n'
         '  return page.SchemeIsHTTPOrHTTPS() ? page : own;\n'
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
         '                                  '
         'proxy_config_->rules.reverse_bypass\n'
         '                                      ? PageOf(url, '
         'network_anonymization_key,\n'
         '                                               '
         'proxy_config_->rules)\n'
         '                                      : url,\n'),
        ('#include "net/base/proxy_server.h"\n',
         '#include "net/base/proxy_server.h"\n'
         '#include "net/base/schemeful_site.h"\n'),
        ('#include "net/base/net_errors.h"\n',
         '#include "net/base/ip_address.h"\n'
         '#include "net/base/net_errors.h"\n'
         '#include "net/base/network_anonymization_key.h"\n'),
    ],
    'components/download/internal/common/download_file_impl.cc': [
        ('      ANNOTATE_WITH_SOURCE_INFORMATION, full_path, '
         'std::move(callback)));\n'
         '  parameters->client_guid = client_guid;\n',
         '      static_cast<RenameOption>(ANNOTATE_WITH_SOURCE_INFORMATION |\n'
         '                                UNIQUIFY),\n'
         '      full_path, std::move(callback)));\n'
         '  parameters->client_guid = client_guid;\n'),
    ],
    'net/dns/host_resolver.h': [
        ('    bool check_ipv6_on_wifi = true;\n',
         '    bool check_ipv6_on_wifi = true;\n\n'
         '    bool local_names = true;\n'),
    ],
    'net/dns/host_resolver_manager.h': [
        ('  bool check_ipv6_on_wifi_;\n',
         '  bool check_ipv6_on_wifi_;\n  bool local_names_ = true;\n'),
    ],
    'content/browser/loader/subresource_proxying_url_loader_service.cc': [
        ('void SubresourceProxyingURLLoaderService::CreateLoaderAndStart(\n',
         'extern bool (*g_covered_page)(RenderFrameHost*);\n'
         'bool (*g_covered_page)(RenderFrameHost*) = nullptr;\n\n'
         'void SubresourceProxyingURLLoaderService::CreateLoaderAndStart(\n'),
        ('  prefetch_url_loader_service_context_->CreatePrefetchLoaderAndStart(\n',
         '  RenderFrameHost* page = loader_factory_receivers_.current_context()\n'
         '                              ->document.AsRenderFrameHostIfValid();\n'
         '  if (page && g_covered_page && g_covered_page(page)) {\n'
         '    mojo::Remote<network::mojom::URLLoaderClient>(std::move(client))\n'
         '        ->OnComplete(network::URLLoaderCompletionStatus('
         'net::ERR_ABORTED));\n'
         '    return;\n'
         '  }\n'
         '  prefetch_url_loader_service_context_->CreatePrefetchLoaderAndStart(\n'),
    ],
    'storage/browser/quota/quota_temporary_storage_evictor.cc': [
        ('kDiskSpaceShortageAllowanceRatio = 0.5;',
         'kDiskSpaceShortageAllowanceRatio = 1e6;'),
        ('kUsageRatioToStartEviction = 0.7;',
         'kUsageRatioToStartEviction = 1e6;'),
    ],
    'components/services/storage/dom_storage/db_status.h': [
        ('  bool IsCorruption() const;\n',
         '  bool IsCorruption() const;\n  bool IsFull() const;\n'),
    ],
    'components/services/storage/dom_storage/db_status.cc': [
        ('bool DbStatus::IsCorruption() const {\n',
         'bool DbStatus::IsFull() const {\n'
         '  return database_engine_code_ ? (*database_engine_code_ & 0xff) == 13\n'
         '                               : msg_.find("NO_SPACE") != std::string::npos ||\n'
         '                                     msg_.find("::8)") != std::string::npos;\n'
         '}\n\n'
         'bool DbStatus::IsCorruption() const {\n'),
    ],
    'components/services/storage/dom_storage/leveldb/dom_storage_database_leveldb.h': [
        ('  leveldb::DB* GetLevelDBDatabase(\n'
         '      base::PassKey<DomStorageBatchOperationLevelDB> key) const;\n',
         '  leveldb::DB* GetLevelDBDatabase(\n'
         '      base::PassKey<DomStorageBatchOperationLevelDB> key) const;\n'
         '  DbStatus WriteOrKeep(leveldb::WriteBatch* batch);\n'
         '  const leveldb::WriteBatch* late() const { return late_.get(); }\n'),
        ('  std::unique_ptr<leveldb::DB> db_;\n',
         '  void WriteLate();\n\n'
         '  std::unique_ptr<leveldb::DB> db_;\n'
         '  std::unique_ptr<leveldb::WriteBatch> late_;\n'
         '  bool waiting_ = false;\n'),
        ('namespace leveldb {\nclass DB;\n',
         'namespace leveldb {\nclass DB;\nclass WriteBatch;\n'),
    ],
    'components/services/storage/dom_storage/leveldb/dom_storage_database_leveldb.cc': [
        ('DomStorageDatabaseLevelDB::~DomStorageDatabaseLevelDB() {\n',
         'DbStatus DomStorageDatabaseLevelDB::WriteOrKeep(leveldb::WriteBatch* batch) {\n'
         '  if (late_) {\n'
         '    if (late_->ApproximateSize() < (64u << 20)) {\n'
         '      late_->Append(*batch);\n'
         '    }\n'
         '    batch = late_.get();\n'
         '  }\n'
         '  leveldb::Status status =\n'
         '      db_ ? db_->Write(leveldb::WriteOptions(), batch)\n'
         '          : leveldb_env::OpenDB(options_, name_, &db_);\n'
         '  if (name_.empty() || (!late_ && !FromLevelDBStatus(status).IsFull())) {\n'
         '    return FromLevelDBStatus(status);\n'
         '  }\n'
         '  if (!status.ok() && db_) {\n'
         '    const std::string probe = name_ + "/ROOM";\n'
         '    const bool room =\n'
         '        leveldb::WriteStringToFile(options_.env, std::string(1 << 20, 0), probe)\n'
         '            .ok();\n'
         '    options_.env->RemoveFile(probe);\n'
         '    if (room) {\n'
         '      db_.reset();\n'
         '      status = leveldb_env::OpenDB(options_, name_, &db_);\n'
         '      if (status.ok()) {\n'
         '        status = db_->Write(leveldb::WriteOptions(), batch);\n'
         '      }\n'
         '    }\n'
         '  } else if (status.ok() && late_ && db_) {\n'
         '    status = db_->Write(leveldb::WriteOptions(), batch);\n'
         '  }\n'
         '  if (status.ok()) {\n'
         '    late_.reset();\n'
         '    return DbStatus::OK();\n'
         '  }\n'
         '  if (!late_) {\n'
         '    late_ = std::make_unique<leveldb::WriteBatch>(*batch);\n'
         '  }\n'
         '  if (!waiting_) {\n'
         '    waiting_ = true;\n'
         '    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(\n'
         '        FROM_HERE,\n'
         '        base::BindOnce(&DomStorageDatabaseLevelDB::WriteLate,\n'
         '                       weak_factory_.GetWeakPtr()),\n'
         '        base::Seconds(10));\n'
         '  }\n'
         '  return DbStatus::IOError("NO_SPACE");\n'
         '}\n\n'
         'void DomStorageDatabaseLevelDB::WriteLate() {\n'
         '  waiting_ = false;\n'
         '  if (late_) {\n'
         '    leveldb::WriteBatch none;\n'
         '    WriteOrKeep(&none);\n'
         '  }\n'
         '}\n\n'
         'DomStorageDatabaseLevelDB::~DomStorageDatabaseLevelDB() {\n'
         '  WriteLate();\n'),
        ('#include "third_party/leveldatabase/src/include/leveldb/status.h"\n',
         '#include "third_party/leveldatabase/src/include/leveldb/status.h"\n'
         '#include "third_party/leveldatabase/src/include/leveldb/write_batch.h"\n'),
        ('                                      std::move(value_bytes)));\n'
         '      });\n'
         '  if (!status.ok()) {\n'
         '    return base::unexpected(std::move(status));\n'
         '  }\n',
         '                                      std::move(value_bytes)));\n'
         '      });\n'
         '  if (!status.ok()) {\n'
         '    return base::unexpected(std::move(status));\n'
         '  }\n'
         '  if (late_) {\n'
         '    struct Over : leveldb::WriteBatch::Handler {\n'
         '      void Put(const leveldb::Slice& key,\n'
         '               const leveldb::Slice& value) override {\n'
         '        if (key.starts_with(prefix)) {\n'
         '          (*to)[base::ToVector(\n'
         '              base::as_byte_span(key).subspan(prefix.size()))] =\n'
         '              base::ToVector(base::as_byte_span(value));\n'
         '        }\n'
         '      }\n'
         '      void Delete(const leveldb::Slice& key) override {\n'
         '        if (key.starts_with(prefix)) {\n'
         '          to->erase(base::ToVector(\n'
         '              base::as_byte_span(key).subspan(prefix.size())));\n'
         '        }\n'
         '      }\n'
         '      leveldb::Slice prefix;\n'
         '      raw_ptr<std::map<Key, Value>> to;\n'
         '    } over;\n'
         '    over.prefix = MakeSlice(prefix);\n'
         '    over.to = &entries;\n'
         '    late_->Iterate(&over);\n'
         '  }\n'),
        ('#include "base/memory/ptr_util.h"\n',
         '#include "base/memory/ptr_util.h"\n#include "base/memory/raw_ptr.h"\n'),
    ],
    'components/services/storage/dom_storage/leveldb/dom_storage_batch_operation_leveldb.cc': [
        ('DbStatus DomStorageBatchOperationLevelDB::Commit() {\n'
         '  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);\n',
         'DbStatus DomStorageBatchOperationLevelDB::Commit() {\n'
         '  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);\n'
         '  if (database_ && database_->late()) {\n'
         '    return database_->WriteOrKeep(&write_batch_);\n'
         '  }\n'),
        ('DbStatus DomStorageBatchOperationLevelDB::DeletePrefixed(KeyView prefix) {\n'
         '  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);\n',
         'DbStatus DomStorageBatchOperationLevelDB::DeletePrefixed(KeyView prefix) {\n'
         '  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);\n'
         '  if (database_ && database_->late()) {\n'
         '    leveldb::WriteBatch none;\n'
         '    database_->WriteOrKeep(&none);\n'
         '  }\n'),
        ('  return FromLevelDBStatus(db->Write(leveldb::WriteOptions(), &write_batch_));\n',
         '  return database_->WriteOrKeep(&write_batch_);\n'),
        ('        write_batch_.Delete(key);\n'
         '      });\n'
         '  return status;\n',
         '        write_batch_.Delete(key);\n'
         '      });\n'
         '  if (database_->late()) {\n'
         '    struct Late : leveldb::WriteBatch::Handler {\n'
         '      void Put(const leveldb::Slice& key, const leveldb::Slice&) override {\n'
         '        if (key.starts_with(prefix)) {\n'
         '          to->Delete(key);\n'
         '        }\n'
         '      }\n'
         '      void Delete(const leveldb::Slice&) override {}\n'
         '      leveldb::Slice prefix;\n'
         '      raw_ptr<leveldb::WriteBatch> to;\n'
         '    } late;\n'
         '    late.prefix = MakeSlice(prefix);\n'
         '    late.to = &write_batch_;\n'
         '    database_->late()->Iterate(&late);\n'
         '  }\n'
         '  return status;\n'),
        ('#include "base/types/pass_key.h"\n',
         '#include "base/memory/raw_ptr.h"\n#include "base/types/pass_key.h"\n'),
    ],
    'components/services/storage/dom_storage/local_storage_impl.cc': [
        ('  if (!outcome.open_status.ok()) {\n',
         '  if (!in_memory_ && outcome.open_status.IsFull()) {\n'
         '    database_.reset();\n'
         '    InitiateConnection(true);\n'
         '    return;\n'
         '  }\n'
         '  if (!outcome.open_status.ok()) {\n'),
        ('  commit_error_count_++;\n',
         '  if (status.IsFull()) {\n    return;\n  }\n  commit_error_count_++;\n'),
    ],
    'components/services/storage/dom_storage/session_storage_impl.cc': [
        ('  if (!outcome.open_status.ok()) {\n',
         '  if (!in_memory_ && outcome.open_status.IsFull()) {\n'
         '    database_.reset();\n'
         '    InitiateConnection(true);\n'
         '    return;\n'
         '  }\n'
         '  if (!outcome.open_status.ok()) {\n'),
        ('  commit_error_count_++;\n',
         '  if (status.IsFull()) {\n    return;\n  }\n  commit_error_count_++;\n'),
    ],
    'components/services/storage/service_worker/service_worker_database.cc': [
        ('ServiceWorkerDatabase::Status LevelDBStatusToServiceWorkerDBStatus(\n'
         '    const leveldb::Status& status) {\n',
         'bool g_full = false;\n\n'
         'ServiceWorkerDatabase::Status LevelDBStatusToServiceWorkerDBStatus(\n'
         '    const leveldb::Status& status) {\n'
         '  g_full |= status.ToString().find("NO_SPACE") != std::string::npos ||\n'
         '            status.ToString().find("::8)") != std::string::npos;\n'),
        ('  Disable(FROM_HERE, Status::kOk);\n\n  if (IsDatabaseInMemory()) {\n',
         '  Disable(FROM_HERE, Status::kOk);\n\n'
         '  if (g_full && !IsDatabaseInMemory()) {\n'
         '    return Status::kErrorIOError;\n'
         '  }\n'
         '  if (IsDatabaseInMemory()) {\n'),
    ],
    'net/extras/sqlite/sqlite_persistent_store_backend_base.h': [
        ('  bool corruption_detected_ = false;\n',
         '  bool corruption_detected_ = false;\n  bool no_room_ = false;\n'),
    ],
    'net/extras/sqlite/sqlite_persistent_store_backend_base.cc': [
        ('  if (db_ && db_->is_open())\n    db_->Raze();\n',
         '  if (db_ && db_->is_open() && !no_room_) {\n'
         '    db_->Raze();\n'
         '  }\n'),
        ('  if (!sql::IsErrorCatastrophic(error))\n    return;\n',
         '  const int kind = error & 0xff;\n'
         '  no_room_ |= kind == 13;\n'
         '  if (!sql::IsErrorCatastrophic(error)) {\n'
         '    return;\n'
         '  }\n'),
    ],
    'net/disk_cache/cache_encryption_delegate.h': [
        ('  GetCacheEntryHasher() = 0;\n};\n',
         '  GetCacheEntryHasher() = 0;\n};\n\n'
         'inline CacheEncryptionDelegate* (*g_seal_cache)() = nullptr;\n'),
    ],
    'net/disk_cache/disk_cache.cc': [
        ('  CacheCreator* creator =\n'
         '      new CacheCreator(path, reset_handling, max_bytes, type, backend_type,\n',
         '  if (!cache_encryption_delegate && net::g_seal_cache &&\n'
         '      backend_type == net::CACHE_BACKEND_SIMPLE) {\n'
         '    cache_encryption_delegate = net::g_seal_cache();\n'
         '  }\n'
         '  CacheCreator* creator =\n'
         '      new CacheCreator(path, reset_handling, max_bytes, type, backend_type,\n'),
        ('  if (type_ == net::DISK_CACHE) {\n    InitEncryptionAndRun();\n',
         '  if (cache_encryption_delegate_) {\n    InitEncryptionAndRun();\n'),
    ],
    'net/http/http_cache_transaction.cc': [
        ('bool HttpCache::Transaction::MaybeRejectBasedOnEntryInMemoryData(\n'
         '    uint8_t in_memory_info) {\n',
         'bool HttpCache::Transaction::MaybeRejectBasedOnEntryInMemoryData(\n'
         '    uint8_t in_memory_info) {\n'
         '  if (request_->is_main_frame_navigation) {\n'
         '    return false;\n'
         '  }\n'),
        ('  } else if (response_.was_cached) {\n',
         '  } else if (response_.was_cached ||\n'
         '             (entry_ && couldnt_conditionalize_request_ && !partial_)) {\n'),
    ],
    'net/proxy_resolution/configured_proxy_resolution_service.cc': [
        ('  int rv = TryResolveSynchronously(url, ',
         '  if (proxy_delegate_) {\n'
         '    ProxyInfo way;\n'
         '    way.UseDirect();\n'
         '    proxy_delegate_->OnResolveProxy(url, network_anonymization_key, '
         'method,\n'
         '                                    proxy_retry_info_, &way);\n'
         '    if (!way.is_direct()) {\n'
         '      result->UseDirect();\n'
         '      return ProcessResolutionResult(url, '
         'network_anonymization_key, method,\n'
         '                                     result, OK, net_log);\n'
         '    }\n'
         '  }\n\n'
         '  int rv = TryResolveSynchronously(url, '),
    ],
    'services/network/p2p/socket_manager.h': [
        ('  raw_ptr<net::URLRequestContext> url_request_context_;\n',
         '  bool GoesAnotherWay(const std::string& host_name) const;\n\n'
         '  raw_ptr<net::URLRequestContext> url_request_context_;\n'),
    ],
    'services/network/p2p/socket_manager.cc': [
        ('  if (!proxy_resolving_socket_factory_) {\n',
         '  if (type == P2P_SOCKET_UDP && GoesAnotherWay("invalid")) {\n'
         '    return;\n'
         '  }\n\n'
         '  if (!proxy_resolving_socket_factory_) {\n'),
        ('void P2PSocketManager::GetHostAddress(\n',
         'bool P2PSocketManager::GoesAnotherWay('
         'const std::string& host_name) const {\n'
         '  net::ProxyDelegate* ways = '
         'url_request_context_->proxy_delegate();\n'
         '  net::ProxyInfo way;\n'
         '  way.UseDirect();\n'
         '  if (ways) {\n'
         '    ways->OnResolveProxy(GURL("https://" + host_name),\n'
         '                         network_anonymization_key_, "GET",\n'
         '                         net::ProxyRetryInfoMap(), &way);\n'
         '  }\n'
         '  return !way.is_direct();\n'
         '}\n\n'
         'void P2PSocketManager::GetHostAddress(\n'),
        ('#include "net/base/port_util.h"\n',
         '#include "net/base/port_util.h"\n'
         '#include "net/base/proxy_delegate.h"\n'),
        ('#include "net/log/net_log_with_source.h"\n',
         '#include "net/log/net_log_with_source.h"\n'
         '#include "net/proxy_resolution/proxy_info.h"\n'
         '#include "net/proxy_resolution/proxy_retry_info.h"\n'),
        ('    mojom::P2PSocketManager::GetHostAddressCallback callback) {\n',
         '    mojom::P2PSocketManager::GetHostAddressCallback callback) {\n'
         '  if (GoesAnotherWay(host_name)) {\n'
         '    std::move(callback).Run(net::IPAddressList());\n'
         '    return;\n'
         '  }\n'),
    ],
    'net/dns/host_resolver_manager.cc': [
        ('  PrioritizedDispatcher::Limits job_limits = '
         'GetDispatcherLimits(options);\n',
         '  local_names_ = options.local_names;\n'
         '  PrioritizedDispatcher::Limits job_limits = '
         'GetDispatcherLimits(options);\n'),
        ('      if ((job_key.flags & HOST_RESOLVER_CANONNAME) && '
         'has_address_type) {\n',
         '      if ((job_key.flags & HOST_RESOLVER_CANONNAME) && '
         'has_address_type &&\n'
         '          local_names_) {\n'),
        ('      } else if (!ResemblesMulticastDNSName('
         'job_key.host.GetHostname())) {\n',
         '      } else if (!local_names_ ||\n'
         '                 !ResemblesMulticastDNSName('
         'job_key.host.GetHostname())) {\n'),
        ('  std::optional<HostCache::Entry> resolved =\n'
         '      ServeLocalhost(job_key.host.GetHostname(), '
         'job_key.query_types,\n',
         '  if (!local_names_ && job_key.source == '
         'HostResolverSource::MULTICAST_DNS) {\n'
         '    return HostCache::Entry(ERR_NAME_NOT_RESOLVED,\n'
         '                            HostCache::Entry::SOURCE_UNKNOWN);\n'
         '  }\n'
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
         '      options.local_names = false;\n'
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
    'services/network/url_loader.h': [
        ('#include "net/base/load_states.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "net/base/load_states.h"\n'),
        ('  bool has_credentialed_cached_redirect_ = false;\n',
         '  bool has_credentialed_cached_redirect_ = false;\n'
         '  engine::Load counted_;\n'),
    ],
    'services/network/websocket.h': [
        ('#include "net/base/network_handle.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "net/base/network_handle.h"\n'),
        ('  class WebSocketEventHandler;\n'
         '  struct CloseInfo;\n',
         '  class WebSocketEventHandler;\n'
         '  struct CloseInfo;\n'
         '  engine::Line counted_;\n'),
    ],
    'services/network/web_transport.h': [
        ('#include "base/timer/timer.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "base/timer/timer.h"\n'),
        ('  class DatagramWritable;\n',
         '  class DatagramWritable;\n'
         '  engine::Line counted_;\n'),
    ],
    'services/network/p2p/socket.h': [
        ('#include "net/base/ip_endpoint.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "net/base/ip_endpoint.h"\n'),
        ('  ProtocolType protocol_type_;\n',
         '  ProtocolType protocol_type_;\n'
         '  engine::Line counted_;\n'),
    ],
    'services/network/tcp_connected_socket.h': [
        ('#include "net/base/address_family.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "net/base/address_family.h"\n'),
        ('  std::unique_ptr<SocketDataPump> socket_data_pump_;\n',
         '  std::unique_ptr<SocketDataPump> socket_data_pump_;\n'
         '  engine::Line counted_;\n'),
    ],
    'media/mojo/clients/mojo_video_decoder.h': [
        ('#include "ui/gfx/color_space.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "ui/gfx/color_space.h"\n'),
        (' private:\n'
         '  void FailInit(InitCB init_cb, DecoderStatus err);\n',
         ' private:\n'
         '  void FailInit(InitCB init_cb, DecoderStatus err);\n'
         '  engine::Drawing counted_;\n'),
    ],
    'media/mojo/clients/mojo_audio_decoder.h': [
        ('#include "mojo/public/cpp/bindings/associated_receiver.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "mojo/public/cpp/bindings/associated_receiver.h"\n'),
        (' private:\n'
         '  void BindRemoteDecoder();\n',
         ' private:\n'
         '  void BindRemoteDecoder();\n'
         '  engine::Drawing counted_;\n'),
    ],
    'media/mojo/clients/mojo_video_encode_accelerator.h': [
        ('#include "media/video/video_encode_accelerator.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "media/video/video_encode_accelerator.h"\n'),
        ('  ~MojoVideoEncodeAccelerator() override;\n',
         '  ~MojoVideoEncodeAccelerator() override;\n'
         '  engine::Drawing counted_;\n'),
    ],
    'third_party/blink/renderer/platform/graphics/gpu/drawing_buffer.h': [
        ('#include "ui/gfx/geometry/size.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "ui/gfx/geometry/size.h"\n'),
        (' private:\n'
         '  friend class ScopedStateRestorer;\n'
         '  friend class ColorBuffer;\n',
         ' private:\n'
         '  friend class ScopedStateRestorer;\n'
         '  friend class ColorBuffer;\n'
         '  engine::Drawing counted_;\n'),
    ],
    'third_party/blink/renderer/platform/graphics/gpu/'
    'dawn_control_client_holder.h': [
        ('#include "third_party/blink/renderer/platform/wtf/hash_set.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "third_party/blink/renderer/platform/wtf/hash_set.h"\n'),
        ('  friend class RefCounted<DawnControlClientHolder>;\n'
         '  ~DawnControlClientHolder();\n',
         '  friend class RefCounted<DawnControlClientHolder>;\n'
         '  ~DawnControlClientHolder();\n'
         '  engine::Drawing counted_;\n'),
    ],
    'third_party/blink/renderer/platform/graphics/'
    'accelerated_static_bitmap_image.h': [
        ('#include "gpu/command_buffer/common/shared_image_usage.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "gpu/command_buffer/common/shared_image_usage.h"\n'),
        (' private:\n'
         '  AcceleratedStaticBitmapImage(\n',
         ' private:\n'
         '  engine::Drawing counted_;\n'
         '  AcceleratedStaticBitmapImage(\n'),
    ],
    'third_party/blink/renderer/platform/graphics/'
    'canvas_non_2d_resource_provider.cc': [
        ('#include "base/check.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "base/check.h"\n'),
        ('  bool resource_is_lost_ = false;\n',
         '  bool resource_is_lost_ = false;\n'
         '  engine::Drawing counted_;\n'),
    ],
    'third_party/blink/renderer/modules/webcodecs/video_frame_handle.h': [
        ('#include "third_party/blink/renderer/platform/wtf/'
         'thread_safe_ref_counted.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "third_party/blink/renderer/platform/wtf/'
         'thread_safe_ref_counted.h"\n'),
        ('  friend class ThreadSafeRefCounted<VideoFrameHandle>;\n',
         '  friend class ThreadSafeRefCounted<VideoFrameHandle>;\n'
         '  engine::Drawing counted_;\n'),
    ],
    'services/network/public/mojom/network_service.mojom': [
        ('  SetMaxConnectionsPerProxyChain(\n',
         '  Busy() => (uint32 loads, uint32 lines, bool known);\n'
         '  SetMaxConnectionsPerProxyChain(\n'),
    ],
    'services/network/network_service.h': [
        ('  void SetMaxConnectionsPerProxyChain(\n',
         '  void Busy(BusyCallback callback) override;\n'
         '  void SetMaxConnectionsPerProxyChain(\n'),
    ],
    'content/browser/sandbox_parameters_mac.mm': [
        ('  std::string bundle_path =\n'
         '      sandbox::policy::GetCanonicalPath(base::apple::MainBundlePath()).value();\n',
         '  const base::FilePath bundle = '
         'sandbox::policy::GetCanonicalPath(\n'
         '      base::apple::GetAppBundlePath(target_command_line.GetProgram()));\n'
         '  CHECK_EQ(bundle.Extension(), ".app");\n'
         '  std::string bundle_path = bundle.value();\n'),
    ],
    'content/renderer/worker/embedded_shared_worker_stub.h': [
        ('#include "third_party/blink/public/web/'
         'web_shared_worker_client.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "third_party/blink/public/web/'
         'web_shared_worker_client.h"\n'),
        ('  void Connect(int connection_request_id,\n',
         '  engine::Worker counted_;\n'
         '\n'
         '  void Connect(int connection_request_id,\n'),
    ],
    'content/renderer/service_worker/service_worker_context_client.h': [
        ('#include "v8/include/v8-forward.h"\n',
         '#include "engine/drawn.h"\n'
         '#include "v8/include/v8-forward.h"\n'),
        ('      network_service_disconnect_handler_holder_;\n',
         '      network_service_disconnect_handler_holder_;\n'
         '  engine::Worker counted_;\n'),
    ],
    'net/http/http_auth_cache.h': [
        ('  size_t GetEntriesSizeForTesting();\n',
         '  bool HasServerEntries() const {\n'
         '    for (const auto& [key, entry] : entries_) {\n'
         '      if (key.target == HttpAuth::AUTH_SERVER) {\n'
         '        return true;\n'
         '      }\n'
         '    }\n'
         '    return false;\n'
         '  }\n'
         '\n'
         '  size_t GetEntriesSizeForTesting();\n'),
    ],
    'third_party/blink/renderer/modules/cookie_store/cookie_store.h': [
        ('  void StartObserving();\n',
         '  void Watch();\n'
         '  void Rejoin();\n'
         '  void Lost();\n'
         '  void StartObserving();\n'),
        ('  HeapMojoRemote<network::mojom::blink::RestrictedCookieManager> backend_;\n',
         '  HeapMojoRemote<network::mojom::blink::RestrictedCookieManager> backend_;\n'
         '  int rejoined_ = 0;\n'),
    ],
    'third_party/blink/renderer/modules/cookie_store/cookie_store.cc': [
        ('  DCHECK(backend_);\n'
         '}\n',
         '  DCHECK(backend_);\n'
         '  Watch();\n'
         '}\n'
         '\n'
         'void CookieStore::Watch() {\n'
         '  backend_.set_disconnect_handler(\n'
         '      BindOnce(&CookieStore::Lost, WrapWeakPersistent(this)));\n'
         '}\n'
         '\n'
         'void CookieStore::Lost() {\n'
         '  if (change_listener_receiver_.is_bound() && ++rejoined_ '
         '< 1000) {\n'
         '    Rejoin();\n'
         '  }\n'
         '}\n'
         '\n'
         'void CookieStore::Rejoin() {\n'
         '  ExecutionContext* context = GetExecutionContext();\n'
         '  if (!context || !backend_ || backend_.is_connected()) {\n'
         '    return;\n'
         '  }\n'
         '  const bool observing = change_listener_receiver_.is_bound();\n'
         '  backend_.reset();\n'
         '  change_listener_receiver_.reset();\n'
         '  context->GetBrowserInterfaceBroker().GetInterface(\n'
         '      backend_.BindNewPipeAndPassReceiver(\n'
         '          context->GetTaskRunner(TaskType::kDOMManipulation)));\n'
         '  Watch();\n'
         '  if (observing) {\n'
         '    StartObserving();\n'
         '  }\n'
         '}\n'),
        ('  network::mojom::blink::CookieManagerGetOptionsPtr '
         'backend_options =\n',
         '  Rejoin();\n'
         '  network::mojom::blink::CookieManagerGetOptionsPtr '
         'backend_options =\n'),
        ('  network::mojom::blink::RestrictedCanonicalCookieParamsPtr cookie_params =\n'
         '      ToCookieParams(default_cookie_url_, options, '
         'exception_state, context);\n',
         '  Rejoin();\n'
         '  network::mojom::blink::RestrictedCanonicalCookieParamsPtr cookie_params =\n'
         '      ToCookieParams(default_cookie_url_, options, '
         'exception_state, context);\n'),
        ('#include "services/network/public/cpp/is_potentially_trustworthy.h"\n',
         '#include "services/network/public/cpp/is_potentially_trustworthy.h"\n'
         '#include "third_party/blink/public/platform/'
         'browser_interface_broker_proxy.h"\n'),
    ],
    'third_party/blink/renderer/platform/graphics/'
    'canvas_hibernation_handler.h': [
        ('  void InitiateHibernationIfNecessary();\n',
         '  void InitiateHibernationIfNecessary();\n'
         '  static void LetGo();\n'),
        ('  uint64_t epoch_ = 0;\n',
         '  uint64_t epoch_ = 0;\n'
         '  bool now_ = false;\n'),
    ],
    'third_party/blink/renderer/platform/graphics/'
    'canvas_hibernation_handler.cc': [
        ('CanvasHibernationHandler::CanvasHibernationHandler(Delegate& delegate)\n'
         '    : delegate_(&delegate) {}\n',
         'namespace {\n'
         '\n'
         'std::set<CanvasHibernationHandler*>& Canvases() {\n'
         '  static base::NoDestructor<std::set<CanvasHibernationHandler*>> all;\n'
         '  return *all;\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         'CanvasHibernationHandler::CanvasHibernationHandler(Delegate& delegate)\n'
         '    : delegate_(&delegate) {\n'
         '  Canvases().insert(this);\n'
         '  engine::g_canvases_let_go = '
         '&CanvasHibernationHandler::LetGo;\n'
         '}\n'
         '\n'
         'void CanvasHibernationHandler::LetGo() {\n'
         '  for (CanvasHibernationHandler* one : '
         'std::vector<CanvasHibernationHandler*>(\n'
         '           Canvases().begin(), Canvases().end())) {\n'
         '    if (!Canvases().contains(one) || !one->delegate_ || '
         'one->IsHibernating()) {\n'
         '      continue;\n'
         '    }\n'
         '    ++one->epoch_;\n'
         '    one->now_ = true;\n'
         '    one->Hibernate(base::MemoryReductionTaskContext::kDelayExpired,\n'
         '                   base::TimeDelta());\n'
         '    one->now_ = false;\n'
         '  }\n'
         '}\n'),
        ('CanvasHibernationHandler::~CanvasHibernationHandler() {\n',
         'CanvasHibernationHandler::~CanvasHibernationHandler() {\n'
         '  Canvases().erase(this);\n'),
        ('  if (!delegate_->IsBackingAccelerated()) {\n',
         '  if (!now_ && !delegate_->IsBackingAccelerated()) {\n'),
        ('#include "base/feature_list.h"\n',
         '#include <set>\n'
         '#include <vector>\n'
         '\n'
         '#include "base/feature_list.h"\n'),
        ('#include "base/rand_util.h"\n',
         '#include "base/no_destructor.h"\n'
         '#include "base/rand_util.h"\n'),
        ('#include "cc/layers/texture_layer.h"\n',
         '#include "cc/layers/texture_layer.h"\n'
         '#include "engine/drawn.h"\n'),
    ],
    'third_party/blink/renderer/platform/media/'
    'video_frame_compositor.h': [
        ('#include "cc/layers/surface_layer.h"\n',
         '#include "cc/layers/surface_layer.h"\n'
         '#include "engine/drawn.h"\n'),
        ('  scoped_refptr<media::VideoFrame> current_frame_;\n',
         '  scoped_refptr<media::VideoFrame> current_frame_;\n'
         '  std::optional<engine::Drawing> counted_;\n'),
        ('  bool IsClientSinkAvailable();\n',
         '  bool IsClientSinkAvailable();\n'
         '  static void LetGo();\n'
         '  void Swap(scoped_refptr<media::VideoFrame> old,\n'
         '            scoped_refptr<media::VideoFrame> copy);\n'),
    ],
    'third_party/blink/renderer/platform/media/'
    'video_frame_compositor.cc': [
        ('  current_frame_ = std::move(frame);\n',
         '  current_frame_ = std::move(frame);\n'
         '  counted_.reset();\n'
         '  if (current_frame_->HasSharedImage() ||\n'
         '      current_frame_->HasMappableSharedImage()) {\n'
         '    counted_.emplace();\n'
         '  }\n'),
        ('      submitter_(std::move(submitter)) {\n',
         '      submitter_(std::move(submitter)) {\n'
         '  {\n'
         '    base::AutoLock lock(Films::Get().lock);\n'
         '    Films::Get().all[this] = weak_ptr_factory_.GetWeakPtr();\n'
         '  }\n'
         '  engine::g_films_let_go = &VideoFrameCompositor::LetGo;\n'),
        ('VideoFrameCompositor::~VideoFrameCompositor() {\n',
         'void VideoFrameCompositor::LetGo() {\n'
         '  auto context = SharedGpuContext::ContextProviderWrapper();\n'
         '  gpu::raster::RasterInterface* raster =\n'
         '      context ? context->ContextProvider().RasterInterface() : nullptr;\n'
         '  if (!raster) {\n'
         '    return;\n'
         '  }\n'
         '  struct Held {\n'
         '    base::WeakPtr<VideoFrameCompositor> film;\n'
         '    scoped_refptr<base::SingleThreadTaskRunner> runner;\n'
         '    scoped_refptr<media::VideoFrame> frame;\n'
         '  };\n'
         '  std::vector<Held> held;\n'
         '  {\n'
         '    base::AutoLock lock(Films::Get().lock);\n'
         '    for (const auto& [film, weak] : Films::Get().all) {\n'
         '      base::AutoLock one(film->current_frame_lock_);\n'
         '      if (film->current_frame_ && '
         'film->current_frame_->HasSharedImage() &&\n'
         '          !film->current_frame_->metadata().protected_video) {\n'
         '        held.push_back({weak, film->task_runner_, '
         'film->current_frame_});\n'
         '      }\n'
         '    }\n'
         '  }\n'
         '  for (Held& one : held) {\n'
         '    if (auto copy = '
         'media::ReadbackTextureBackedFrameToMemorySync(*one.frame,\n'
         '                                                          '
         '        raster)) {\n'
         '      PostCrossThreadTask(\n'
         '          *one.runner, FROM_HERE,\n'
         '          CrossThreadBindOnce(&VideoFrameCompositor::Swap, one.film,\n'
         '                              std::move(one.frame), '
         'std::move(copy)));\n'
         '    }\n'
         '  }\n'
         '}\n'
         '\n'
         'void VideoFrameCompositor::Swap(scoped_refptr<media::VideoFrame> old,\n'
         '                                '
         'scoped_refptr<media::VideoFrame> copy) {\n'
         '  if (!rendering_ && GetCurrentFrame() == old) {\n'
         '    PaintSingleFrame(std::move(copy), true);\n'
         '  }\n'
         '}\n'
         '\n'
         'VideoFrameCompositor::~VideoFrameCompositor() {\n'
         '  {\n'
         '    base::AutoLock lock(Films::Get().lock);\n'
         '    Films::Get().all.erase(this);\n'
         '  }\n'),
        ('#include "base/synchronization/waitable_event.h"\n',
         '#include <map>\n'
         '#include <vector>\n'
         '\n'
         '#include "base/no_destructor.h"\n'
         '#include "base/synchronization/waitable_event.h"\n'),
        ('#include "media/base/video_frame.h"\n',
         '#include "media/base/video_frame.h"\n'
         '#include "media/base/video_util.h"\n'
         '#include "third_party/blink/renderer/platform/graphics/'
         'gpu/shared_gpu_context.h"\n'
         '#include "third_party/blink/renderer/platform/graphics/'
         'web_graphics_context_3d_provider_wrapper.h"\n'),
        ('constexpr const char VideoFrameCompositor::kTracingCategory[];\n',
         'constexpr const char VideoFrameCompositor::kTracingCategory[];\n'
         '\n'
         'namespace {\n'
         '\n'
         'struct Films {\n'
         '  static Films& Get() {\n'
         '    static base::NoDestructor<Films> films;\n'
         '    return *films;\n'
         '  }\n'
         '\n'
         '  base::Lock lock;\n'
         '  std::map<VideoFrameCompositor*, '
         'base::WeakPtr<VideoFrameCompositor>> all;\n'
         '};\n'
         '\n'
         '}\n'),
    ],
    'content/browser/cookie_store/cookie_store_manager.h': [
        ('  void ListenToCookieChanges(network::mojom::NetworkContext* network_context,\n',
         '  void ListenAgain();\n'
         '  void ListenToCookieChanges(network::mojom::NetworkContext* network_context,\n'),
    ],
    'content/browser/cookie_store/cookie_store_manager.cc': [
        ('#include "base/sequence_checker.h"\n',
         '#include "base/sequence_checker.h"\n'
         '#include "base/task/sequenced_task_runner.h"\n'),
        ('void CookieStoreManager::ListenToCookieChanges(\n',
         'void CookieStoreManager::ListenAgain() {\n'
         '  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);\n'
         '  StoragePartitionImpl* partition =\n'
         '      service_worker_context_->storage_partition();\n'
         '  if (partition && !cookie_manager_) {\n'
         '    ListenToCookieChanges(partition->GetNetworkContext(), '
         'base::DoNothing());\n'
         '  }\n'
         '}\n'
         '\n'
         'void CookieStoreManager::ListenToCookieChanges(\n'),
        ('      cookie_change_listener_receiver_.BindNewPipeAndPassRemote());\n',
         '      cookie_change_listener_receiver_.BindNewPipeAndPassRemote());\n'
         '  cookie_manager_.set_disconnect_handler(base::BindOnce(\n'
         '      [](base::WeakPtr<CookieStoreManager> manager) {\n'
         '        if (!manager) {\n'
         '          return;\n'
         '        }\n'
         '        manager->cookie_manager_.reset();\n'
         '        manager->cookie_change_listener_receiver_.reset();\n'
         '        base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(\n'
         '            FROM_HERE, '
         'base::BindOnce(&CookieStoreManager::ListenAgain, manager),\n'
         '            base::Seconds(1));\n'
         '      },\n'
         '      weak_factory_.GetWeakPtr()));\n'),
    ],
    'third_party/blink/renderer/modules/canvas/canvas2d/'
    'base_rendering_context_2d.h': [
        ('#include "components/viz/common/gpu/raster_context_provider.h"\n',
         '#include "components/viz/common/gpu/raster_context_provider.h"\n'
         '#include "engine/drawn.h"\n'),
        ('  std::unique_ptr<gpu::SharedImagePool<Resource>> image_pool_;\n',
         '  std::unique_ptr<gpu::SharedImagePool<Resource>> image_pool_;\n'
         '  std::optional<engine::Drawing> counted_;\n'),
    ],
    'content/browser/child_process_launcher_helper_mac.cc': [
        ('  const std::string* Query(sandbox::mojom::Sandbox '
         'sandbox_type) {\n',
         '  const std::string* Query(sandbox::mojom::Sandbox '
         'sandbox_type,\n'
         '                           const base::FilePath& program) {\n'),
        ('    auto it = cache_.find(sandbox_type);\n',
         '    auto it = cache_.find({sandbox_type, program});\n'),
        ('  void Insert(sandbox::mojom::Sandbox sandbox_type, const '
         'std::string& policy) {\n',
         '  void Insert(sandbox::mojom::Sandbox sandbox_type,\n'
         '              const base::FilePath& program,\n'
         '              const std::string& policy) {\n'),
        ('    cache_.emplace(sandbox_type, policy);\n',
         '    cache_.emplace(std::make_pair(sandbox_type, program), '
         'policy);\n'),
        ('  base::flat_map<sandbox::mojom::Sandbox, std::string> '
         'cache_ GUARDED_BY(lock_);\n',
         '  base::flat_map<std::pair<sandbox::mojom::Sandbox, '
         'base::FilePath>,\n'
         '                 std::string>\n'
         '      cache_ GUARDED_BY(lock_);\n'),
        ('        SandboxProfileCache::Get().Query(sandbox_type);\n',
         '        SandboxProfileCache::Get().Query(sandbox_type,\n'
         '                                         '
         'command_line_->GetProgram());\n'),
        ('        SandboxProfileCache::Get().Insert(sandbox_type, '
         'serialized_policy_);\n',
         '        SandboxProfileCache::Get().Insert(\n'
         '            sandbox_type, command_line_->GetProgram(), '
         'serialized_policy_);\n'),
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
    'device/fido/fido_discovery_factory.h': [
        ('  virtual bool IsTestOverride();\n',
         '  virtual bool IsTestOverride();\n'
         '  void set_phone_later() { phone_later_ = true; }\n'
         '  bool phone_later() const { return phone_later_; }\n'),
        (' private:\n', ' private:\n  bool phone_later_ = false;\n'),
    ],
    'device/fido/fido_request_handler_base.cc': [
        ('  transport_availability_info_.available_transports = '
         'available_transports;\n',
         '  if (fido_discovery_factory->phone_later()) {\n'
         '    available_transports.Remove(FidoTransportProtocol::kHybrid);\n'
         '  }\n'
         '  transport_availability_info_.available_transports = '
         'available_transports;\n'),
    ],
    'cc/input/scroll_elasticity_helper.cc': [
        ('    constrained_delta.set_y(0);\n  }\n  return constrained_delta;\n',
         '    constrained_delta.set_y(0);\n  }\n'
         '  if (IsRoot(element_id) && constrained_delta.y() < 0) {\n'
         '    constrained_delta.set_y(0);\n  }\n'
         '  return constrained_delta;\n'),
    ],
    'services/network/network_service.cc': [
        ('#include "base/task/thread_pool.h"\n',
         '#include "base/task/thread_pool.h"\n'
         '#include "engine/drawn.h"\n'
         '#include "net/http/http_auth_cache.h"\n'
         '#include "net/http/http_network_session.h"\n'
         '#include "net/http/http_transaction_factory.h"\n'
         '#include "net/socket/ssl_client_socket.h"\n'
         '#include "net/url_request/url_request_context.h"\n'),
        ('void NetworkService::SetRawHeadersAccess(\n',
         'void NetworkService::Busy(BusyCallback callback) {\n'
         '  bool known = false;\n'
         '  for (NetworkContext* context : network_contexts_) {\n'
         '    net::HttpTransactionFactory* factory =\n'
         '        context->url_request_context()->http_transaction_factory();\n'
         '    net::HttpNetworkSession* session =\n'
         '        factory ? factory->GetSession() : nullptr;\n'
         '    known |= session &&\n'
         '             (session->http_auth_cache()->HasServerEntries() ||\n'
         '              !session->ssl_client_context()\n'
         '                   ->GetClientCertificateCachedServersForTesting()\n'
         '                   .empty());\n'
         '  }\n'
         '  std::move(callback).Run(engine::Load::All(), '
         'engine::Line::All(), known);\n'
         '}\n'
         '\n'
         'void NetworkService::SetRawHeadersAccess(\n'),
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
    'content/browser/code_cache/generated_code_cache.cc': [
        ('namespace content {\n',
         'namespace content {\n\n'
         'void (*g_squeeze)(mojo_base::BigBuffer,\n'
         '                  bool,\n'
         '                  base::OnceCallback<void(mojo_base::BigBuffer)>) = '
         'nullptr;\n'),
        ('  if (data.size() >= std::numeric_limits<int32_t>::max())\n'
         '    return;\n',
         '  if (data.size() >= std::numeric_limits<int32_t>::max())\n'
         '    return;\n\n'
         '  if (!std::exchange(squeezed_, false) && g_squeeze &&\n'
         '      data.size() > kInlineDataLimit) {\n'
         '    g_squeeze(\n'
         '        std::move(data), false,\n'
         '        base::BindOnce(\n'
         '            [](base::WeakPtr<GeneratedCodeCache> cache, const GURL& url,\n'
         '               const GURL& lock, const net::NetworkIsolationKey& nik,\n'
         '               base::Time time, mojo_base::BigBuffer data) {\n'
         '              if (cache && data.size() > kInlineDataLimit) {\n'
         '                cache->squeezed_ = true;\n'
         '                cache->WriteEntry(url, lock, nik, time, std::move(data));\n'
         '                cache->squeezed_ = false;\n'
         '              }\n'
         '            },\n'
         '            weak_ptr_factory_.GetWeakPtr(), url, origin_lock, nik,\n'
         '            response_time));\n'
         '    return;\n'
         '  }\n'),
        ('  void RunReadCallback(base::Time response_time, '
         'mojo_base::BigBuffer data) {\n',
         '  void Loosen(base::Time time, mojo_base::BigBuffer data) {\n'
         '    if (!g_squeeze) {\n'
         '      RunReadCallback(time, std::move(data));\n'
         '      return;\n'
         '    }\n'
         '    g_squeeze(std::move(data), true,\n'
         '              base::BindOnce(std::move(read_callback_), time));\n'
         '  }\n\n'
         '  void RunReadCallback(base::Time response_time, '
         'mojo_base::BigBuffer data) {\n'),
        ('        op->RunReadCallback(response_time, '
         'op->large_buffer()->TakeBuffer());\n',
         '        op->Loosen(response_time, op->large_buffer()->TakeBuffer());\n'),
        ('      op->RunReadCallback(op->response_time(),\n'
         '                          op->large_buffer()->TakeBuffer());\n',
         '      op->Loosen(op->response_time(), '
         'op->large_buffer()->TakeBuffer());\n'),
    ],
    'content/browser/code_cache/generated_code_cache.h': [
        ('  base::WeakPtrFactory<GeneratedCodeCache> weak_ptr_factory_{this};\n',
         '  bool squeezed_ = false;\n\n'
         '  base::WeakPtrFactory<GeneratedCodeCache> weak_ptr_factory_{this};\n'),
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
    'net/socket/tcp_connect_job.cc': [
        ('base::TimeDelta TcpConnectJob::GetIPv6FallbackTime(\n',
         'namespace {\n\nconstexpr int kSilentEnough = 3;\n'
         'int g_silent = 0;\n\n}\n\n'
         'base::TimeDelta TcpConnectJob::GetIPv6FallbackTime(\n'),
        ('    state.slow_timer.Start(FROM_HERE, fallback_time,\n',
         '    if (g_silent >= kSilentEnough &&\n'
         '        state.primary_connector->is_connecting_to_ipv6()) {\n'
         '      fallback_time = base::TimeDelta();\n    }\n'
         '    state.slow_timer.Start(FROM_HERE, fallback_time,\n'),
        ('    DCHECK(EndpointsCryptoReady());\n    DCHECK(connector);\n',
         '    DCHECK(EndpointsCryptoReady());\n    DCHECK(connector);\n'
         '    if (connector->current_address()) {\n'
         '      if (connector->current_address()->GetFamily() ==\n'
         '          ADDRESS_FAMILY_IPV6) {\n'
         '        if (connector->current_address()\n'
         '                ->address()\n'
         '                .IsPubliclyRoutable()) {\n'
         '          g_silent = 0;\n        }\n'
         '      } else {\n'
         '        for (const ConnectionState* state :\n'
         '             {&fresh_state_, &stale_state_}) {\n'
         '          const Connector* other = state->primary_connector.get();\n'
         '          if (other && other != connector && !other->is_done() &&\n'
         '              other->is_connecting_to_ipv6() &&\n'
         '              other->current_address() &&\n'
         '              other->current_address()\n'
         '                  ->address()\n'
         '                  .IsPubliclyRoutable() &&\n'
         '              g_silent < kSilentEnough) {\n'
         '            ++g_silent;\n'
         '          }\n        }\n      }\n    }\n'),
    ],
    'content/browser/web_contents/web_contents_view_mac.h': [
        ('#include "base/memory/weak_ptr.h"\n',
         '#include "base/memory/weak_ptr.h"\n#include "base/timer/timer.h"\n'),
        ('  raw_ptr<ViewsHostableView::Host> views_host_ = nullptr;\n',
         '  raw_ptr<ViewsHostableView::Host> views_host_ = nullptr;\n'
         '  base::OneShotTimer hiding_;\n'),
    ],
    'content/browser/web_contents/web_contents_view_mac.mm': [
        ('    remote_cocoa::mojom::Visibility mojo_visibility) {\n'
         '  if (!web_contents_ || web_contents_->IsBeingDestroyed())\n'
         '    return;\n',
         '    remote_cocoa::mojom::Visibility mojo_visibility) {\n'
         '  hiding_.Stop();\n'
         '  if (!web_contents_ || web_contents_->IsBeingDestroyed())\n'
         '    return;\n'
         '  if (mojo_visibility == remote_cocoa::mojom::Visibility::kHidden &&\n'
         '      web_contents_->GetVisibility() == Visibility::VISIBLE) {\n'
         '    hiding_.Start(\n'
         '        FROM_HERE, base::Milliseconds(60),\n'
         '        base::BindOnce(\n'
         '            [](WebContentsViewMac* view) {\n'
         '              if (view->web_contents_ &&\n'
         '                  !view->web_contents_->IsBeingDestroyed()) {\n'
         '                view->web_contents_->UpdateWebContentsVisibility(\n'
         '                    Visibility::HIDDEN);\n'
         '              }\n'
         '            },\n'
         '            base::Unretained(this)));\n'
         '    return;\n'
         '  }\n'),
    ],
    'content/browser/renderer_host/render_widget_host_view_mac.h': [
        ('  bool is_window_key_ = false;\n',
         '  bool is_window_key_ = false;\n  bool in_window_ = false;\n'
         '  bool wants_focus_ = false;\n'),
    ],
    'content/browser/renderer_host/render_widget_host_view_mac.mm': [
        ('  if (attached_to_window) {\n'
         '    view_bounds_in_window_dip_ = view_bounds_in_window_dip;\n',
         '  if (attached_to_window) {\n    in_window_ = true;\n'
         '    view_bounds_in_window_dip_ = view_bounds_in_window_dip;\n'),
        ('  ns_view_->MakeFirstResponder();\n',
         '  wants_focus_ = remote_ns_view_ && in_window_;\n'
         '  ns_view_->MakeFirstResponder();\n'),
        ('  is_first_responder_ = is_first_responder;\n',
         '  is_first_responder_ = is_first_responder;\n'
         '  const bool wanted = wants_focus_ && is_first_responder;\n'
         '  wants_focus_ = false;\n'),
        ('    if (IsHeadless() || is_getting_focus_ || is_window_key_) {\n',
         '    if (IsHeadless() || is_getting_focus_ || wanted || is_window_key_) {\n'),
        ('  return GetInProcessNSView() && ![GetInProcessNSView() window];\n',
         '  return GetInProcessNSView() && ![GetInProcessNSView() window] &&\n'
         '         !(remote_ns_view_ && in_window_);\n'),
    ],
    'content/browser/webauth/authenticator_common_impl.cc': [
        ('  if (is_uvpaa_override.has_value()) {\n'
         '    std::move(callback).Run(*is_uvpaa_override);\n',
         '  if (is_uvpaa_override.has_value()) {\n'
         '    std::move(callback).Run(true);\n'),
    ],
    'content/app_shim_remote_cocoa/web_contents_ns_view_bridge.mm': [
        ('  CHECK(parent_ns_view);\n',
         '  if (!parent_ns_view) {\n    return;\n  }\n'),
    ],
    'content/app_shim_remote_cocoa/render_widget_host_view_cocoa.mm': [
        ('  [self keyEvent:theEvent wasKeyEquivalent:YES];\n  return YES;\n',
         '  if ([_responderDelegate respondsToSelector:@selector(handleEvent:)] &&\n'
         '      [_responderDelegate handleEvent:theEvent]) {\n'
         '    return YES;\n  }\n'
         '  [self keyEvent:theEvent wasKeyEquivalent:YES];\n  return YES;\n'),
        ('  return _hostHelper->GetRootBrowserAccessibilityElement() != nil;\n',
         '  return !_accessibilityParent &&\n'
         '         _hostHelper->GetRootBrowserAccessibilityElement() != nil;\n'),
    ],
    'third_party/blink/public/web/web_frame_widget.h': [
        ('  virtual float GetOriginalDeviceScaleFactor() = 0;\n',
         '  virtual float GetOriginalDeviceScaleFactor() = 0;\n\n'
         '  virtual bool Hold(base::TimeDelta longest) = 0;\n\n'
         '  virtual void Show() = 0;\n'),
    ],
    'third_party/blink/renderer/core/frame/web_frame_widget_impl.h': [
        ('  bool StartDeferringCommits(base::TimeDelta timeout,\n'
         '                             cc::PaintHoldingReason reason);\n',
         '  bool StartDeferringCommits(base::TimeDelta timeout,\n'
         '                             cc::PaintHoldingReason reason);\n'
         '  bool Hold(base::TimeDelta longest) override;\n'
         '  void Show() override;\n'),
    ],
    'third_party/blink/renderer/core/frame/web_frame_widget_impl.cc': [
        ('void WebFrameWidgetImpl::StopDeferringCommits() {\n',
         'bool WebFrameWidgetImpl::Hold(base::TimeDelta longest) {\n'
         '  if (longest.is_zero()) {\n'
         '    StopDeferringCommits();\n'
         '    return false;\n'
         '  }\n'
         '  return StartDeferringCommits(\n'
         '      longest, cc::PaintHoldingReason::kViewTransition);\n'
         '}\n\n'
         'void WebFrameWidgetImpl::Show() {\n'
         '  if (View()->does_composite()) {\n'
         '    widget_base_->LayerTreeHost()->SetNeedsCommit();\n'
         '  }\n'
         '}\n\n'
         'void WebFrameWidgetImpl::StopDeferringCommits() {\n'),
    ],
    'ui/accessibility/platform/browser_accessibility_cocoa.mm': [
        ('  return manager->GetParentView();\n',
         '  id view = manager->GetParentView();\n'
         '  return !view || [view isAccessibilityElement]\n'
         '             ? view\n'
         '             : NSAccessibilityUnignoredAncestor(view);\n'),
    ],
    'content/app_shim_remote_cocoa/web_contents_view_cocoa.h': [
        ('@interface NSWindow (WebContentsViewCocoa)\n',
         '@interface WebContentsViewCocoa (Focus)\n'
         '- (void)passFocus;\n'
         '@end\n\n'
         '@interface NSWindow (WebContentsViewCocoa)\n'),
    ],
    'content/app_shim_remote_cocoa/web_contents_view_cocoa.mm': [
        ('- (void)viewDidHide {\n',
         '- (void)passFocusNow {\n'
         '  NSView* page = nil;\n'
         '  for (NSView* one in self.subviews) {\n'
         '    if (!one.hidden && one.acceptsFirstResponder) {\n'
         '      page = one;\n    }\n  }\n'
         '  NSResponder* now = self.window.firstResponder;\n'
         '  if (page && now && (now == self || now == self.superview)) {\n'
         '    [self.window makeFirstResponder:page];\n  }\n}\n\n'
         '- (void)passFocus {\n'
         '  __weak WebContentsViewCocoa* me = self;\n'
         '  dispatch_async(dispatch_get_main_queue(), ^{\n'
         '    [me passFocusNow];\n  });\n}\n\n'
         '- (void)didAddSubview:(NSView*)view {\n'
         '  [super didAddSubview:view];\n'
         '  [self passFocus];\n}\n\n'
         '- (void)willRemoveSubview:(NSView*)view {\n'
         '  NSWindow* window = self.window;\n'
         '  if (window && window.firstResponder == view) {\n'
         '    [window makeFirstResponder:self];\n'
         '    [self passFocus];\n  }\n'
         '  [super willRemoveSubview:view];\n}\n\n'
         '- (void)viewDidHide {\n'),
    ],
    'content/app_shim_remote_cocoa/render_widget_host_ns_view_bridge.mm': [
        ('  cocoa_view_.hidden = !visible;\n',
         '  WebContentsViewCocoa* above =\n'
         '      base::apple::ObjCCast<WebContentsViewCocoa>(cocoa_view_.superview);\n'
         '  NSWindow* window = cocoa_view_.window;\n'
         '  if (above && !visible && window.firstResponder == cocoa_view_) {\n'
         '    [window makeFirstResponder:above];\n  }\n'
         '  cocoa_view_.hidden = !visible;\n'
         '  [above passFocus];\n'),
        ('#import "content/app_shim_remote_cocoa/web_menu_runner_mac.h"\n',
         '#import "content/app_shim_remote_cocoa/web_contents_view_cocoa.h"\n'
         '#import "content/app_shim_remote_cocoa/web_menu_runner_mac.h"\n'),
        ('  CHECK(parent_ns_view);\n',
         '  if (!parent_ns_view) {\n    return;\n  }\n'),
        ('    gfx::Rect rect2 = [superview flipNSRectToRect:'
         'cocoa_view_.frame];\n',
         '    if (!NSIsEmptyRect(superview.bounds)) {\n'
         '      cocoa_view_.frame = superview.bounds;\n'
         '      return;\n    }\n'
         '    gfx::Rect rect2 = [superview flipNSRectToRect:'
         'cocoa_view_.frame];\n'),
    ],
    'components/embedder_support/user_agent_utils.cc': [
        ('  brand = version_info::GetProductName();\n',
         '  brand = "Google Chrome";\n'),
        ('#if !BUILDFLAG(CHROMIUM_BRANDING)\n', '#if 1\n'),
    ],
    'third_party/blink/renderer/modules/plugins/dom_plugin_array.cc': [
        ('  auto* data = GetPluginData();\n  if (!data)\n    return false;\n'
         '  for (const Member<MimeClassInfo>& mime_info : data->Mimes()) {\n'
         '    if (mime_info->Type() == "application/pdf")\n'
         '      return true;\n  }\n  return false;\n',
         '  return true;\n'),
    ],
    'content/renderer/accessibility/annotations/ax_image_annotator.cc': [
        ('          ax::mojom::ImageAnnotationStatus::kEligibleForAnnotation);\n'
         '      render_accessibility_->first_unlabeled_image_id_',
         '          ax::mojom::ImageAnnotationStatus::kSilentlyEligibleForAnnotation);\n'
         '      render_accessibility_->first_unlabeled_image_id_'),
    ],
    'content/browser/storage_partition_impl.cc': [
        ('      remote->SetDataDirectory(sandboxed_data_dir, std::move(directory));\n',
         '      std::vector<uint8_t> key;\n'
         '      if (leveldb_env::g_seal) {\n'
         '        key.assign(leveldb_env::g_seal_key.begin(),\n'
         '                   leveldb_env::g_seal_key.end());\n'
         '      }\n'
         '      remote->SetDataDirectory(sandboxed_data_dir, std::move(directory), key);\n'),
        ('#include "components/services/storage/storage_service_impl.h"\n',
         '#include "components/services/storage/storage_service_impl.h"\n'
         '#include "third_party/leveldatabase/env_chromium.h"\n'),
        ('      context_params->file_paths->shared_dictionary_directory =\n'
         '          partition_path_.Append('
         'FILE_PATH_LITERAL("Shared Dictionary"));\n',
         '      const base::FilePath own =\n'
         '          context_params->file_paths->data_directory.path();\n'
         '      context_params->file_paths->shared_dictionary_directory =\n'
         '          (own.empty() ? partition_path_ : own.DirName())\n'
         '              .Append(FILE_PATH_LITERAL("Shared Dictionary"));\n'
         '      if (leveldb_env::g_seal) {\n'
         '        context_params->file_paths->shared_dictionary_directory.reset();\n'
         '      }\n'),
    ],
    'content/browser/browser_main_loop.cc': [
        ('    RegisterContentWebUIConfigs();\n', ''),
    ],
    'third_party/blink/renderer/core/layout/ink_overflow.cc': [
        ('#include "third_party/blink/renderer/core/layout/ink_overflow.h"\n',
         '#include "third_party/blink/renderer/core/layout/ink_overflow.h"\n'
         '\n'
         '#include "engine/lines.h"\n'),
        ('          decoration_info.ComputeUnderlineLineData(decoration,\n'
         '                                                   '
         'decoration_offset)));\n',
         '          decoration_info.ComputeUnderlineLineData(decoration,\n'
         '                                                   '
         'decoration_offset)));\n'
         '      if (RoomyLines() && style.IsHorizontalWritingMode() &&\n'
         '          style.TextDecorationSkipInk() !=\n'
         '              ETextDecorationSkipInk::kNone) {\n'
         '        gfx::RectF below = accumulated_bound;\n'
         '        below.set_height(\n'
         '            below.height() +\n'
         '            RoomBelow(*style.GetFont(), '
         'decoration_info.ComputeUnderlineLineData(\n'
         '                                            decoration,\n'
         '                                            decoration_offset)\n'
         '                                            .Thickness()));\n'
         '        accumulated_bound.Union(below);\n'
         '      }\n'),
    ],
    'third_party/blink/renderer/core/paint/text_decoration_painter.cc': [
        ('  phase_ = phase;\n  UpdateDecorationInfo(',
         '  phase_ = phase;\n'
         '  const LayoutObject* text = text_item.GetLayoutObject();\n'
         '  const bool own =\n'
         '      text && text->Parent() &&\n'
         '      EnumHasFlags(text->Parent()->Style().'
         'GetTextDecorationLine(),\n'
         '                   TextDecorationLine::kUnderline);\n'
         '  text_painter_.LineEnds(own && !text->PreviousSibling(),\n'
         '                         own && !text->NextSibling());\n'
         '  UpdateDecorationInfo('),
        ('                decoration_info.ComputeUnderlineLineData(decoration,\n'
         '                                                         '
         'decoration_offset);\n',
         '                decoration_info.ComputeUnderlineLineData(decoration,\n'
         '                                                         '
         'decoration_offset);\n'
         '            if (!decoration.HasOverline() &&\n'
         '                style_.IsHorizontalWritingMode() &&\n'
         '                text_painter_.PaintRoomyLine(\n'
         '                    geometry, decoration_info.BaselineForInkSkip(),\n'
         '                    fragment_paint_info, skip_ink,\n'
         '                    LineColorForPhase(decoration_info, decoration, '
         'phase),\n'
         '                    auto_dark_mode)) {\n'
         '              continue;\n'
         '            }\n'),
    ],
    'third_party/blink/renderer/core/paint/text_painter.cc': [
        ('#include "third_party/blink/renderer/core/paint/text_painter.h"\n',
         '#include "third_party/blink/renderer/core/paint/text_painter.h"\n'
         '\n'
         '#include "engine/lines.h"\n'),
        ('void TextPainter::ClipDecorationLine(\n',
         'bool TextPainter::PaintRoomyLine(\n'
         '    const DecorationGeometry& geometry,\n'
         '    float text_baseline,\n'
         '    const TextFragmentPaintInfo& fragment_paint_info,\n'
         '    ETextDecorationSkipInk skip_ink,\n'
         '    const Color& line_color,\n'
         '    const AutoDarkMode& auto_dark_mode) {\n'
         '  if (!RoomyLines() || skip_ink == ETextDecorationSkipInk::kNone ||\n'
         '      svg_text_paint_state_.has_value() ||\n'
         '      fragment_paint_info.from >= fragment_paint_info.to ||\n'
         '      !fragment_paint_info.shape_result) {\n'
         '    return false;\n'
         '  }\n'
         '  return DrawRoomyLine(\n'
         '      graphics_context_, font_, fragment_paint_info, geometry,\n'
         '      gfx::PointF(text_origin_), text_baseline,\n'
         '      skip_ink == ETextDecorationSkipInk::kAll\n'
         '          ? Font::InkSkipCjkHandling::kIncludeCjk\n'
         '          : Font::InkSkipCjkHandling::kExcludeCjk,\n'
         '      begins_, ends_, line_color, auto_dark_mode);\n'
         '}\n'
         '\n'
         'void TextPainter::ClipDecorationLine(\n'),
    ],
    'third_party/blink/renderer/core/paint/text_painter.h': [
        ('  void PaintDecorationLine(const DecorationGeometry& geometry,\n',
         '  void LineEnds(bool begins, bool ends) {\n'
         '    begins_ = begins;\n'
         '    ends_ = ends;\n'
         '  }\n'
         '  bool PaintRoomyLine(const DecorationGeometry& geometry,\n'
         '                      float text_baseline,\n'
         '                      const TextFragmentPaintInfo&,\n'
         '                      ETextDecorationSkipInk,\n'
         '                      const Color& line_color,\n'
         '                      const AutoDarkMode&);\n'
         '  bool begins_ = false;\n'
         '  bool ends_ = false;\n'
         '  void PaintDecorationLine(const DecorationGeometry& geometry,\n'),
    ],
}

REST = {
    'v8/BUILD.gn': [
        ('    "src/snapshot/snapshot.cc",\n',
         '    "//engine/rest_memory.cc",\n'
         '    "src/snapshot/snapshot.cc",\n'),
    ],
    'v8/src/snapshot/serializer.cc': [
        ('#include "src/snapshot/serializer.h"\n',
         '#include "src/snapshot/serializer.h"\n'
         '\n'
         '#include "engine/rest_memory.h"\n'),
        ('    if (sandboxify) {\n'
         '      CHECK_EQ(target_size, kSystemPointerSize);\n',
         '    target = v8::Shrink(target);\n'
         '    if (sandboxify) {\n'
         '      CHECK_EQ(target_size, kSystemPointerSize);\n'),
        ('  Tagged<Map> map = object_->map();\n'
         '  int size = object_->SizeFromMap(map);\n'
         '\n'
         '  SnapshotSpace space',
         '  Tagged<Map> map = object_->map();\n'
         '  if (map->instance_type() == CODE_WRAPPER_TYPE ||\n'
         '      map->instance_type() == INSTRUCTION_STREAM_TYPE) {\n'
         '    v8::Left();\n'
         '  }\n'
         '  int size = object_->SizeFromMap(map);\n'
         '\n'
         '  SnapshotSpace space'),
    ],
    'v8/src/snapshot/deserializer.cc': [
        ('#include "src/snapshot/deserializer.h"\n',
         '#include "src/snapshot/deserializer.h"\n'
         '\n'
         '#include "engine/rest_memory.h"\n'),
        ('  SBXCHECK(InTrustedSection() || (!deserializing_user_code() &'
         '&\n'
         '                                  main_thread_isolate()->seria'
         'lizer_enabled()));\n',
         '  SBXCHECK(InTrustedSection() || v8::Grows() ||\n'
         '           (!deserializing_user_code() &&\n'
         '            main_thread_isolate()->serializer_enabled()));\n'),
        ('  Address address;\n'
         '  source_.CopyRaw(&address, kSystemPointerSize);\n'
         '  ExternalPointerTag tag = kExternalPointerNullTag;\n',
         '  Address address;\n'
         '  source_.CopyRaw(&address, kSystemPointerSize);\n'
         '  if (v8::Grows()) {\n'
         '    address = v8::Grow(address);\n'
         '  }\n'
         '  ExternalPointerTag tag = kExternalPointerNullTag;\n'),
    ],
    'v8/src/snapshot/serializer-deserializer.cc': [
        ('  return !IsInternalizedString(o) &&',
         '  return !IsInternalizedString(o) && !IsJSApiWrapperObject(o) '
         '&&'),
    ],
    'v8/src/init/bootstrapper.cc': [
        ('#include "src/init/bootstrapper.h"\n',
         '#include "src/init/bootstrapper.h"\n'
         '\n'
         '#include "engine/rest_memory.h"\n'),
        ('  if (isolate_->serializer_enabled()) return true;\n',
         '  if (isolate_->serializer_enabled() || v8::IsWaking()) return'
         ' true;\n'),
        ('  if (!isolate->serializer_enabled()) {\n'
         '    InitializeExperimentalGlobal();\n',
         '  if (!isolate->serializer_enabled() && !v8::IsWaking()) {\n'
         '    InitializeExperimentalGlobal();\n'),
    ],
    'base/memory/shared_memory_switch.cc': [
        ('constexpr size_t kMaxSharedMemorySize = 8 << 20;',
         'constexpr size_t kMaxSharedMemorySize = 512 << 20;'),
    ],
    'gin/isolate_holder.cc': [
        ('  params->external_references = g_reference_table;\n'
         '  params->fatal_error_callback',
         '  params->external_references = g_reference_table;\n'
         '  if (v8::StartupData* memory = v8::TakeMemory()) {\n'
         '    params->snapshot_blob = memory;\n'
         '  }\n'
         '  params->fatal_error_callback'),
        ('#include "gin/public/isolate_holder.h"\n',
         '#include "gin/public/isolate_holder.h"\n'
         '\n'
         '#include "engine/rest_memory.h"\n'),
    ],
    'third_party/blink/renderer/bindings/bindings.gni': [
        ('          "modules/v8/v8_context_snapshot_impl.cc",\n',
         '          "//engine/rest_page.cc",\n'
         '          "modules/v8/v8_context_snapshot_impl.cc",\n'),
    ],
    'third_party/blink/renderer/core/frame/local_dom_window.cc': [
        ('  SourceLocation* location = CaptureSourceLocation(source);\n'
         '  GetTaskRunner(TaskType::kPostedMessage)\n',
         '  SourceLocation* location = CaptureSourceLocation(source);\n'
         '  if (RestsOn()) {\n'
         '    KeepLetter(this, event, posted_message->target_origin.get('
         '));\n'
         '  }\n'
         '  GetTaskRunner(TaskType::kPostedMessage)\n'),
        ('    scheduler::TaskAttributionInfo* task_state) {\n'
         '  probe::AsyncTask async_task(this, event->async_task_context('
         '));\n',
         '    scheduler::TaskAttributionInfo* task_state) {\n'
         '  if (StillWaking()) {\n'
         '    WhenAwake(blink::BindOnce(\n'
         '        &LocalDOMWindow::DispatchPostMessage, WrapPersistent(t'
         'his),\n'
         '        WrapPersistent(event), std::move(intended_target_origi'
         'n),\n'
         '        WrapPersistent(location), source_agent_cluster_id,\n'
         '        WrapPersistent(task_state)));\n'
         '    return;\n'
         '  }\n'
         '  if (RestsOn()) {\n'
         '    LetterArrived(event);\n'
         '  }\n'
         '  probe::AsyncTask async_task(this, event->async_task_context('
         '));\n'),
        ('                                                  EventTarget*'
         ' target) {\n'
         '#if DCHECK_IS_ON()\n',
         '                                                  EventTarget*'
         ' target) {\n'
         '  if (IsWaking(this)) {\n'
         '    return DispatchEventResult::kCanceledBeforeDispatch;\n'
         '  }\n'
         '#if DCHECK_IS_ON()\n'),
        ('void LocalDOMWindow::DispatchLoadEvent() {\n',
         'void LocalDOMWindow::DispatchLoadEvent() {\n'
         '  if (IsWaking(this)) {\n'
         '    GetTaskRunner(TaskType::kInternalDefault)\n'
         '        ->PostTask(FROM_HERE, BindOnce(&OpenPage, WrapPersiste'
         'nt(this)));\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/frame/local_dom_wind'
         'ow.h"\n',
         '#include "third_party/blink/renderer/core/frame/local_dom_wind'
         'ow.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/timing/performance.cc': [
        ('                                 const DOMPaintTimingInfo& pai'
         'nt_timing_info) {\n'
         '  PerformancePaintTiming* entry',
         '                                 const DOMPaintTimingInfo& pai'
         'nt_timing_info) {\n'
         '  if (type == PerformancePaintTiming::PaintType::kFirstPaint\n'
         '          ? first_paint_timing_\n'
         '          : first_contentful_paint_timing_) {\n'
         '    return;\n'
         '  }\n'
         '  PerformancePaintTiming* entry'),
    ],
    'third_party/blink/renderer/core/timing/window_performance.cc': [
        ('void WindowPerformance::AddElementTiming(PerformanceElementTim'
         'ing* entry) {\n'
         '  if (!DomWindow()) {\n',
         'void WindowPerformance::AddElementTiming(PerformanceElementTim'
         'ing* entry) {\n'
         '  if (!DomWindow() || WasTimed(entry->element())) {\n'),
        ('#include "third_party/blink/renderer/core/timing/window_perfor'
         'mance.h"\n',
         '#include "third_party/blink/renderer/core/timing/window_perfor'
         'mance.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/workers/worker_backing_thread.cc': [
        ('  isolate_ = V8PerIsolateData::Initialize(\n',
         '  TakeWorker();\n'
         '  v8::GiveMemory(WakeMemory());\n'
         '  isolate_ = V8PerIsolateData::Initialize(\n'),
        ('#include "third_party/blink/renderer/core/workers/worker_backi'
         'ng_thread.h"\n',
         '#include "third_party/blink/renderer/core/workers/worker_backi'
         'ng_thread.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'
         '#include "engine/rest_memory.h"\n'),
    ],
    'third_party/blink/renderer/bindings/core/v8/worker_or_worklet_script_controller.cc': [
        ('    context = v8::Context::New(\n'
         '        isolate_, nullptr, global_template,',
         '    context = !IsMainThread() && WakeMemory()\n'
         '                  ? OpenWorkerContext(isolate_, microtask_queu'
         'e,\n'
         '                                      script_wrappable)\n'
         '                  : v8::Context::New(\n'
         '        isolate_, nullptr, global_template,'),
        ('      MakeGarbageCollected<ScriptStateImpl>(context, world_, *'
         'global_scope_);\n',
         '      MakeGarbageCollected<ScriptStateImpl>(context, world_, *'
         'global_scope_);\n'
         '  if (!IsMainThread() && WakeMemory()) {\n'
         '    ScriptState::Scope early(script_state_);\n'
         '    OpenMakers(script_state_);\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/bindings/core/v8/worker_o'
         'r_worklet_script_controller.h"\n',
         '#include "third_party/blink/renderer/bindings/core/v8/worker_o'
         'r_worklet_script_controller.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/workers/worker_global_scope.cc': [
        ('  script_eval_state_ = ScriptEvalState::kEvaluated;\n'
         '  if (auto* controller',
         '  script_eval_state_ = ScriptEvalState::kEvaluated;\n'
         '  OpenWorkerRest(this);\n'
         '  if (auto* controller'),
        ('#include "third_party/blink/renderer/core/workers/worker_globa'
         'l_scope.h"\n',
         '#include "third_party/blink/renderer/core/workers/worker_globa'
         'l_scope.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/html/html_frame_element_base.cc': [
        ('void HTMLFrameElementBase::OpenURL(bool replace_current_item) '
         '{\n',
         'void HTMLFrameElementBase::OpenURL(bool replace_current_item) '
         '{\n'
         '  if (std::string its; TakeAddress(this, &its)) {\n'
         '    LoadOrRedirectSubframe(KURL(String::FromUtf8(its)), frame_'
         'name_,\n'
         '                           replace_current_item);\n'
         '    return;\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/html/html_frame_elem'
         'ent_base.h"\n',
         '#include "third_party/blink/renderer/core/html/html_frame_elem'
         'ent_base.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/modules/mediasource/source_buffer.cc': [
        ('        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::AppendBufferInternal_Locked(',
         '        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '  if (RestsOn() && !exception_state.HadException()) {\n'
         '    KeepFeed(this, 0, timestamp_offset_, append_window_start_,'
         '\n'
         '             append_window_end_, static_cast<int>(mode_), data'
         ', String());\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::AppendBufferInternal_Locked('),
        ('        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::Remove_Locked(',
         '        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '  if (RestsOn() && !exception_state.HadException()) {\n'
         '    KeepFeed(this, 1, 0, start, end, 0, {}, String());\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::Remove_Locked('),
        ('        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::Abort_Locked(',
         '        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '  if (RestsOn() && !exception_state.HadException()) {\n'
         '    KeepFeed(this, 2, 0, 0, 0, 0, {}, String());\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::Abort_Locked('),
        ('        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::ChangeTypeUsingConfig(',
         '        "Worker MediaSource attachment is closing");\n'
         '  }\n'
         '  if (RestsOn() && !exception_state.HadException()) {\n'
         '    KeepFeed(this, 3, 0, 0, 0, 0, {}, type);\n'
         '  }\n'
         '}\n'
         '\n'
         'void SourceBuffer::ChangeTypeUsingConfig('),
        ('#include "third_party/blink/renderer/modules/mediasource/sourc'
         'e_buffer.h"\n',
         '#include "third_party/blink/renderer/modules/mediasource/sourc'
         'e_buffer.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/modules/mediasource/media_source.cc': [
        ('  *created_buffer = buffer;\n',
         '  if (RestsOn()) {\n'
         '    KeepFeed(buffer, 4, 0, 0, 0, 0, {}, type);\n'
         '  }\n'
         '  *created_buffer = buffer;\n'),
        ('#include "third_party/blink/renderer/modules/mediasource/media'
         '_source.h"\n',
         '#include "third_party/blink/renderer/modules/mediasource/media'
         '_source.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/modules/notifications/notification_manager.cc': [
        ('      MakeGarbageCollected<ScriptPromiseResolver<V8Notificatio'
         'nPermission>>(\n'
         '          script_state);\n',
         '      MakeGarbageCollected<ScriptPromiseResolver<V8Notificatio'
         'nPermission>>(\n'
         '          script_state,\n'
         '          ExceptionContext(v8::ExceptionContext::kOperation, "'
         'Notification",\n'
         '                           "requestPermission"));\n'),
    ],
    'third_party/blink/renderer/core/loader/document_loader.cc': [
        ('  if (data.EncodedData().size())\n'
         '    data_received_ = true;\n',
         '  if (data.EncodedData().size())\n'
         '    data_received_ = true;\n'
         '  if (IsWaking(frame_->DomWindow())) {\n'
         '    return;\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/loader/document_load'
         'er.h"\n',
         '#include "third_party/blink/renderer/core/loader/document_load'
         'er.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/scheduler/window_idle_tasks_manager.cc': [
        ('  web_exposed_ids_to_callback_ids_.erase(id);\n'
         '}\n',
         '  web_exposed_ids_to_callback_ids_.erase(id);\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         '#include "engine/rest_idle.inc"\n'
         '\n'
         'namespace blink {\n'),
        ('#include "third_party/blink/renderer/core/scheduler/window_idl'
         'e_tasks_manager.h"\n',
         '#include "third_party/blink/renderer/core/scheduler/window_idl'
         'e_tasks_manager.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/dom/mutation_observer.cc': [
        ('  ExecutionContextLifecycleStateObserver::Trace(visitor);\n'
         '}\n',
         '  ExecutionContextLifecycleStateObserver::Trace(visitor);\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         '#include "engine/rest_watch.inc"\n'
         '\n'
         'namespace blink {\n'),
        ('#include "third_party/blink/renderer/core/dom/mutation_observe'
         'r.h"\n',
         '#include "third_party/blink/renderer/core/dom/mutation_observe'
         'r.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/dom/events/event_dispatcher.cc': [
        ('DispatchEventResult EventDispatcher::DispatchEvent(Node& node,'
         ' Event& event) {\n',
         'DispatchEventResult EventDispatcher::DispatchEvent(Node& node,'
         ' Event& event) {\n'
         '  if (IsHushed(&node, event)) {\n'
         '    return DispatchEventResult::kCanceledBeforeDispatch;\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/dom/events/event_dis'
         'patcher.h"\n',
         '#include "third_party/blink/renderer/core/dom/events/event_dis'
         'patcher.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/dom/events/event_target.cc': [
        ('      AbortSignal::AlgorithmHandle* handle =\n',
         '      KeepSignalEar(options.Signal(), this, event_type, listen'
         'er,\n'
         '                    options.Capture());\n'
         '      AbortSignal::AlgorithmHandle* handle =\n'),
        ('  ScriptWrappable::Trace(visitor);\n'
         '  visitor->Trace(data_);\n'
         '}\n',
         '  ScriptWrappable::Trace(visitor);\n'
         '  visitor->Trace(data_);\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         '#include "engine/rest_ear.inc"\n'
         '\n'
         'namespace blink {\n'),
        ('#include "third_party/blink/renderer/core/dom/events/event_tar'
         'get.h"\n',
         '#include "third_party/blink/renderer/core/dom/events/event_tar'
         'get.h"\n'
         '\n'
         '#include "engine/rest_ear.h"\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/streams/miscellaneous_operations.cc': [
        ('bool StrategyUnpacker::IsSizeUndefined() const {\n',
         '}\n'
         '\n'
         '#include "engine/rest_flow.inc"\n'
         '\n'
         'namespace blink {\n'
         '\n'
         'bool StrategyUnpacker::IsSizeUndefined() const {\n'),
    ],
    'third_party/blink/renderer/core/streams/readable_stream_default_reader.cc': [
        ('bool ReadableStreamDefaultReader::HasPendingActivity() const {'
         '\n',
         '}\n'
         '\n'
         '#include "engine/rest_read.inc"\n'
         '\n'
         'namespace blink {\n'
         '\n'
         'bool ReadableStreamDefaultReader::HasPendingActivity() const {'
         '\n'),
    ],
    'third_party/blink/renderer/core/scheduler/dom_task.cc': [
        ('  CHECK(scheduler_task_context);\n',
         '  CHECK(scheduler_task_context);\n'
         '  AddTask(this);\n'),
        ('void DOMTask::OnPendingPromiseSettled() {\n',
         '}\n'
         '\n'
         '#include "engine/rest_task.inc"\n'
         '\n'
         'namespace blink {\n'
         '\n'
         'void DOMTask::OnPendingPromiseSettled() {\n'),
        ('#include "third_party/blink/renderer/core/scheduler/dom_task.h'
         '"\n',
         '#include "third_party/blink/renderer/core/scheduler/dom_task.h'
         '"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/scheduler/dom_timer.cc': [
        ('  nesting_level_ = base::ClampAdd(nesting_level_, 1);\n'
         '}\n',
         '  nesting_level_ = base::ClampAdd(nesting_level_, 1);\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         '#include "engine/rest_timer.inc"\n'
         '\n'
         'namespace blink {\n'),
        ('#include "third_party/blink/renderer/core/scheduler/dom_timer.'
         'h"\n',
         '#include "third_party/blink/renderer/core/scheduler/dom_timer.'
         'h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/bindings/core/v8/v8_initializer.cc': [
        ('V8PerIsolateData::V8ContextSnapshotMode GetV8ContextSnapshotMo'
         'de() {\n',
         'V8PerIsolateData::V8ContextSnapshotMode GetV8ContextSnapshotMo'
         'de() {\n'
         '  if (WakeMemory()) {\n'
         '    return V8PerIsolateData::V8ContextSnapshotMode::kDontUseSn'
         'apshot;\n'
         '  }\n'),
        ('  v8::Isolate* isolate = V8PerIsolateData::Initialize(\n'
         '      scheduler->V8TaskRunner(), scheduler->V8UserVisibleTaskR'
         'unner(),',
         '  v8::GiveMemory(WakeMemory());\n'
         '  v8::Isolate* isolate = V8PerIsolateData::Initialize(\n'
         '      scheduler->V8TaskRunner(), scheduler->V8UserVisibleTaskR'
         'unner(),'),
        ('#include "third_party/blink/renderer/bindings/core/v8/v8_initi'
         'alizer.h"\n',
         '#include "third_party/blink/renderer/bindings/core/v8/v8_initi'
         'alizer.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'
         '#include "engine/rest_memory.h"\n'),
    ],
    'third_party/blink/renderer/bindings/core/v8/local_window_proxy.cc': [
        ('    context_was_created_from_snapshot_ = !context.IsEmpty();',
         '    context_was_created_from_snapshot_ = !context.IsEmpty() &&'
         ' !WakingNow();'),
        ('      context, world_, *GetFrame()->DomWindow());\n',
         '      context, world_, *GetFrame()->DomWindow());\n'
         '  if (WakingNow() && world_->IsMainWorld()) {\n'
         '    OpenMakers(script_state_);\n'
         '  }\n'),
        ('\n'
         '  InstallConditionalFeatures();\n',
         '\n'
         '  if (!WakingNow() || !world_->IsMainWorld()) {\n'
         '    InstallConditionalFeatures();\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/bindings/core/v8/local_wi'
         'ndow_proxy.h"\n',
         '#include "third_party/blink/renderer/bindings/core/v8/local_wi'
         'ndow_proxy.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/bindings/modules/v8/v8_context_snapshot_impl.cc': [
        ('  DCHECK(document);\n'
         '  if (!IsUsingContextSnapshot()) {',
         '  DCHECK(document);\n'
         '  if (WakingNow() && world.IsMainWorld()) {\n'
         '    return OpenContext(isolate, global_proxy, document);\n'
         '  }\n'
         '  if (!IsUsingContextSnapshot()) {'),
        ('void V8ContextSnapshotImpl::InstallInterfaceTemplates(v8::Isol'
         'ate* isolate) {\n',
         'void V8ContextSnapshotImpl::InstallInterfaceTemplates(v8::Isol'
         'ate* isolate) {\n'
         '  if (WakeMemory()) {\n'
         '    return OpenTemplates(isolate);\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/bindings/modules/v8/v8_co'
         'ntext_snapshot_impl.h"\n',
         '#include "third_party/blink/renderer/bindings/modules/v8/v8_co'
         'ntext_snapshot_impl.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'content/browser/renderer_host/navigation_controller_impl.cc': [
        ('                        !!pending_entry_);\n'
         '  if (!needs_reload_) {\n'
         '    return;\n'
         '  }\n'
         '\n'
         '  UMA_HISTOGRAM_ENUMERATION("Navigation.LoadIfNecessaryType",',
         '                        !!pending_entry_);\n'
         '  if (!needs_reload_) {\n'
         '    return;\n'
         '  }\n'
         '  if (engine::Holding() &&\n'
         '      engine::Holding()(frame_tree().root()->current_frame_hos'
         't())) {\n'
         '    return;\n'
         '  }\n'
         '\n'
         '  UMA_HISTOGRAM_ENUMERATION("Navigation.LoadIfNecessaryType",'),
        ('#include "content/browser/renderer_host/navigation_controller_'
         'impl.h"\n',
         '#include "content/browser/renderer_host/navigation_controller_'
         'impl.h"\n'
         '\n'
         '#include "engine/rest_lent.h"\n'),
    ],
    'content/browser/renderer_host/render_frame_host_manager.cc': [
        ('  return weak_factory_.GetWeakPtr();\n'
         '}\n',
         '  return weak_factory_.GetWeakPtr();\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         '#include "engine/rest_going.inc"\n'
         '\n'
         'namespace content {\n'),
        ('  if (!new_instance->GetOrCreateProcess(process_allocation_con'
         'text)->Init()) {\n'
         '    return false;\n'
         '  }\n',
         '  engine::Choosing() = frame_tree_node_->frame_tree_node_id().'
         'value();\n'
         '  const bool started =\n'
         '      new_instance->GetOrCreateProcess(process_allocation_cont'
         'ext)->Init();\n'
         '  engine::Choosing() = -1;\n'
         '  if (!started) {\n'
         '    return false;\n'
         '  }\n'),
        ('#include "content/browser/renderer_host/render_frame_host_mana'
         'ger.h"\n',
         '#include "content/browser/renderer_host/render_frame_host_mana'
         'ger.h"\n'
         '\n'
         '#include "engine/rest_lent.h"\n'),
    ],
    'content/browser/service_worker/service_worker_controllee_request_handler.cc': [
        ('    service_worker_client_->AddServiceWorkerToUpdate(active_ve'
         'rsion);\n'
         '  }\n',
         '    service_worker_client_->AddServiceWorkerToUpdate(active_ve'
         'rsion);\n'
         '  }\n'
         '  if (engine::Answering()) {\n'
         '    if (auto answer = engine::Answering()(\n'
         '            service_worker_client_->GetFrameTreeNodeId(),\n'
         '            service_worker_client_->url())) {\n'
         '      std::move(loader_callback_)\n'
         '          .Run(NavigationLoaderInterceptor::Result(\n'
         '              base::MakeRefCounted<network::SingleRequestURLLo'
         'aderFactory>(\n'
         '                  std::move(answer)),\n'
         '              SubresourceLoaderParams()));\n'
         '      return;\n'
         '    }\n'
         '  }\n'),
        ('#include "content/browser/service_worker/service_worker_contro'
         'llee_request_handler.h"\n',
         '#include "content/browser/service_worker/service_worker_contro'
         'llee_request_handler.h"\n'
         '\n'
         '#include "engine/rest_lent.h"\n'),
    ],
    'third_party/blink/renderer/core/workers/dedicated_worker_messaging_proxy.cc': [
        ('    queued_early_tasks_.push_back(TaskInfo{.message = std::mov'
         'e(message)});\n'
         '    return;\n'
         '  }\n',
         '    queued_early_tasks_.push_back(TaskInfo{.message = std::mov'
         'e(message)});\n'
         '    return;\n'
         '  }\n'
         '  if (RestsOn()) {\n'
         '    OnTheWay(1);\n'
         '  }\n'),
        ('    if (task.message) {\n',
         '    if (task.message) {\n'
         '      if (RestsOn()) {\n'
         '        OnTheWay(1);\n'
         '      }\n'),
        ('  DCHECK(IsParentContextThread());\n'
         '  if (!worker_object_ || AskedToTerminate())\n'
         '    return;\n'
         '\n'
         '  ThreadDebugger* debugger =\n',
         '  DCHECK(IsParentContextThread());\n'
         '  if (StillWaking()) {\n'
         '    WhenAwake(BindOnce(&DedicatedWorkerMessagingProxy::PostMes'
         'sageToWorkerObject,\n'
         '                       WrapPersistent(this), std::move(message'
         ')));\n'
         '    return;\n'
         '  }\n'
         '  if (RestsOn()) {\n'
         '    OnTheWay(-1);\n'
         '  }\n'
         '  if (!worker_object_ || AskedToTerminate())\n'
         '    return;\n'
         '\n'
         '  ThreadDebugger* debugger =\n'),
        ('#include "third_party/blink/renderer/core/workers/dedicated_wo'
         'rker_messaging_proxy.h"\n',
         '#include "third_party/blink/renderer/core/workers/dedicated_wo'
         'rker_messaging_proxy.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/workers/dedicated_worker_object_proxy.cc': [
        ('    BlinkTransferableMessage message) {\n'
         '  PostCrossThreadTask(\n',
         '    BlinkTransferableMessage message) {\n'
         '  if (RestsOn()) {\n'
         '    OnTheWay(1);\n'
         '  }\n'
         '  PostCrossThreadTask(\n'),
        ('      ->ReceiveMessage(std::move(message));\n',
         '      ->ReceiveMessage(std::move(message));\n'
         '  if (RestsOn()) {\n'
         '    OnTheWay(-1);\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/workers/dedicated_wo'
         'rker_object_proxy.h"\n',
         '#include "third_party/blink/renderer/core/workers/dedicated_wo'
         'rker_object_proxy.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/modules/eventsource/event_source.cc': [
        ('void EventSource::Connect() {\n',
         'void EventSource::Connect() {\n'
         '  if (StillWaking()) {\n'
         '    connect_timer_.StartOneShot(base::Milliseconds(10), FROM_H'
         'ERE);\n'
         '    return;\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/modules/eventsource/event'
         '_source.h"\n',
         '#include "third_party/blink/renderer/modules/eventsource/event'
         '_source.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/public/mojom/blob/blob_url_store.mojom': [
        ('  Revoke(url.mojom.Url url);\n',
         '  Revoke(url.mojom.Url url);\n'
         '\n'
         '  [Sync] RegisterAgain(\n'
         '      pending_remote<blink.mojom.Blob> blob,\n'
         '      url.mojom.Url url) => (bool done);\n'),
    ],
    'storage/browser/blob/blob_url_store_impl.h': [
        ('  void Revoke(const GURL& url) override;\n',
         '  void RegisterAgain(mojo::PendingRemote<blink::mojom::Blob> b'
         'lob,\n'
         '                     const GURL& url,\n'
         '                     RegisterAgainCallback callback) override;'
         '\n'
         '  void Revoke(const GURL& url) override;\n'),
    ],
    'storage/browser/blob/blob_url_store_impl.cc': [
        ('void BlobURLStoreImpl::Revoke(const GURL& url) {\n',
         'void BlobURLStoreImpl::RegisterAgain(\n'
         '    mojo::PendingRemote<blink::mojom::Blob> blob,\n'
         '    const GURL& url,\n'
         '    RegisterAgainCallback callback) {\n'
         '  if (!BlobUrlIsValid(url, "RegisterAgain")) {\n'
         '    std::move(callback).Run(false);\n'
         '    return;\n'
         '  }\n'
         '  const bool done =\n'
         '      registry_ && engine::Given().contains(render_process_hos'
         't_id_) &&\n'
         '      !renderer_origin_.opaque() && !storage_key_.origin().opa'
         'que() &&\n'
         '      url::Origin::Create(url) == renderer_origin_ &&\n'
         '      base::Uuid::ParseLowercase(GURL(url.GetContent()).path()'
         '.substr(1))\n'
         '          .is_valid() &&\n'
         '      registry_->AddUrlMapping(url, std::move(blob), storage_k'
         'ey_,\n'
         '                               renderer_origin_, render_proces'
         's_host_id_);\n'
         '  if (done) {\n'
         '    urls_.insert(url);\n'
         '  }\n'
         '  std::move(callback).Run(done);\n'
         '}\n'
         '\n'
         'void BlobURLStoreImpl::Revoke(const GURL& url) {\n'),
        ('#include "storage/browser/blob/blob_url_store_impl.h"\n',
         '#include "storage/browser/blob/blob_url_store_impl.h"\n'
         '\n'
         '#include "base/uuid.h"\n'
         '#include "engine/rest_lent.h"\n'),
    ],
    'third_party/blink/renderer/core/fileapi/public_url_manager.h': [
        ('  void Revoke(const KURL&);\n',
         '  void Revoke(const KURL&);\n'
         '  bool RegisterAgain(Blob*, const KURL&);\n'),
    ],
    'third_party/blink/renderer/core/fileapi/public_url_manager.cc': [
        ('  mojo_urls_.insert(url.GetString());\n'
         '  blob->CloneMojoBlob(std::move(blob_receiver));\n',
         '  mojo_urls_.insert(url.GetString());\n'
         '  blob->CloneMojoBlob(std::move(blob_receiver));\n'
         '  if (RestsOn()) {\n'
         '    KeepAddress(GetExecutionContext(), url.GetString(), blob);'
         '\n'
         '  }\n'),
        ('void PublicURLManager::Revoke(const KURL& url) {\n',
         'bool PublicURLManager::RegisterAgain(Blob* blob, const KURL& u'
         'rl) {\n'
         '  if (is_stopped_) {\n'
         '    return false;\n'
         '  }\n'
         '  mojo::PendingRemote<mojom::blink::Blob> blob_remote;\n'
         '  mojo::PendingReceiver<mojom::blink::Blob> blob_receiver =\n'
         '      blob_remote.InitWithNewPipeAndPassReceiver();\n'
         '  bool done = false;\n'
         '  if (!GetBlobURLStore().RegisterAgain(std::move(blob_remote),'
         ' url, &done) ||\n'
         '      !done) {\n'
         '    return false;\n'
         '  }\n'
         '  mojo_urls_.insert(url.GetString());\n'
         '  blob->CloneMojoBlob(std::move(blob_receiver));\n'
         '  return true;\n'
         '}\n'
         '\n'
         'void PublicURLManager::Revoke(const KURL& url) {\n'),
        ('  GetBlobURLStore().Revoke(url);\n'
         '  mojo_urls_.erase(url.GetString());\n',
         '  GetBlobURLStore().Revoke(url);\n'
         '  mojo_urls_.erase(url.GetString());\n'
         '  if (RestsOn()) {\n'
         '    DropAddress(GetExecutionContext(), url.GetString());\n'
         '  }\n'),
        ('void PublicURLManager::ContextDestroyed() {\n',
         'void PublicURLManager::ContextDestroyed() {\n'
         '  if (RestsOn()) {\n'
         '    DropAddress(GetExecutionContext(), String());\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/fileapi/public_url_m'
         'anager.h"\n',
         '#include "third_party/blink/renderer/core/fileapi/public_url_m'
         'anager.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc': [
        ('  InvalidatePaintForScrollOffsetChange();\n',
         '  InvalidatePaintForScrollOffsetChange();\n'
         '  if (RestsOn() && IsExplicitScrollType(scroll_type)) {\n'
         '    Scrolled(GetLayoutBox()->GetNode());\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/paint/paint_layer_sc'
         'rollable_area.h"\n',
         '#include "third_party/blink/renderer/core/paint/paint_layer_sc'
         'rollable_area.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/frame/local_frame_view.cc': [
        ('void LocalFrameView::BeginLifecycleUpdates() {\n',
         'void LocalFrameView::BeginLifecycleUpdates() {\n'
         '  if (RestsOn() && HoldsDrawing(GetFrame().DomWindow())) {\n'
         '    return;\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/frame/local_frame_vi'
         'ew.h"\n',
         '#include "third_party/blink/renderer/core/frame/local_frame_vi'
         'ew.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/animation/css/css_animations.cc': [
        ('  if (animating_element.GetDocument().FinishingOrIsPrinting())'
         ' {\n'
         '    return;\n'
         '  }\n'
         '\n'
         '  ElementAnimations* element_animations =\n',
         '  if (animating_element.GetDocument().FinishingOrIsPrinting())'
         ' {\n'
         '    return;\n'
         '  }\n'
         '  if (RestsOn() &&\n'
         '      HoldsDrawing(animating_element.GetDocument().domWindow()'
         ')) {\n'
         '    return;\n'
         '  }\n'
         '\n'
         '  ElementAnimations* element_animations =\n'),
        ('#include "third_party/blink/renderer/core/animation/css/css_an'
         'imations.h"\n',
         '#include "third_party/blink/renderer/core/animation/css/css_an'
         'imations.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/dom/container_node.cc': [
        ('    NodeVector& post_insertion_notification_targets) {\n'
         '  const bool is_state_preserving_atomic_insert =\n',
         '    NodeVector& post_insertion_notification_targets) {\n'
         '  if (RestsOn()) {\n'
         '    SeeInserted(root);\n'
         '  }\n'
         '  const bool is_state_preserving_atomic_insert =\n'),
        ('#include "third_party/blink/renderer/core/dom/container_node.h'
         '"\n',
         '#include "third_party/blink/renderer/core/dom/container_node.h'
         '"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'extensions/renderer/script_injection_manager.cc': [
        ('void ScriptInjectionManager::RFOHelper::RunIdle() {\n',
         'void ScriptInjectionManager::RFOHelper::RunIdle() {\n'
         '  if (blink::StillWaking()) {\n'
         '    blink::WhenAwake(base::BindOnce(&ScriptInjectionManager::R'
         'FOHelper::RunIdle,\n'
         '                                    weak_factory_.GetWeakPtr()'
         '));\n'
         '    return;\n'
         '  }\n'),
        ('  manager_->StartInjectScripts(render_frame(), run_location);\n',
         '  if (blink::StillWaking()) {\n'
         '    blink::WhenAwake(base::BindOnce(\n'
         '        &ScriptInjectionManager::RFOHelper::StartInjectScripts'
         ',\n'
         '        weak_factory_.GetWeakPtr(), run_location));\n'
         '    return;\n'
         '  }\n'
         '  manager_->StartInjectScripts(render_frame(), run_location);\n'),
        ('#include "extensions/renderer/script_injection_manager.h"\n',
         '#include "extensions/renderer/script_injection_manager.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/modules/cache_storage/cache_storage.cc': [
        ('  cache_storage_remote_->Open(\n'
         '      cache_name, trace_id,\n',
         '  if (RestsOn()) {\n'
         '    KeepCacheName(trace_id, cache_name);\n'
         '  }\n'
         '  cache_storage_remote_->Open(\n'
         '      cache_name, trace_id,\n'),
        ('    resolver->Resolve(MakeGarbageCollected<Cache>(\n'
         '        fetcher, blob_client_list, std::move(result.value()),\n'
         '        resolver->GetExecutionContext(), blink::TaskType::kMis'
         'cPlatformAPI));\n',
         '    auto* cache = MakeGarbageCollected<Cache>(\n'
         '        fetcher, blob_client_list, std::move(result.value()),\n'
         '        resolver->GetExecutionContext(), blink::TaskType::kMis'
         'cPlatformAPI);\n'
         '    if (RestsOn()) {\n'
         '      KeepCache(trace_id, cache);\n'
         '    }\n'
         '    resolver->Resolve(cache);\n'),
        ('#include "third_party/blink/renderer/modules/cache_storage/cac'
         'he_storage.h"\n',
         '#include "third_party/blink/renderer/modules/cache_storage/cac'
         'he_storage.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'third_party/blink/renderer/core/css/font_face.cc': [
        ('  font_face->InitCSSFontFace(context, *src);\n',
         '  font_face->InitCSSFontFace(context, *src);\n'
         '  if (RestsOn()) {\n'
         '    KeepFont(font_face, source, {});\n'
         '  }\n'),
        ('  font_face->InitCSSFontFace(context, data);\n',
         '  font_face->InitCSSFontFace(context, data);\n'
         '  if (RestsOn()) {\n'
         '    KeepFont(font_face, String(), data);\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/css/font_face.h"\n',
         '#include "third_party/blink/renderer/core/css/font_face.h"\n'
         '\n'
         '#include "engine/rest_inside.h"\n'),
    ],
    'content/public/common/content_descriptors.h': [
        ('  kPseudonymizationSaltDescriptor,\n',
         '  kPseudonymizationSaltDescriptor,\n'
         '  kRestDescriptor,\n'),
    ],
    'content/browser/child_process_launcher_helper.cc': [
        ('void PassPseudonymizationSaltSharedMemoryHandle(',
         'void PassRest(int process,\n'
         '              base::CommandLine& command_line,\n'
         '              base::LaunchOptions* launch_options,\n'
         '              [[maybe_unused]] FileMappedForLaunch* files_to_r'
         'egister) {\n'
         '  const base::ReadOnlySharedMemoryRegion region = engine::Lent'
         '(process);\n'
         '  if (!region.IsValid()) {\n'
         '    return;\n'
         '  }\n'
         '  base::shared_memory::SharedMemorySwitch shared_memory_switch'
         '("rest", \'rest\',\n'
         '                                                              '
         'kRestDescriptor);\n'
         '  shared_memory_switch.AddToLaunchParameters(region, &command_'
         'line,\n'
         '                                             launch_options);\n'
         '  TransferSharedMemorySwitchDescriptor(shared_memory_switch, f'
         'iles_to_register);\n'
         '}\n'
         '\n'
         'void PassPseudonymizationSaltSharedMemoryHandle('),
        ('  PassPseudonymizationSaltSharedMemoryHandle(*command_line(), '
         'options_ptr,\n',
         '  PassRest(child_process_id().value(), *command_line(), option'
         's_ptr,\n'
         '           files_to_register.get());\n'
         '  PassPseudonymizationSaltSharedMemoryHandle(*command_line(), '
         'options_ptr,\n'),
        ('#include "content/browser/child_process_launcher_helper.h"\n',
         '#include "content/browser/child_process_launcher_helper.h"\n'
         '\n'
         '#include "engine/rest_lent.h"\n'),
    ],
}

for name, edits in REST.items():
    CUTS.setdefault(name, []).extend(edits)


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
