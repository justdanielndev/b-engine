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
        ('          storage_key_map_pair.first, pair.first));\n'
         '    }\n'
         '  }\n'
         '  std::move(callback).Run(std::move(result));\n',
         '          storage_key_map_pair.first, pair.first));\n'
         '    }\n'
         '  }\n'
         '  auto tell = base::BindOnce(std::move(callback), std::move(result));\n'
         '  if (!database_) {\n'
         '    std::move(tell).Run();\n'
         '    return;\n'
         '  }\n'
         '  database_->ReadAllMetadata(base::BindOnce(\n'
         '      [](base::OnceClosure tell, StatusOr<DomStorageDatabase::Metadata>) {\n'
         '        std::move(tell).Run();\n'
         '      },\n'
         '      std::move(tell)));\n'),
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
        ('  if (response_.vary_data.is_valid() &&\n'
         '      !response_.vary_data.MatchesRequest(request_->extra_headers,\n',
         '  constexpr int kAsSeen = LOAD_ONLY_FROM_CACHE | LOAD_SKIP_CACHE_VALIDATION |\n'
         '                          LOAD_BYPASS_PROXY;\n'
         '  if (((effective_load_flags_ & kAsSeen) != kAsSeen ||\n'
         '       response_.headers->HasHeaderValue("vary", "cookie")) &&\n'
         '      response_.vary_data.is_valid() &&\n'
         '      !response_.vary_data.MatchesRequest(request_->extra_headers,\n'),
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
        ('      name: "DragThresholdRequiresMouseMovement",\n      status: "test"\n',
         '      name: "DragThresholdRequiresMouseMovement",\n      status: "stable"\n'),
        ('      name: "FindInPageAsymmetricDiacriticSearch",\n      status: "test",\n',
         '      name: "FindInPageAsymmetricDiacriticSearch",\n      status: "stable",\n'),
        ('      name: "HarfRustShaping",\n    },\n',
         '      name: "HarfRustShaping",\n    },\n    {\n'
         '      name: "HarfBuzzSharedFontTables",\n      status: "stable",\n    },\n'
         '    {\n      name: "MutationObserverSkipUnusedTransientRegistrations",\n'
         '      status: "stable",\n    },\n'),
    ],
    'third_party/blink/renderer/platform/fonts/shaping/harfbuzz_face.cc': [
        ('#include "third_party/skia/include/core/SkPaint.h"\n',
         '#include "third_party/skia/include/core/SkData.h"\n'
         '#include "third_party/skia/include/core/SkPaint.h"\n'),
        ('  static Blob* blob_create_writable(char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hb_destroy_func_t destroy) {\n',
         '  static Blob* blob_create_readonly(const char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hb_destroy_func_t destroy) {\n'
         '    return hb_blob_create(data, length, HB_MEMORY_MODE_READONLY, user_data,\n'
         '                          destroy);\n  }\n'
         '  static Blob* blob_create_writable(char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hb_destroy_func_t destroy) {\n'),
        ('  static Blob* blob_create_writable(char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hr_destroy_func_t destroy) {\n',
         '  static Blob* blob_create_readonly(const char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hr_destroy_func_t destroy) {\n'
         '    return hr_blob_create(data, length, HR_MEMORY_MODE_READONLY, user_data,\n'
         '                          destroy);\n  }\n'
         '  static Blob* blob_create_writable(char* data,\n'
         '                                    unsigned int length,\n'
         '                                    void* user_data,\n'
         '                                    hr_destroy_func_t destroy) {\n'),
        ('  SkTypeface* typeface = reinterpret_cast<SkTypeface*>(user_data);\n\n'
         '  const wtf_size_t table_size =\n',
         '  SkTypeface* typeface = reinterpret_cast<SkTypeface*>(user_data);\n\n'
         '  if (RuntimeEnabledFeatures::HarfBuzzSharedFontTablesEnabled()) {\n'
         '    sk_sp<SkData> table = typeface->copyTableData(tag);\n'
         '    if (!table || table->empty()) {\n      return nullptr;\n    }\n'
         '    const char* data = reinterpret_cast<const char*>(table->data());\n'
         '    const unsigned size = base::checked_cast<unsigned>(table->size());\n'
         '    return BackendTraits<kUseHarfRust>::blob_create_readonly(\n'
         '        data, size, table.release(),\n'
         '        [](void* sk_data) { static_cast<SkData*>(sk_data)->unref(); });\n'
         '  }\n\n'
         '  const wtf_size_t table_size =\n'),
    ],
    'third_party/blink/renderer/core/exported/web_view_impl.cc': [
        ('  RuntimeEnabledFeatures::SetCanvas2dLayersEnabled(\n'
         '      prefs.canvas_2d_layers_enabled);\n',
         '  if (prefs.canvas_2d_layers_enabled) {\n'
         '    RuntimeEnabledFeatures::SetCanvas2dLayersEnabled(true);\n  }\n'),
    ],
    'third_party/blink/renderer/core/page/chrome_client_impl.cc': [
        ('#include "ui/gfx/geometry/rect.h"\n',
         '#include "ui/gfx/geometry/rect.h"\n#include "engine/picks.h"\n'),
        ('                                                TextDirection dir) {\n'
         '  WebFrameWidgetImpl* widget =\n'
         '      WebLocalFrameImpl::FromFrame(frame)->LocalRootFrameWidget();\n'
         '  if (!tooltip_text.empty()) {\n',
         '                                                TextDirection dir) {\n'
         '  if (engine::g_tip) {\n'
         '    if (!tooltip_text.empty() || did_request_non_empty_tool_tip_) {\n'
         '      did_request_non_empty_tool_tip_ = !tooltip_text.empty();\n'
         '      ShowTip(frame, tooltip_text, dir);\n'
         '    }\n    return;\n  }\n'
         '  WebFrameWidgetImpl* widget =\n'
         '      WebLocalFrameImpl::FromFrame(frame)->LocalRootFrameWidget();\n'
         '  if (!tooltip_text.empty()) {\n'),
        ('  NotifyPopupOpeningObservers();\n'
         '  ColorChooserUIController* controller = nullptr;\n',
         '  NotifyPopupOpeningObservers();\n'
         '  if (engine::g_pick) {\n'
         '    auto* own = MakeGarbageCollected<OwnColor>(frame, chooser_client);\n'
         '    return own->IsPickerVisible() ? own : nullptr;\n  }\n'
         '  ColorChooserUIController* controller = nullptr;\n'),
        ('    const DateTimeChooserParameters& parameters) {\n'
         '  NotifyPopupOpeningObservers();\n',
         '    const DateTimeChooserParameters& parameters) {\n'
         '  NotifyPopupOpeningObservers();\n'
         '  if (engine::g_pick) {\n'
         '    auto* own = MakeGarbageCollected<OwnDate>(frame, picker_client,\n'
         '                                              parameters);\n'
         '    return own->IsPickerVisible() ? own : nullptr;\n  }\n'),
        ('  if (use_external_popup_menus_) {\n'
         '    return MakeGarbageCollected<ExternalPopupMenu>(frame, select);\n',
         '  if (engine::g_pick) {\n'
         '    return MakeGarbageCollected<OwnMenu>(frame, select);\n  }\n'
         '  if (use_external_popup_menus_) {\n'
         '    return MakeGarbageCollected<ExternalPopupMenu>(frame, select);\n'),
    ],
    'third_party/blink/renderer/core/paint/highlight_painter.cc': [
        ('#include "third_party/blink/renderer/platform/instrumentation/use_counter.h"\n',
         '#include "third_party/blink/renderer/platform/instrumentation/use_counter.h"\n'
         '#include "engine/round.h"\n'),
        ('      SearchTextIsActiveMatch::kNo);\n'
         '  HighlightPainter::PaintHighlightBackground(context, style, color,\n',
         '      SearchTextIsActiveMatch::kNo);\n'
         '  if (PaintShape(context, style, color, containing_block_,\n'
         '                 PhysicalSelectionRect(), rotation)) {\n    return;\n  }\n'
         '  HighlightPainter::PaintHighlightBackground(context, style, color,\n'),
        ('          PaintHighlightBackground(paint_info_.context, originating_style_,\n',
         '          if (layer.type == HighlightLayerType::kSelection\n'
         '                  ? PaintShape(paint_info_.context, originating_style_,\n'
         '                               merged.inner.color, cursor_, part_rect,\n'
         '                               rotation)\n'
         '                  : (layer.type == HighlightLayerType::kSearchText ||\n'
         '                     layer.type ==\n'
         '                         HighlightLayerType::kSearchTextActiveMatch) &&\n'
         '                        PaintHit(paint_info_.context, originating_style_,\n'
         '                                 merged.inner.color, part_rect, rotation,\n'
         '                                 cursor_.Current().ResolvedDirection(),\n'
         '                                 !IsWithin(merged.from),\n'
         '                                 !IsWithin(merged.to))) {\n'
         '            return;\n          }\n'
         '          PaintHighlightBackground(paint_info_.context, originating_style_,\n'),
        ('void HighlightPainter::PaintHighlightBackground(\n',
         'bool HighlightPainter::IsWithin(unsigned offset) const {\n'
         '  const auto* text = DynamicTo<Text>(node_);\n'
         '  if (!RoundsOn() || !text || search_.empty()) {\n    return false;\n  }\n'
         '  const MarkerRangeMappingContext mapping(*text, *layout_object_,\n'
         '                                          *fragment_dom_offsets_);\n'
         '  return std::ranges::any_of(search_, [&](const auto& marker) {\n'
         '    const auto range = mapping.GetTextContentOffsets(*marker);\n'
         '    return range && range->start < offset && range->end > offset;\n'
         '  });\n}\n\n'
         'void HighlightPainter::PaintHighlightBackground(\n'),
    ],
    'third_party/blink/renderer/core/paint/highlight_painter.h': [
        ('  Case ComputePaintCase() const;\n',
         '  Case ComputePaintCase() const;\n'
         '  bool IsWithin(unsigned offset) const;\n'),
    ],
    'third_party/blink/renderer/core/paint/text_fragment_painter.cc': [
        ('#include "third_party/blink/renderer/core/paint/text_fragment_painter.h"\n',
         '#include "third_party/blink/renderer/core/paint/text_fragment_painter.h"\n\n'
         '#include "engine/rounds.h"\n'),
        ('  std::optional<SelectionBoundsRecorder> selection_recorder;\n',
         '  if (selection && RoundsOn()) {\n'
         '    visual_rect.Union(\n'
         '        RoomOfSelection(cursor_, selection->PhysicalSelectionRect()));\n'
         '  }\n'
         '  std::optional<SelectionBoundsRecorder> selection_recorder;\n'),
    ],
    'third_party/blink/renderer/core/editing/layout_selection.cc': [
        ('#include "third_party/blink/renderer/core/editing/layout_selection.h"\n',
         '#include "third_party/blink/renderer/core/editing/layout_selection.h"\n\n'
         '#include "engine/rounds.h"\n'),
        ('  has_pending_selection_ = false;\n\n'
         '  DCHECK(!frame_selection_->GetDocument().NeedsLayoutTreeUpdate());\n',
         '  has_pending_selection_ = false;\n  ++g_selections;\n\n'
         '  DCHECK(!frame_selection_->GetDocument().NeedsLayoutTreeUpdate());\n'),
    ],
    'third_party/blink/renderer/core/frame/local_frame_view.cc': [
        ('#include "third_party/blink/renderer/core/frame/local_frame_view.h"\n',
         '#include "third_party/blink/renderer/core/frame/local_frame_view.h"\n\n'
         '#include "engine/rounds.h"\n'),
        ('    GetPage()->GetLinkHighlight().UpdateAfterPrePaint();\n',
         '    GetPage()->GetLinkHighlight().UpdateAfterPrePaint();\n'
         '    if (RoundsOn()) {\n'
         '      ForAllNonThrottledLocalFrameViews(&ShapeSelection);\n    }\n'),
    ],
    'third_party/blink/renderer/core/dom/mutation_observer_registration.cc': [
        ('#include "third_party/blink/renderer/core/dom/qualified_name.h"\n',
         '#include "third_party/blink/renderer/core/dom/qualified_name.h"\n'
         '#include "third_party/blink/renderer/platform/runtime_enabled_features.h"\n'),
        ('  node.RegisterTransientMutationObserver(this);\n'
         '  observer_->SetHasTransientRegistration();\n\n',
         '  observer_->SetHasTransientRegistration();\n\n'
         '  if (node.IsCharacterDataNode() && !(options_ & kMutationTypeCharacterData) &&\n'
         '      RuntimeEnabledFeatures::\n'
         '          MutationObserverSkipUnusedTransientRegistrationsEnabled()) {\n'
         '    return;\n  }\n\n'
         '  node.RegisterTransientMutationObserver(this);\n\n'),
    ],
    'third_party/blink/renderer/core/editing/finder/find_options.h': [
        ('    match_across_ignored_nodes_ = v;\n    return *this;\n  }\n',
         '    match_across_ignored_nodes_ = v;\n    return *this;\n  }\n\n'
         '  bool IsSymmetricDiacriticMatch() const { return symmetric_diacritic_match_; }\n'
         '  constexpr FindOptions& SetSymmetricDiacriticMatch(bool flag) {\n'
         '    symmetric_diacritic_match_ = flag;\n    return *this;\n  }\n'),
        ('  bool match_across_ignored_nodes_ : 1 = false;\n',
         '  bool match_across_ignored_nodes_ : 1 = false;\n'
         '  bool symmetric_diacritic_match_ : 1 = false;\n'),
    ],
    'third_party/blink/renderer/core/editing/iterators/text_searcher_icu.h': [
        ('  void SetCaseSensitivity(bool case_sensitive);\n',
         '  void SetCollationOptions(bool case_sensitive, bool use_asymmetric_diacritics);\n'),
    ],
    'third_party/blink/renderer/core/editing/iterators/text_searcher_icu.cc': [
        ('  SetCaseSensitivity(!options.IsCaseInsensitive());\n',
         '  const bool case_sensitive = !options.IsCaseInsensitive();\n'
         '  const bool use_asymmetric_diacritics =\n      !case_sensitive &&\n'
         '      RuntimeEnabledFeatures::FindInPageAsymmetricDiacriticSearchEnabled() &&\n'
         '      !options.IsSymmetricDiacriticMatch();\n'
         '  SetCollationOptions(case_sensitive, use_asymmetric_diacritics);\n'),
        ('void TextSearcherIcu::SetCaseSensitivity(bool case_sensitive) {\n'
         '  const bool asymmetric_diacritics =\n'
         '      RuntimeEnabledFeatures::FindInPageAsymmetricDiacriticSearchEnabled();\n',
         'void TextSearcherIcu::SetCollationOptions(bool case_sensitive,\n'
         '                                          bool use_asymmetric_diacritics) {\n'),
        ('      case_sensitive ? UCOL_TERTIARY\n'
         '                     : (asymmetric_diacritics ? UCOL_SECONDARY : UCOL_PRIMARY);\n',
         '      case_sensitive\n          ? UCOL_TERTIARY\n'
         '          : (use_asymmetric_diacritics ? UCOL_SECONDARY : UCOL_PRIMARY);\n'),
        ('      (!case_sensitive && asymmetric_diacritics)\n',
         '      (!case_sensitive && use_asymmetric_diacritics)\n'),
    ],
    'third_party/blink/renderer/core/fragment_directive/text_fragment_finder.cc': [
        ('          .SetMatchAcrossIgnoredNodes(true),\n',
         '          .SetMatchAcrossIgnoredNodes(true)\n'
         '          .SetSymmetricDiacriticMatch(true),\n'),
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
        ('void StoragePartitionImpl::Flush() {\n',
         'void WhenKept(StoragePartition* partition, base::OnceClosure done) {\n'
         '  auto each = base::BarrierClosure(3, std::move(done));\n'
         '  auto* kept = static_cast<StoragePartitionImpl*>(partition)\n'
         '                   ->GetDOMStorageContext();\n'
         '  partition->Flush();\n'
         '  partition->GetCookieManagerForBrowserProcess()->FlushCookieStore(each);\n'
         '  if (!kept) {\n'
         '    each.Run();\n'
         '    each.Run();\n'
         '    return;\n'
         '  }\n'
         '  kept->GetLocalStorageUsage(\n'
         '      base::IgnoreArgs<const std::vector<StorageUsageInfo>&>(each));\n'
         '  kept->GetSessionStorageUsage(\n'
         '      base::IgnoreArgs<const std::vector<SessionStorageUsageInfo>&>(each));\n'
         '}\n\n'
         'void StoragePartitionImpl::Flush() {\n'),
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
         '  auto outermost = [&](auto next) {\n'
         '    for (const LayoutObject* one = text; one && !next(one);\n'
         '         one = one->Parent()) {\n'
         '      if (one->Parent() &&\n'
         '          EnumHasFlags(one->Parent()->Style().GetTextDecorationLine(),\n'
         '                       TextDecorationLine::kUnderline)) {\n'
         '        return true;\n'
         '      }\n'
         '    }\n'
         '    return false;\n'
         '  };\n'
         '  text_painter_.LineEnds(\n'
         '      outermost([](const LayoutObject* one) { return one->PreviousSibling(); }),\n'
         '      outermost([](const LayoutObject* one) { return one->NextSibling(); }));\n'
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
    'third_party/blink/renderer/platform/text/character.cc': [
        ('  if (codepoint == uchar::kSolidus || '
         'codepoint == uchar::kReverseSolidus ||\n'
         '      codepoint == uchar::kLowLine) {\n'
         '    return false;\n'
         '  }\n',
         ''),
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

LATER = {
    'a295e42fc7': {
        'v8/src/compiler/escape-analysis.cc': [
            ('      Node* value;\n'
              '      if (vobject && !vobject->HasEscaped() &&\n'
              '          vobject->FieldAt(OffsetOfFieldAccess(op)).To(&var) &'
              '&\n',
             '      Node* value;\n'
              '      if (vobject && !vobject->HasEscaped() && IsSupportedFiel'
              'dAccess(op) &&\n'
              '          vobject->FieldAt(OffsetOfFieldAccess(op)).To(&var) &'
              '&\n'),
            ('        current->SetEscaped(value);\n'
              '        break;\n'
              '      }\n',
             '      if (vobject && !vobject->HasEscaped() &&\n'
              '          vobject->FieldAt(OffsetOfFieldAccess(op)).To(&var) &'
              '&\n'
              '          !FieldAccessOf(op).is_bounded_size_access) {\n',
             '        current->SetEscaped(value);\n'
              '        break;\n'
              '      }\n'
              '      if (vobject && !vobject->HasEscaped() && IsSupportedFiel'
              'dAccess(op) &&\n'
              '          vobject->FieldAt(OffsetOfFieldAccess(op)).To(&var)) '
              '{\n'),
            ('Maybe<int> OffsetOfElementAt(ElementAccess const& access, int '
              'index) {\n',
             'bool IsSupportedFieldAccess(const Operator* op) {\n'
              '  DCHECK(op->opcode() == IrOpcode::kLoadField ||\n'
              '         op->opcode() == IrOpcode::kStoreField);\n'
              '  FieldAccess const& access = FieldAccessOf(op);\n'
              '  return !access.is_bounded_size_access &&\n'
              '         !access.type.Is(Type::SandboxedPointer()) &&\n'
              '         !access.type.Is(Type::ExternalPointer());\n'
              '}\n'
              '\n'
              'Maybe<int> OffsetOfElementAt(ElementAccess const& access, int '
              'index) {\n'),
        ],
    },
    'd2cfebc8c7': {
        'v8/src/compiler/escape-analysis-reducer.cc': [
            ('      if (vobject && !vobject->HasEscaped()) {\n'
              '        RelaxEffectsAndControls(node);\n'
              '      }\n',
             '      if (vobject && !vobject->HasEscaped()) {\n'
              '        RelaxEffectsAndControls(node);\n'
              '      }\n'
              '      return NoChange();\n'
              '    }\n'
              '    case IrOpcode::kTypeGuard: {\n'
              '      DCHECK_NULL(analysis_result().GetVirtualObject(node));\n'),
            ('  switch (node->opcode()) {\n'
              '    case IrOpcode::kAllocate:\n'
              '    case IrOpcode::kTypeGuard: {\n',
             '  switch (node->opcode()) {\n'
              '    case IrOpcode::kAllocate: {\n'),
        ],
        'v8/src/compiler/escape-analysis.cc': [
            ('  if (replacement) DCHECK_NULL(tracker_->GetReplacementOf(repl'
              'acement));\n'
              '  return replacement;\n',
             '  if (replacement) {\n'
              '    DCHECK_NULL(tracker_->GetReplacementOf(replacement));\n'
              '    DCHECK_EQ(tracker_->virtual_objects_.Get(node),\n'
              '              tracker_->virtual_objects_.Get(replacement));\n'
              '  }\n'
              '  return replacement;\n'),
            ('    case IrOpcode::kTypeGuard: {\n'
              '      current->SetVirtualObject(current->ValueInput(0));\n',
             '    case IrOpcode::kTypeGuard: {\n'
              '      Node* value = current->ValueInput(0);\n'
              '      if (current->CurrentNodeHasNoneType()) {\n'
              '        current->SetEscaped(value);\n'
              '        break;\n'
              '      }\n'
              '      const VirtualObject* vobject = current->GetVirtualObject'
              '(value);\n'
              '      if (vobject && !vobject->HasEscaped()) {\n'
              '        current->SetReplacement(value);\n'
              '      }\n'),
            ('      return current_node();\n',
             '      return current_node();\n'
              '    }\n'
              '    bool CurrentNodeHasNoneType() const {\n'
              '      return NodeProperties::GetType(current_node()).IsNone();'
              '\n'),
            ('      vobject_ = tracker_->virtual_objects_.Get(object);\n',
             '      vobject_ = tracker_->virtual_objects_.Get(object);\n'
              '      DCHECK_IMPLIES(vobject_ != nullptr,\n'
              '                     object->opcode() == IrOpcode::kAllocate);'
              '\n'),
            ('    void SetVirtualObject(Node* object) {\n',
             '    void SetVirtualObject(Node* object) {\n'
              '      DCHECK_EQ(IrOpcode::kFinishRegion, current_node()->opcod'
              'e());\n'),
        ],
    },
    '8dd7c88946': {
        'v8/src/compiler/heap-refs.cc': [
            ('    prototype_maps->push_back(prototype_map);\n',
             '    DCHECK(prototype_map.IsJSObjectMap());\n'
              '    DCHECK(!prototype_map.is_access_check_needed());\n'
              '    DCHECK(!prototype_map.has_indexed_interceptor());\n'
              '    prototype_maps->push_back(prototype_map);\n'),
            ('    if (!prototype_map.IsJSObjectMap() || !prototype_map.is_st'
              'able() ||\n'
              '        !IsFastOrNonextensibleOrSealedElementsKind(\n',
             '    if (IsCustomElementsReceiverInstanceType(prototype_map.ins'
              'tance_type()) ||\n'
              '        !prototype_map.is_stable() ||\n'
              '        !IsFastOrNonextensibleOrSealedElementsKind(\n'),
            ('#include "src/objects/object-conversions-inl.h"\n',
             '#include "src/objects/object-conversions-inl.h"\n'
              '#include "src/objects/objects-inl.h"\n'),
        ],
    },
    '31140cb015': {
        'v8/src/objects/lookup.cc': [
            ('  DCHECK_LE(index, JSObject::kMaxElementIndex);\n'
              '\n',
             '  DCHECK_LE(index, JSObject::kMaxElementIndex);\n'
              '\n'
              '  Tagged<Map> holder_map = holder->map(kAcquireLoad);\n'
              '  if (holder_map->is_access_check_needed() ||\n'
              '      holder_map->has_indexed_interceptor() ||\n'
              '      IsJSModuleNamespaceMap(holder_map)) {\n'
              '    return kGaveUp;\n'
              '  }\n'
              '\n'),
        ],
        'v8/src/objects/lookup.h': [
            ('      ElementsKind elements_kind, int array_length, size_t ind'
              'ex);\n'
              '\n',
             '  V8_EXPORT_PRIVATE static Result TryGetOwnConstantElement(\n'
              '      Tagged<Object>* result_out, Isolate* isolate, LocalIsola'
              'te* local_isolate,\n'
              '      Tagged<JSObject> holder, Tagged<FixedArrayBase> elements'
              ',\n'
              '      ElementsKind elements_kind, size_t index);\n',
             '      ElementsKind elements_kind, int array_length, size_t ind'
              'ex);\n'
              '\n'
              '  V8_EXPORT_PRIVATE static Result TryGetOwnConstantElement(\n'
              '      Tagged<Object>* result_out, Isolate* isolate, LocalIsola'
              'te* local_isolate,\n'
              '      Tagged<JSObject> holder, Tagged<FixedArrayBase> elements'
              ',\n'
              '      ElementsKind elements_kind, size_t index);\n'),
        ],
    },
    '221c678d9b': {
        'v8/src/objects/map.cc': [
            ('    ElementsKind elements_kind = current->GetElementsKind();\n',
             '    if (IsTypedArrayElementsKind(elements_kind)) return false;'
              '\n',
             '    ElementsKind elements_kind = current->GetElementsKind();\n'
              '    if (IsTypedArrayOrRabGsabTypedArrayElementsKind(elements_k'
              'ind)) {\n'
              '      return true;\n'
              '    }\n'),
        ],
        'v8/src/objects/map.h': [
            ('  inline bool IsDetached(Isolate* isolate) const;\n'
              '\n',
             '  bool ShouldCheckForReadOnlyElementsInPrototypeChain(Isolate*'
              ' isolate);\n'
              '\n',
             '  inline bool IsDetached(Isolate* isolate) const;\n'
              '\n'
              '  bool ShouldCheckForReadOnlyElementsInPrototypeChain(Isolate*'
              ' isolate);\n'
              '\n'),
        ],
    },
    '16ace1d3b3': {
        'v8/src/compiler/js-inlining.cc': [
            ('      Control control = n.control();\n'
              '      Node* frame_state_inside;\n'
              '      HeapObjectMatcher m(new_target);\n'
              '      if (m.HasResolvedValue() && m.Ref(broker()).IsJSFunction'
              '()) {\n',
             '        frame_state_inside = frame_state;\n'
              '      } else {\n'
              '        frame_state_inside = CreateArtificialFrameState(\n'
              '            node, frame_state, n.ArgumentCount(),\n'
              '            FrameStateType::kConstructCreateStub, *shared_info'
              ', bytecode_array,\n'
              '            caller_context);\n'
              '      }\n',
             '      Control control = n.control();\n'
              '      Node* frame_state_inside = CreateArtificialFrameState(\n'
              '          node, frame_state, n.ArgumentCount(),\n'
              '          FrameStateType::kConstructCreateStub, *shared_info, '
              'bytecode_array,\n'
              '          caller_context);\n'),
        ],
        'v8/src/maglev/maglev-graph-builder.cc': [
            ('    }\n'
              '    if (implicit_receiver == nullptr) {\n',
             '      if (target != new_target) return {};\n'
              '      GET_VALUE_OR_ABORT(\n'
              '          implicit_receiver,\n'
              '          BuildCallBuiltinWithTaggedInputs<Builtin::kFastNewOb'
              'ject>(\n'
              '              {target, new_target}));\n'
              '    }\n',
             '    }\n'
              '    GET_VALUE_OR_ABORT(implicit_receiver,\n'
              '                       reducer_.BuildInlinedAllocation(\n'
              '                           reducer_.CreateJSConstructor(*new_t'
              'arget_function)));\n'),
            ('    implicit_receiver = GetRootConstant(RootIndex::kTdzHoleVal'
              'ue);\n'
              '  } else {\n',
             '    if (compiler::OptionalJSFunctionRef new_target_function =\n'
              '            TryGetConstant<JSFunction>(new_target)) {\n'
              '      if (compiler::OptionalMapRef map = TryGetDerivedMap(\n'
              '              broker(), target_constant, new_target_function.v'
              'alue())) {\n'
              '        GET_VALUE_OR_ABORT(\n'
              '            implicit_receiver,\n'
              '            reducer_.BuildInlinedAllocation(\n'
              '                reducer_.CreateJSConstructor(new_target_functi'
              'on.value())));\n'
              '      }\n',
             '    implicit_receiver = GetRootConstant(RootIndex::kTdzHoleVal'
              'ue);\n'
              '  } else {\n'
              '    compiler::OptionalJSFunctionRef new_target_function =\n'
              '        TryGetConstant<JSFunction>(new_target);\n'
              '    if (!new_target_function ||\n'
              '        !TryGetDerivedMap(broker(), target_constant, *new_targ'
              'et_function)) {\n'
              '      return {};\n'),
        ],
    },
    '2d8a098c4f': {
        'v8/src/maglev/maglev-kna-processor.h': [
            ('    }\n'
              '    MarkPossibleSideEffect(node);\n',
             '    }\n'),
            ('    current_node_ = node;\n',
             '    current_node_ = node;\n'
              '    MarkPossibleSideEffect(node);\n'),
        ],
        'v8/src/maglev/maglev-known-node-aspects.h': [
            ('\n'
              '  void Merge(const KnownNodeAspects& other, Zone* zone);\n',
             '\n'
              '  V8_EXPORT_PRIVATE void Merge(const KnownNodeAspects& other, '
              'Zone* zone);\n'),
            ('      bool is_tracing_enabled);\n'
              '  void ClearUnstableNodeAspects(bool is_tracing_enabled);\n',
             '      bool is_tracing_enabled);\n'
              '  V8_EXPORT_PRIVATE void ClearUnstableNodeAspects(bool is_trac'
              'ing_enabled);\n'),
            ('\n'
              '  static void TraceSetPossibleMaps(const KnownNodeAspects& kno'
              'wn_node_aspects,\n'
              '                                   const NodeInfo* node_info,\n'
              '                                   const PossibleMaps& possibl'
              'e_maps);\n',
             '\n'
              '  V8_EXPORT_PRIVATE static void TraceSetPossibleMaps(\n'
              '      const KnownNodeAspects& known_node_aspects, const NodeIn'
              'fo* node_info,\n'
              '      const PossibleMaps& possible_maps);\n'),
        ],
        'v8/src/maglev/maglev-reducer-inl.h': [
            ('  AddInitializedNodeToGraph(node);\n'
              '  MarkPossibleSideEffect(node);\n',
             '  AddInitializedNodeToGraph(node);\n'),
            ('  AttachLazyDeoptInfo(node);\n',
             '  AttachLazyDeoptInfo(node);\n'
              '  MarkPossibleSideEffect(node);\n'),
        ],
    },
    'b1810e77a2': {
        'v8/src/maglev/maglev-graph-builder.cc': [
            ('    loop_effects_->context_slot_written.insert(key);\n',
             '    DCHECK_IMPLIES(!aliased_slots.empty(),\n'
              '                   loop_effects_->may_have_aliasing_contexts);'
              '\n'
              '    loop_effects_->context_slot_written.insert(key);\n'),
            ('      loop_effects_->context_slot_written.insert(slot);\n',
             '      loop_effects_->context_slot_written.insert(slot);\n'
              '    }\n'
              '    if (known_node_aspects().may_have_aliasing_contexts() ==\n'
              '        KnownNodeAspects::ContextSlotLoadsAlias::kAlways) {\n'),
        ],
        'v8/src/maglev/maglev-known-node-aspects.cc': [
            ('  std::optional<IgnoreListCursor<LoadedContextSlotsKey>> slot_'
              'written;\n'
              '  if (keep_invariant_loads && !loop_effects->may_have_aliasing'
              '_contexts) {\n',
             '  std::optional<IgnoreListCursor<LoadedContextSlotsKey>> slot_'
              'written;\n'
              '  if (keep_invariant_loads) {\n'),
            ('  const bool context_stores_may_alias =\n'
              '      may_have_aliasing_contexts_ != ContextSlotLoadsAlias::kN'
              'ever;\n',
             '  const bool context_stores_may_alias =\n'
              '      may_have_aliasing_contexts_ != ContextSlotLoadsAlias::kN'
              'ever ||\n'
              '      (keep_invariant_loads && loop_effects->may_have_aliasing'
              '_contexts);\n'),
        ],
    },
    '0bf2cf7518': {
        'v8/src/compiler/wasm-gc-lowering.cc': [
            ('  Node* int_value = gasm_.ChangeFloat64ToInt32(float_value);\n'
              '  gasm_.GotoIf(\n',
             '  Node* int_value = gasm_.RoundFloat64ToInt32(float_value);\n'
              '  gasm_.GotoIf(\n'),
        ],
    },
    '880cdcf60a': {
        'v8/src/compiler/turboshaft/machine-optimization-reducer.h': [
            ('          case Kind::kShiftRightArithmeticShiftOutZeros:\n'
              '            if (base::bits::CountTrailingZeros(c_signed) < amo'
              'unt) {\n',
             '              __ Unreachable();\n'
              '              return V<Word>::Invalid();\n'
              '            }\n',
             '          case Kind::kShiftRightArithmeticShiftOutZeros:\n'),
        ],
        'v8/src/compiler/turboshaft/operations.h': [
            ('    kShiftRightArithmeticShiftOutZeros,\n',
             '    kShiftRightArithmeticShiftOutZeros,\n'
              '\n'),
        ],
    },
    'ebafcc65c0': {
        'v8/src/compiler/backend/move-optimizer.cc': [
            ('    }\n'
              '#if V8_TARGET_ARCH_ARM64\n',
             '    }\n'
              '    if constexpr (kSystemPointerSize == 8) {\n'
              '      if (group_begin->destination().IsLocationOperand() &&\n'
              '          Is32BitOperand(group_begin->destination()) &&\n'
              '          ((load->source().IsLocationOperand() &&\n'
              '            !Is32BitOperand(load->source())) ||\n'
              '           (!IsSlot(load->destination()) &&\n'
              '            Is64BitConstant(code(), load->source())))) {\n'
              '        continue;\n'
              '      }\n'
              '    }\n'
              '#if V8_TARGET_ARCH_ARM64\n'),
            ('        !load->source().EqualsCanonicalized(group_begin->sourc'
              'e())) {\n'
              '      group_begin = load;\n'
              '      continue;\n'
              '    }\n',
             '        !load->source().EqualsCanonicalized(group_begin->sourc'
              'e())) {\n'
              '      group_begin = load;\n'
              '      continue;\n'
              '    }\n'
              '    DCHECK(LocationOperand::cast(&group_begin->destination())\n'
              '               ->IsCompatible(LocationOperand::cast(&load->des'
              'tination())));\n'),
            ('    if (group_begin == nullptr ||\n'
              '        !load->source().EqualsCanonicalized(group_begin->sourc'
              'e())) {\n',
             '    if (group_begin == nullptr ||\n'
              '        !load->source().EqualsCanonicalized(group_begin->sourc'
              'e()) ||\n'
              '        load->source().IsFPStackSlot() !=\n'
              '            group_begin->source().IsFPStackSlot() ||\n'
              '        SourceWidthInBytes(load) != SourceWidthInBytes(group_b'
              'egin)) {\n'),
            ('  for (MoveOperands* load : loads) {\n',
             '    if (group_begin == nullptr ||\n',
             '  for (MoveOperands* load : loads) {\n'
              '    if (group_begin == nullptr ||\n'),
            ('  if (!IsSimd256(a->destination()) && IsSimd256(b->destination'
              '())) {\n'
              '    return false;\n'
              '  }\n',
             '  if (a->destination().IsLocationOperand() &&\n'
              '      b->destination().IsLocationOperand() &&\n'
              '      Is32BitOperand(a->destination()) != Is32BitOperand(b->de'
              'stination())) {\n'
              '    return !Is32BitOperand(a->destination());\n',
             '  if (!IsSimd256(a->destination()) && IsSimd256(b->destination'
              '())) {\n'
              '    return false;\n'
              '  }\n'
              '  int a_width = OperandWidthInBytes(a->destination());\n'
              '  int b_width = OperandWidthInBytes(b->destination());\n'
              '  if (a_width != b_width) {\n'
              '    return a_width > b_width;\n'),
            ('  }\n'
              '  if (!IsSimd256(a->destination()) && IsSimd256(b->destination'
              '())) {\n'
              '    return false;\n',
             '  }\n'
              '  int a_src_width = SourceWidthInBytes(a);\n'
              '  int b_src_width = SourceWidthInBytes(b);\n'
              '  if (a_src_width != b_src_width) {\n'
              '    return a_src_width > b_src_width;\n'),
            ('  }\n'
              '#if V8_TARGET_ARCH_X64\n',
             '  if (IsSimd256(a->destination()) && !IsSimd256(b->destination'
              '())) {\n'
              '    return true;\n',
             '  }\n'
              '  if (a->source().IsFPStackSlot() != b->source().IsFPStackSlot'
              '()) {\n'
              '    return a->source().IsFPStackSlot();\n'),
            ('             MachineRepresentation::kSimd256;\n'
              '}\n',
             '\n'
              'bool LoadCompare(const MoveOperands* a, const MoveOperands* b)'
              ' {\n',
             '             MachineRepresentation::kSimd256;\n'
              '}\n'
              '\n'
              'int SourceWidthInBytes(const MoveOperands* move) {\n'
              '  const InstructionOperand& src = move->source();\n'
              '  if (IsSlot(src)) {\n'
              '    return OperandWidthInBytes(src);\n'
              '  }\n'
              '  return 0;\n'
              '}\n'
              '\n'
              'bool Is64BitConstant(const InstructionSequence* code,\n'
              '                     const InstructionOperand& op) {\n'
              '  if (!op.IsConstant()) return false;\n'
              '  int vreg = ConstantOperand::cast(op).virtual_register();\n'
              '  if (!code->IsConstant(vreg)) return false;\n'
              '  switch (code->GetConstant(vreg).type()) {\n'
              '    case Constant::kInt32:\n'
              '    case Constant::kFloat32:\n'
              '    case Constant::kCompressedHeapObject:\n'
              '      return false;\n'
              '    case Constant::kInt64:\n'
              '    case Constant::kFloat64:\n'
              '    case Constant::kExternalReference:\n'
              '    case Constant::kHeapObject:\n'
              '    case Constant::kRpoNumber:\n'
              '      return true;\n'
              '  }\n'
              '}\n'
              '\n'
              'bool LoadCompare(const MoveOperands* a, const MoveOperands* b)'
              ' {\n'),
            ('\n'
              '#if V8_TARGET_ARCH_X64\n'
              'bool IsSimd256(const InstructionOperand& op) {\n'
              '  return op.IsAnyLocationOperand() &&\n'
              '         LocationOperand::cast(&op)->representation() ==\n'
              '             MachineRepresentation::kSimd256;\n',
             '\n'
              'int OperandWidthInBytes(const InstructionOperand& op) {\n'
              '  DCHECK(op.IsAnyLocationOperand());\n'
              '  if (op.IsLocationOperand()) {\n'
              '    return Is32BitOperand(op) ? 4 : 8;\n'
              '  }\n'
              '  return ElementSizeInBytes(LocationOperand::cast(op).represen'
              'tation());\n'),
            ('#include "src/compiler/backend/move-optimizer.h"\n',
             '#include "src/compiler/backend/move-optimizer.h"\n'
              '\n'
              '#include <algorithm>\n'),
        ],
    },
    '5fc82d249f': {
        'v8/src/regexp/regexp-compiler-tonode.cc': [
            ('  }\n'
              '  if (from < kMaxCodePoint) {\n',
             '  }\n'
              '  if (from <= kMaxCodePoint) {\n'),
        ],
        'v8/src/regexp/regexp-compiler.cc': [
            ('  if (one_byte) CharacterRange::ClampToOneByte(ranges);\n'
              '\n',
             '  if (one_byte) {\n'
              '    CharacterRange::ClampToOneByte(ranges);\n'
              '  } else {\n'
              '    while (!ranges->is_empty() &&\n'
              '           ranges->last().from() > String::kMaxUtf16CodeUnitU)'
              ' {\n'
              '      ranges->RemoveLast();\n'
              '    }\n'
              '  }\n'
              '\n'),
        ],
    },
    '46bfdc21ea': {
        'v8/src/api/api.cc': [
            ('          global_template->InternalFieldCount());\n',
             '          global_template->InternalFieldCount());\n'
              '      proxy_constructor->set_class_name(global_constructor->cl'
              'ass_name());\n'),
        ],
        'v8/src/objects/js-objects.cc': [
            ('       it.AdvanceIgnoringProxies()) {\n',
             '       it.AdvanceIgnoringProxies()) {\n'
              '    if (!isolate->context().is_null() && !it.HasAccess()) {\n'
              '      break;\n'
              '    }\n'),
            ('GetConstructorHelper(Isolate* isolate, DirectHandle<JSReceiver'
              '> receiver) {\n'
              '  DisallowGarbageCollection no_gc;\n',
             '  if (!IsJSProxy(*receiver) && receiver->map()->new_target_is_'
              'base() &&\n'
              '      !receiver->map()->is_prototype_map()) {\n',
             'GetConstructorHelper(Isolate* isolate, DirectHandle<JSReceiver'
              '> receiver) {\n'
              '  DisallowGarbageCollection no_gc;\n'
              '  if (!IsJSProxy(*receiver) && receiver->map()->new_target_is_'
              'base()) {\n'),
        ],
    },
    'c8bb5345fa': {
        'third_party/skia/src/core/SkCanvas.cpp': [
            ('        bool doTheWork = this->onDoSaveBehind(bounds);\n'
              '        fSaveCount += 1;\n',
             '        bool doTheWork = this->onDoSaveBehind(bounds);\n'
              '        SkASSERT_RELEASE(fSaveCount < std::numeric_limits<int>'
              '::max());\n'
              '        fSaveCount += 1;\n'),
            ('        SaveLayerStrategy strategy = this->getSaveLayerStrateg'
              'y(rec);\n'
              '        fSaveCount += 1;\n',
             '        SaveLayerStrategy strategy = this->getSaveLayerStrateg'
              'y(rec);\n'
              '        SkASSERT_RELEASE(fSaveCount < std::numeric_limits<int>'
              '::max());\n'
              '        fSaveCount += 1;\n'),
            ('int SkCanvas::save() {\n'
              '    fSaveCount += 1;\n',
             'int SkCanvas::save() {\n'
              '    SkASSERT_RELEASE(fSaveCount < std::numeric_limits<int>::ma'
              'x());\n'
              '    fSaveCount += 1;\n'),
            ('#include <algorithm>\n',
             '#include <algorithm>\n'
              '#include <limits>\n'),
        ],
        'third_party/skia/src/core/SkCanvasPriv.cpp': [
            ('\n'
              '    fCanvas->fSaveCount += 1;\n',
             '\n'
              '    SkASSERT_RELEASE(fCanvas->fSaveCount < std::numeric_limits'
              '<int>::max());\n'
              '    fCanvas->fSaveCount += 1;\n'),
            ('#include "src/core/SkCanvasPriv.h"\n',
             '#include "src/core/SkCanvasPriv.h"\n'
              '\n'
              '#include <limits>\n'),
        ],
    },
    '2612707567': {
        'third_party/skia/src/gpu/graphite/ClipStack.cpp': [
            ('        e.drawClip(fDevice);\n'
              '    }\n'
              '}\n'
              '\n',
             '        e.drawClip(fDevice);\n'
              '    }\n'
              '}\n'
              '\n'
              'void ClipStack::resetPendingClipDraws() {\n'
              '    for (auto& e : fElements.items()) {\n'
              '        e.resetPendingDraw();\n'
              '    }\n'
              '}\n'
              '\n'),
            ('    SkASSERT(!this->hasPendingDraw() || !fUsageBounds.isEmptyN'
              'egativeOrNaN());\n',
             '    SkASSERT(!this->hasPendingDraw() || !fUsageBounds.isEmptyN'
              'egativeOrNaN());\n'
              '    SkASSERT(this->hasPendingDraw() || (!fCaptureParams && !fI'
              'nsertion));\n'),
            ('void ClipStack::RawElement::validate() const {\n',
             'void ClipStack::RawElement::resetPendingDraw() {\n'
              '    fUsageBounds = Rect::InfiniteInverted();\n'
              '    fOrder = DrawOrder::kNoIntersection;\n'
              '    fMaxZ = DrawOrder::kClearDepth;\n'
              '    fCaptureParams = nullptr;\n'
              '    fInsertion = nullptr;\n'
              '}\n'
              '\n'
              'void ClipStack::RawElement::validate() const {\n'),
            ('    fUsageBounds = Rect::InfiniteInverted();\n'
              '    fOrder = DrawOrder::kNoIntersection;\n'
              '    fMaxZ = DrawOrder::kClearDepth;\n'
              '    fCaptureParams = nullptr;\n'
              '    fInsertion = nullptr;\n'
              '}\n'
              '\n'
              'void ClipStack::RawElement::drawClipImmediate(Device* device, '
              'const Rect& snappedOuterBounds) {\n',
             '    this->resetPendingDraw();\n'
              '}\n'
              '\n'
              'void ClipStack::RawElement::drawClipImmediate(Device* device, '
              'const Rect& snappedOuterBounds) {\n'),
        ],
        'third_party/skia/src/gpu/graphite/ClipStack.h': [
            ('        void drawClipImmediate(Device*, const Rect& snappedOut'
              'erBounds);\n',
             '        void drawClipImmediate(Device*, const Rect& snappedOut'
              'erBounds);\n'
              '\n'
              '        void resetPendingDraw();\n'),
            ('    void recordDeferredClipDraws();\n',
             '    void recordDeferredClipDraws();\n'
              '    void resetPendingClipDraws();\n'),
        ],
        'third_party/skia/src/gpu/graphite/Device.cpp': [
            ('    if (overwritesAllPixels) {\n',
             '    if (overwritesAllPixels) {\n'
              '        fClip.resetPendingClipDraws();\n'),
        ],
    },
    'fd940e2977': {
        'third_party/skia/src/core/SkTypeface.cpp': [
            ('        sk_sp<SkData> data = SkData::MakeUninitialized(size);\n'
              '        (void)this->getTableData(tag, 0, size, data->writable_'
              'data());\n',
             '        sk_sp<SkData> data = SkData::MakeUninitialized(size);\n'
              '        if (this->getTableData(tag, 0, size, data->writable_da'
              'ta()) != size) {\n'
              '            return nullptr;\n'
              '        }\n'),
        ],
        'third_party/skia/src/ports/SkTypeface_proxy.cpp': [
            ('    return fRealTypeface->getTableData(tag, offset, length, da'
              'ta);\n',
             '    return fRealTypeface->getTableData(tag, offset, length, da'
              'ta);\n'
              '}\n'
              '\n'
              'sk_sp<SkData> SkTypeface_proxy::onCopyTableData(SkFontTableTag'
              ' tag) const {\n'
              '    return fRealTypeface->copyTableData(tag);\n'),
            ('#include "src/core/SkAdvancedTypefaceMetrics.h"\n',
             '#include "include/core/SkData.h"\n'
              '#include "src/core/SkAdvancedTypefaceMetrics.h"\n'),
        ],
        'third_party/skia/src/ports/SkTypeface_proxy.h': [
            ('    size_t onGetTableData(SkFontTableTag, size_t offset, size_'
              't length, void* data) const override;\n',
             '    size_t onGetTableData(SkFontTableTag, size_t offset, size_'
              't length, void* data) const override;\n'
              '    sk_sp<SkData> onCopyTableData(SkFontTableTag) const overri'
              'de;\n'),
        ],
    },
    'e62183a6f4': {
        'third_party/webrtc/pc/rtp_sender.cc': [
            ('    } else {\n'
              '      network_thread_->PostTask(SafeTask(std::move(network_saf'
              'ety_flag),\n'
              '                                         std::move(on_network_'
              'thread)));\n',
             '    } else {\n'
              '      network_thread->PostTask(SafeTask(std::move(network_safe'
              'ty_flag),\n'
              '                                        std::move(on_network_t'
              'hread)));\n'),
            ('\n'
              '    if (network_thread_->IsCurrent()) {\n'
              '      on_network_thread();\n',
             '\n'
              '    if (network_thread->IsCurrent()) {\n'
              '      if (blocking || network_safety_flag->alive()) {\n'
              '        on_network_thread();\n'
              '      }\n'),
            ('  auto callback_wrapper = [this, blocking, &blocking_applied_p'
              'arameters,\n'
              '                           signaling_safety = signaling_safety'
              '_.flag(),\n',
             '  auto callback_wrapper = [this, network_thread = network_thre'
              'ad_, blocking,\n'
              '                           &blocking_applied_parameters,\n'
              '                           signaling_safety = signaling_safety'
              '_.flag(),\n'),
        ],
    },
    '4ab6f13e95': {
        'gpu/command_buffer/service/raster_decoder.cc': [
            ('    {\n'
              '      std::optional<base::ScopedSafetyChecksExclusion> exclude'
              'd;\n',
             '    if (raster_canvas_->getSaveCount() >= kMaxRasterSaveCount)'
              ' {\n'
              '      LOCAL_SET_GL_ERROR(GL_INVALID_OPERATION, "glRasterCHROMI'
              'UM",\n'
              '                         "RasterCHROMIUM: save depth limit exc'
              'eeded");\n'
              '      deserialized_op->DestroyThis();\n'
              '      return;\n'
              '    }\n'
              '\n'
              '    {\n'
              '      std::optional<base::ScopedSafetyChecksExclusion> exclude'
              'd;\n'),
        ],
        'gpu/command_buffer/service/raster_decoder.h': [
            (' public:\n',
             ' public:\n'
              '  static constexpr int kMaxRasterSaveCount = 1 << 20;\n'
              '\n'),
        ],
    },
    '34f0439b98': {
        'gpu/command_buffer/service/gles2_cmd_decoder_passthrough_doers.cc': [
            ('  }\n'
              '  GLenum storeops_copy[kPassthroughMaxPLSPlanes];\n'
              '  std::copy(storeops, UNSAFE_TODO(storeops + n), storeops_copy'
              ');\n'
              '  api()->glEndPixelLocalStorageANGLEFn(n, storeops_copy);\n',
             '  }\n'
              '\n'
              '  auto storeops_copy = CopyVolatileData(storeops, n);\n'
              '  api()->glEndPixelLocalStorageANGLEFn(n, storeops_copy.data()'
              ');\n'),
            ('  }\n'
              '  GLenum loadops_copy[kPassthroughMaxPLSPlanes];\n'
              '  std::copy(loadops, UNSAFE_TODO(loadops + n), loadops_copy);\n'
              '  api()->glBeginPixelLocalStorageANGLEFn(n, loadops_copy);\n',
             '  }\n'
              '\n'
              '  auto loadops_copy = CopyVolatileData(loadops, n);\n'
              '  api()->glBeginPixelLocalStorageANGLEFn(n, loadops_copy.data('
              '));\n'),
            ('  }\n'
              '  api()->glFramebufferPixelLocalClearValueuivANGLEFn(\n'
              '      plane, const_cast<const GLuint*>(value));\n',
             '  }\n'
              '\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glFramebufferPixelLocalClearValueuivANGLEFn(plane, va'
              'lue_copy.data());\n'),
            ('  }\n'
              '  api()->glFramebufferPixelLocalClearValueivANGLEFn(\n'
              '      plane, const_cast<const GLint*>(value));\n',
             '  }\n'
              '\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glFramebufferPixelLocalClearValueivANGLEFn(plane, val'
              'ue_copy.data());\n'),
            ('  }\n'
              '  api()->glFramebufferPixelLocalClearValuefvANGLEFn(\n'
              '      plane, const_cast<const GLfloat*>(value));\n',
             '  }\n'
              '\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glFramebufferPixelLocalClearValuefvANGLEFn(plane, val'
              'ue_copy.data());\n'),
            ('    const volatile GLint* box) {\n'
              '  std::vector<GLint> box_copy(box, UNSAFE_TODO(box + (n * 4)))'
              ';\n',
             '    const volatile GLint* box) {\n'
              '  auto box_copy = CopyVolatileData<4>(box, n);\n'),
            ('  }\n'
              '  std::vector<GLenum> bufs_copy(bufs, UNSAFE_TODO(bufs + count'
              '));\n',
             '  }\n'
              '  auto bufs_copy = CopyVolatileData(bufs, count);\n'
              '\n'),
            ('  if (feature_info_->gl_version_info().is_es3) {\n',
             '  auto attachments_copy = CopyVolatileData(attachments, count)'
              ';\n'
              '  if (feature_info_->gl_version_info().is_es3) {\n'),
            ('  }\n'
              '  std::vector<GLenum> attachments_copy(attachments,\n'
              '                                       UNSAFE_TODO(attachments'
              ' + count));\n',
             '  }\n'),
            ('    const volatile GLuint* values) {\n'
              '  api()->glVertexAttribI4uivFn(indx, const_cast<const GLuint*>'
              '(values));\n',
             '    const volatile GLuint* values) {\n'
              '  auto values_copy = CopyVolatileData<4>(values);\n'
              '  api()->glVertexAttribI4uivFn(indx, values_copy.data());\n'),
            ('    const volatile GLint* values) {\n'
              '  api()->glVertexAttribI4ivFn(indx, const_cast<const GLint*>(v'
              'alues));\n',
             '    const volatile GLint* values) {\n'
              '  auto values_copy = CopyVolatileData<4>(values);\n'
              '  api()->glVertexAttribI4ivFn(indx, values_copy.data());\n'),
            ('    const volatile GLfloat* values) {\n'
              '  api()->glVertexAttrib4fvFn(indx, const_cast<const GLfloat*>('
              'values));\n',
             '    const volatile GLfloat* values) {\n'
              '  auto values_copy = CopyVolatileData<4>(values);\n'
              '  api()->glVertexAttrib4fvFn(indx, values_copy.data());\n'),
            ('    const volatile GLfloat* values) {\n'
              '  api()->glVertexAttrib3fvFn(indx, const_cast<const GLfloat*>('
              'values));\n',
             '    const volatile GLfloat* values) {\n'
              '  auto values_copy = CopyVolatileData<3>(values);\n'
              '  api()->glVertexAttrib3fvFn(indx, values_copy.data());\n'),
            ('    const volatile GLfloat* values) {\n'
              '  api()->glVertexAttrib2fvFn(indx, const_cast<const GLfloat*>('
              'values));\n',
             '    const volatile GLfloat* values) {\n'
              '  auto values_copy = CopyVolatileData<2>(values);\n'
              '  api()->glVertexAttrib2fvFn(indx, values_copy.data());\n'),
            ('    const volatile GLfloat* values) {\n'
              '  api()->glVertexAttrib1fvFn(indx, const_cast<const GLfloat*>('
              'values));\n',
             '    const volatile GLfloat* values) {\n'
              '  auto values_copy = CopyVolatileData<1>(values);\n'
              '  api()->glVertexAttrib1fvFn(indx, values_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix4x3fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<12>(value, count);\n'
              '  api()->glUniformMatrix4x3fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix4x2fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<8>(value, count);\n'
              '  api()->glUniformMatrix4x2fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix4fvFn(location, count, transpose,\n'
              '                              const_cast<const GLfloat*>(value'
              '));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<16>(value, count);\n'
              '  api()->glUniformMatrix4fvFn(location, count, transpose, valu'
              'e_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix3x4fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<12>(value, count);\n'
              '  api()->glUniformMatrix3x4fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix3x2fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<6>(value, count);\n'
              '  api()->glUniformMatrix3x2fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix3fvFn(location, count, transpose,\n'
              '                              const_cast<const GLfloat*>(value'
              '));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<9>(value, count);\n'
              '  api()->glUniformMatrix3fvFn(location, count, transpose, valu'
              'e_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix2x4fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<8>(value, count);\n'
              '  api()->glUniformMatrix2x4fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix2x3fvFn(location, count, transpose,\n'
              '                                const_cast<const GLfloat*>(val'
              'ue));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<6>(value, count);\n'
              '  api()->glUniformMatrix2x3fvFn(location, count, transpose, va'
              'lue_copy.data());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glUniformMatrix2fvFn(location, count, transpose,\n'
              '                              const_cast<const GLfloat*>(value'
              '));\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<4>(value, count);\n'
              '  api()->glUniformMatrix2fvFn(location, count, transpose, valu'
              'e_copy.data());\n'),
            ('    const volatile GLuint* v) {\n'
              '  api()->glUniform4uivFn(location, count, const_cast<const GLu'
              'int*>(v));\n',
             '    const volatile GLuint* v) {\n'
              '  auto v_copy = CopyVolatileData<4>(v, count);\n'
              '  api()->glUniform4uivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLint* v) {\n'
              '  api()->glUniform4ivFn(location, count, const_cast<const GLin'
              't*>(v));\n',
             '    const volatile GLint* v) {\n'
              '  auto v_copy = CopyVolatileData<4>(v, count);\n'
              '  api()->glUniform4ivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLfloat* v) {\n'
              '  api()->glUniform4fvFn(location, count, const_cast<const GLfl'
              'oat*>(v));\n',
             '    const volatile GLfloat* v) {\n'
              '  auto v_copy = CopyVolatileData<4>(v, count);\n'
              '  api()->glUniform4fvFn(location, count, v_copy.data());\n'),
            ('    const volatile GLuint* v) {\n'
              '  api()->glUniform3uivFn(location, count, const_cast<const GLu'
              'int*>(v));\n',
             '    const volatile GLuint* v) {\n'
              '  auto v_copy = CopyVolatileData<3>(v, count);\n'
              '  api()->glUniform3uivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLint* v) {\n'
              '  api()->glUniform3ivFn(location, count, const_cast<const GLin'
              't*>(v));\n',
             '    const volatile GLint* v) {\n'
              '  auto v_copy = CopyVolatileData<3>(v, count);\n'
              '  api()->glUniform3ivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLfloat* v) {\n'
              '  api()->glUniform3fvFn(location, count, const_cast<const GLfl'
              'oat*>(v));\n',
             '    const volatile GLfloat* v) {\n'
              '  auto v_copy = CopyVolatileData<3>(v, count);\n'
              '  api()->glUniform3fvFn(location, count, v_copy.data());\n'),
            ('    const volatile GLuint* v) {\n'
              '  api()->glUniform2uivFn(location, count, const_cast<const GLu'
              'int*>(v));\n',
             '    const volatile GLuint* v) {\n'
              '  auto v_copy = CopyVolatileData<2>(v, count);\n'
              '  api()->glUniform2uivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLint* v) {\n'
              '  api()->glUniform2ivFn(location, count, const_cast<const GLin'
              't*>(v));\n',
             '    const volatile GLint* v) {\n'
              '  auto v_copy = CopyVolatileData<2>(v, count);\n'
              '  api()->glUniform2ivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLfloat* v) {\n'
              '  api()->glUniform2fvFn(location, count, const_cast<const GLfl'
              'oat*>(v));\n',
             '    const volatile GLfloat* v) {\n'
              '  auto v_copy = CopyVolatileData<2>(v, count);\n'
              '  api()->glUniform2fvFn(location, count, v_copy.data());\n'),
            ('    const volatile GLuint* v) {\n'
              '  api()->glUniform1uivFn(location, count, const_cast<const GLu'
              'int*>(v));\n',
             '    const volatile GLuint* v) {\n'
              '  auto v_copy = CopyVolatileData<1>(v, count);\n'
              '  api()->glUniform1uivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLint* v) {\n'
              '  api()->glUniform1ivFn(location, count, const_cast<const GLin'
              't*>(v));\n',
             '    const volatile GLint* v) {\n'
              '  auto v_copy = CopyVolatileData<1>(v, count);\n'
              '  api()->glUniform1ivFn(location, count, v_copy.data());\n'),
            ('    const volatile GLfloat* v) {\n'
              '  api()->glUniform1fvFn(location, count, const_cast<const GLfl'
              'oat*>(v));\n',
             '    const volatile GLfloat* v) {\n'
              '  auto v_copy = CopyVolatileData<1>(v, count);\n'
              '  api()->glUniform1fvFn(location, count, v_copy.data());\n'),
            ('    if (!ModifyAttachmentsForEmulatedFramebuffer(&attachments_'
              'copy)) {\n'
              '      InsertError(GL_INVALID_OPERATION, "Invalid attachment.")'
              ';\n'
              '      return error::kNoError;\n'
              '    }\n'
              '  }\n'
              '  api()->glInvalidateSubFramebufferFn(target, count, attachmen'
              'ts_copy.data(), x,\n',
             '    if (!ModifyAttachmentsForEmulatedFramebuffer(attachments_c'
              'opy)) {\n'
              '      InsertError(GL_INVALID_OPERATION, "Invalid attachment.")'
              ';\n'
              '      return error::kNoError;\n'
              '    }\n'
              '  }\n'
              '  api()->glInvalidateSubFramebufferFn(target, count, attachmen'
              'ts_copy.data(), x,\n'),
            ('    GLint y,\n'
              '    GLsizei width,\n'
              '    GLsizei height) {\n',
             '  if (count < 0) {\n'
              '    InsertError(GL_INVALID_VALUE, "count cannot be negative.")'
              ';\n'
              '    return error::kNoError;\n'
              '  }\n'
              '\n'
              '  std::vector<GLenum> attachments_copy(attachments,\n'
              '                                       UNSAFE_TODO(attachments'
              ' + count));\n',
             '    GLint y,\n'
              '    GLsizei width,\n'
              '    GLsizei height) {\n'
              '  if (count < 0) {\n'
              '    InsertError(GL_INVALID_VALUE, "count cannot be negative.")'
              ';\n'
              '    return error::kNoError;\n'
              '  }\n'
              '\n'
              '  auto attachments_copy = CopyVolatileData(attachments, count)'
              ';\n'),
            ('    if (!ModifyAttachmentsForEmulatedFramebuffer(&attachments_'
              'copy)) {\n'
              '      InsertError(GL_INVALID_OPERATION, "Invalid attachment.")'
              ';\n',
             '    if (!ModifyAttachmentsForEmulatedFramebuffer(attachments_c'
              'opy)) {\n'
              '      InsertError(GL_INVALID_OPERATION, "Invalid attachment.")'
              ';\n'),
            ('\n'
              '  std::vector<GLenum> attachments_copy(attachments,\n'
              '                                       UNSAFE_TODO(attachments'
              ' + count));\n',
             '\n'
              '  auto attachments_copy = CopyVolatileData(attachments, count)'
              ';\n'),
            ('    const volatile GLuint* value) {\n'
              '  api()->glClearBufferuivFn(buffer, drawbuffers,\n'
              '                            const_cast<const GLuint*>(value));'
              '\n',
             '    const volatile GLuint* value) {\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glClearBufferuivFn(buffer, drawbuffers, value_copy.da'
              'ta());\n'),
            ('    const volatile GLint* value) {\n'
              '  api()->glClearBufferivFn(buffer, drawbuffers,\n'
              '                           const_cast<const GLint*>(value));\n',
             '    const volatile GLint* value) {\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glClearBufferivFn(buffer, drawbuffers, value_copy.dat'
              'a());\n'),
            ('    const volatile GLfloat* value) {\n'
              '  api()->glClearBufferfvFn(buffer, drawbuffers,\n'
              '                           const_cast<const GLfloat*>(value));'
              '\n',
             '    const volatile GLfloat* value) {\n'
              '  auto value_copy = CopyVolatileData<4>(value);\n'
              '  api()->glClearBufferfvFn(buffer, drawbuffers, value_copy.dat'
              'a());\n'),
            ('\n'
              'bool ModifyAttachmentsForEmulatedFramebuffer(std::vector<GLenu'
              'm>* attachments) {\n'
              '  for (GLenum& attachment : *attachments) {\n',
             '\n'
              'bool ModifyAttachmentsForEmulatedFramebuffer(base::span<GLenum'
              '> attachments) {\n'
              '  for (GLenum& attachment : attachments) {\n'),
            ('  DCHECK(n >= 0);\n'
              '  std::vector<ClientType> client_ids_copy(client_ids,\n'
              '                                          UNSAFE_TODO(client_i'
              'ds + n));\n',
             '  DCHECK(n >= 0);\n'
              '  auto client_ids_copy = CopyVolatileData(client_ids, n);\n'),
            ('namespace {\n'
              '\n',
             'namespace {\n'
              '\n'
              'template <size_t CountPerArrayElement = 1, typename T>\n'
              'auto CopyVolatileData(const volatile T* v, GLsizei array_eleme'
              'nt_count = 1)\n'
              '    -> absl::InlinedVector<T, CountPerArrayElement> {\n'
              '  if (array_element_count <= 0) {\n'
              '    return {};\n'
              '  }\n'
              '\n'
              '  size_t total_count = base::CheckMul(static_cast<size_t>(arra'
              'y_element_count),\n'
              '                                      CountPerArrayElement)\n'
              '                           .ValueOrDie();\n'
              '\n'
              '  return {v, UNSAFE_BUFFERS(v + total_count)};\n'
              '}\n'
              '\n'),
            ('#include "gpu/command_buffer/service/shared_image/shared_image'
              '_representation.h"\n',
             '#include "gpu/command_buffer/service/shared_image/shared_image'
              '_representation.h"\n'
              '#include "third_party/abseil-cpp/absl/container/inlined_vector'
              '.h"\n'),
            ('#include "base/compiler_specific.h"\n',
             '#include "base/compiler_specific.h"\n'
              '#include "base/containers/span.h"\n'),
            ('#include "base/check.h"\n'
              '#include "base/bits.h"\n',
             '#include "base/check.h"\n'),
            ('#include "base/check.h"\n',
             '#include "base/bits.h"\n'
              '#include "base/check.h"\n'),
        ],
    },
    '59f8384340': {
        'gpu/ipc/service/shared_image_stub.cc': [
            ('void SharedImageStub::OnAddReference(const Mailbox& mailbox) {'
              '\n'
              '  TRACE_EVENT0("gpu", "SharedImageStub::OnUpdateSharedImage");'
              '\n',
             'void SharedImageStub::OnAddReference(const Mailbox& mailbox) {'
              '\n'
              '  TRACE_EVENT0("gpu", "SharedImageStub::OnAddReference");\n'
              '  if (!MakeContextCurrent(/*needs_gl=*/true)) {\n'
              '    OnError();\n'
              '    return;\n'
              '  }\n'),
        ],
    },
    'dc6ad9f750': {
        'gpu/command_buffer/service/shared_image/compound_image_backing.cc': [
            ('  external_element->content_id_ = ++latest_content_id_;\n',
             '  external_element->content_id_ = ++latest_content_id_;\n'
              '  SetClearedRectInternal(external_element->backing->ClearedRec'
              't());\n'),
        ],
        'gpu/command_buffer/service/shared_image/shared_memory_image_backing.cc': [
            ('                            si_info.alpha_type,\n'
              '                            shared_memory_wrapper_)) {}\n',
             '                            si_info.alpha_type,\n'
              '                            shared_memory_wrapper_)) {\n'
              '  SetClearedInternal();\n'
              '}\n'),
            ('    std::optional<gfx::BufferUsage> buffer_usage)\n'
              '    : SharedImageBacking(mailbox,\n'
              '                         si_info,\n'
              '                         si_info.format.EstimatedSizeInBytes(s'
              'i_info.size),\n'
              '                         false,\n'
              '                         std::move(buffer_usage)),\n',
             '    std::optional<gfx::BufferUsage> buffer_usage)\n'
              '    : ClearTrackingSharedImageBacking(\n'
              '          mailbox,\n'
              '          si_info,\n'
              '          si_info.format.EstimatedSizeInBytes(si_info.size),\n'
              '          false,\n'
              '          std::move(buffer_usage)),\n'),
            ('}\n'
              '\n'
              'gfx::Rect SharedMemoryImageBacking::ClearedRect() const {\n',
             '  return gfx::Rect(size());\n'
              '}\n'
              '\n'
              'void SharedMemoryImageBacking::SetClearedRect(const gfx::Rect&'
              ' cleared_rect) {}\n',
             '}\n'),
            ('  CHECK(in_fence.is_null());\n',
             '  CHECK(in_fence.is_null());\n'
              '  SetCleared();\n'),
        ],
        'gpu/command_buffer/service/shared_image/shared_memory_image_backing.h': [
            ('  SharedImageBackingType GetType() const override;\n'
              '  gfx::Rect ClearedRect() const override;\n'
              '  void SetClearedRect(const gfx::Rect& cleared_rect) override;'
              '\n',
             '  SharedImageBackingType GetType() const override;\n'),
            ('class GPU_GLES2_EXPORT SharedMemoryImageBacking : public Share'
              'dImageBacking {\n'
              ' public:\n',
             'class GPU_GLES2_EXPORT SharedMemoryImageBacking\n'
              '    : public ClearTrackingSharedImageBacking {\n'
              ' public:\n'),
        ],
    },
    'af60dd4d6b': {
        'gpu/command_buffer/service/webgpu_decoder_impl.cc': [
            ('  Mailbox mailbox = it->second->mailbox();\n'
              '  wgpu::Texture texture = it->second->texture();\n'
              '  DCHECK(texture);\n'
              '  bool is_initialized =\n'
              '      dawn::native::IsTextureSubresourceInitialized(texture.Ge'
              't(), 0, 1, 0, 1);\n',
             '  Mailbox mailbox = it->second->mailbox();\n'
              '  bool is_initialized = it->second->EndAccess();\n'),
            ('    wgpu::Texture texture() const override { return texture_.G'
              'et(); }\n'
              '    Mailbox mailbox() const override { return mailbox_; }\n',
             '    wgpu::Texture texture() const override { return texture_.G'
              'et(); }\n'
              '    Mailbox mailbox() const override { return mailbox_; }\n'
              '    bool EndAccess() override { return false; }\n'),
            ('      texture_.Destroy();\n',
             '      texture_.Destroy();\n'
              '      texture_ = nullptr;\n'
              '      return is_initialized && representation_->IsCleared();\n'),
            ('\n'
              '    ~SharedImageRepresentationAndAccessSkiaFallback() override'
              ' {\n',
             '\n'
              '    ~SharedImageRepresentationAndAccessSkiaFallback() override'
              ' { EndAccess(); }\n'
              '\n'
              '    bool EndAccess() final {\n'
              '      if (!texture_) {\n'
              '        return representation_->IsCleared();\n'
              '      }\n'
              '      bool is_initialized = dawn::native::IsTextureSubresource'
              'Initialized(\n'
              '          texture_.Get(), 0, 1, 0, 1);\n'),
            ('    wgpu::Texture texture() const override { return access_->t'
              'exture(); }\n'
              '    Mailbox mailbox() const override { return representation_-'
              '>mailbox(); }\n',
             '    wgpu::Texture texture() const override { return access_->t'
              'exture(); }\n'
              '    Mailbox mailbox() const override { return representation_-'
              '>mailbox(); }\n'
              '    bool EndAccess() override {\n'
              '      if (!access_) {\n'
              '        return representation_->IsCleared();\n'
              '      }\n'
              '      bool is_initialized = dawn::native::IsTextureSubresource'
              'Initialized(\n'
              '          access_->texture().Get(), 0, 1, 0, 1);\n'
              '      access_.reset();\n'
              '      return is_initialized && representation_->IsCleared();\n'
              '    }\n'),
            ('    virtual wgpu::Texture texture() const = 0;\n'
              '    virtual Mailbox mailbox() const = 0;\n',
             '    virtual wgpu::Texture texture() const = 0;\n'
              '    virtual Mailbox mailbox() const = 0;\n'
              '    virtual bool EndAccess() = 0;\n'),
        ],
        'gpu/ipc/in_process_command_buffer.cc': [
            ('      gr_cache_use.emplace(gr_shader_cache_, kDisplayComposito'
              'rClientId);\n',
             '      gr_cache_use.emplace(gr_shader_cache_, kDisplayComposito'
              'rClientId);\n'
              '    } else if (context_state_) {\n'
              '      context_state_->UseShaderCache(gr_cache_use, kDisplayCom'
              'positorClientId);\n'
              '    }\n'),
            ('    std::optional<raster::GrShaderCache::ScopedCacheUse> gr_ca'
              'che_use;\n'
              '    if (gr_shader_cache_)\n',
             '    std::optional<raster::GrShaderCache::ScopedCacheUse> gr_ca'
              'che_use;\n'
              '    if (gr_shader_cache_) {\n'),
            ('  if (decoder_) {\n',
             '  if (decoder_) {\n'
              '    std::optional<raster::GrShaderCache::ScopedCacheUse> gr_ca'
              'che_use;\n'
              '    if (gr_shader_cache_) {\n'
              '      gr_cache_use.emplace(gr_shader_cache_, kDisplayComposito'
              'rClientId);\n'
              '    } else if (context_state_) {\n'
              '      context_state_->UseShaderCache(gr_cache_use, kDisplayCom'
              'positorClientId);\n'
              '    }\n'),
        ],
    },
    'c69d1ed6be': {
        'content/browser/service_worker/service_worker_version.cc': [
            ('  auto bf_iter = bfcached_controllee_map_.begin();\n'
              '  while (bf_iter != bfcached_controllee_map_.end()) {\n'
              '    ServiceWorkerClient* bf_service_worker_client = bf_iter->s'
              'econd.get();\n'
              '    ++bf_iter;\n'
              '    bf_service_worker_client->NotifyControllerLost();\n'
              '  }\n',
             '  std::vector<std::string> bfcached_client_uuids;\n'
              '  bfcached_client_uuids.reserve(bfcached_controllee_map_.size('
              '));\n'
              '  for (const auto& [client_uuid, client] : bfcached_controllee'
              '_map_) {\n'
              '    bfcached_client_uuids.push_back(client_uuid);\n'
              '  }\n'
              '  for (const std::string& client_uuid : bfcached_client_uuids)'
              ' {\n'
              '    auto it = bfcached_controllee_map_.find(client_uuid);\n'
              '    if (it != bfcached_controllee_map_.end() && it->second) {\n'
              '      it->second->NotifyControllerLost();\n'
              '    }\n'
              '  }\n'),
        ],
    },
    'f0d53d2d1c': {
        'content/browser/service_worker/service_worker_controllee_request_handler.cc': [
            ('              ServiceWorkerMetrics::EventType::SKIP_EMPTY_FETC'
              'H_HANDLER,\n'
              '              reinterpret_cast<uintptr_t>(this)),\n'
              '          base::Milliseconds(GetServiceWorkerForEmptyFetchHand'
              'lerDurationMs()));\n',
             '              ServiceWorkerMetrics::EventType::SKIP_EMPTY_FETC'
              'H_HANDLER,\n'
              '              trace_id),\n'
              '          delay);\n'),
            ('          blink::mojom::WebFeature::kServiceWorkerSkippedForEm'
              'ptyFetchHandler);\n',
             '          blink::mojom::WebFeature::kServiceWorkerSkippedForEm'
              'ptyFetchHandler);\n'
              '      const uintptr_t trace_id = reinterpret_cast<uintptr_t>(t'
              'his);\n'
              '      const base::TimeDelta delay =\n'
              '          base::Milliseconds(GetServiceWorkerForEmptyFetchHand'
              'lerDurationMs());\n'),
            ('        ServiceWorkerVersion::VersionStatusToString(active_ver'
              'sion->status()));\n',
             '        ServiceWorkerVersion::VersionStatusToString(active_ver'
              'sion->status()));\n'
              '    CompleteWithoutLoader();\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  if (registration->is_deleted() ||\n'
              '      active_version != registration->active_version()) {\n'
              '    TRACE_EVENT(\n'
              '        "ServiceWorker",\n'
              '        "ServiceWorkerControlleeRequestHandler::ContinueWithAc'
              'tivatedVersion",\n'
              '        perfetto::Flow::FromPointer(this), "Info",\n'
              '        "Registration is deleted or active version changed");\n'),
            ('  if (active_version->status() == ServiceWorkerVersion::ACTIVA'
              'TING) {\n'
              '    registration->active_version()->RegisterStatusChangeCallba'
              'ck(base::BindOnce(\n',
             '  if (active_version->status() == ServiceWorkerVersion::ACTIVA'
              'TING) {\n'
              '    active_version->RegisterStatusChangeCallback(base::BindOnc'
              'e(\n'),
            ('\n'
              '  DCHECK(active_version->status() == ServiceWorkerVersion::ACT'
              'IVATING ||\n'
              '         active_version->status() == ServiceWorkerVersion::ACT'
              'IVATED)\n'
              '      << ServiceWorkerVersion::VersionStatusToString(active_ve'
              'rsion->status());\n',
             '\n'),
            ('  if (!active_version) {\n'
              '    TRACE_EVENT(\n'
              '        "ServiceWorker",\n'
              '        "ServiceWorkerControlleeRequestHandler::ContinueWithRe'
              'gistration",\n'
              '        perfetto::Flow::FromPointer(this), "Info", "ServiceWor'
              'ker is blocked");\n',
             '  if (!active_version) {\n'
              '    TRACE_EVENT(\n'
              '        "ServiceWorker",\n'
              '        "ServiceWorkerControlleeRequestHandler::ContinueWithRe'
              'gistration",\n'
              '        perfetto::Flow::FromPointer(this), "Info",\n'
              '        active_version ? "Active version is not activating or '
              'activated"\n'
              '                       : "No active version");\n'),
            ('      registration->active_version();\n'
              '  if (!active_version) {\n',
             '      registration->active_version();\n'
              '  if (!active_version ||\n'
              '      (active_version->status() != ServiceWorkerVersion::ACTIV'
              'ATING &&\n'
              '       active_version->status() != ServiceWorkerVersion::ACTIV'
              'ATED)) {\n'),
            ('    registration->ActivateWaitingVersionWhenReady();\n',
             '    registration->ActivateWaitingVersionWhenReady();\n'
              '    if (!weak_this) {\n'
              '      return;\n'
              '    }\n'
              '    if (complete_if_invalidated()) {\n'
              '      return;\n'
              '    }\n'),
            ('        perfetto::Flow::FromPointer(this), "Info", "ServiceWor'
              'ker is blocked");\n'
              '    CompleteWithoutLoader();\n',
             '        perfetto::Flow::FromPointer(this), "Info", "ServiceWor'
              'ker is blocked");\n'
              '    CompleteWithoutLoader();\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  if (complete_if_invalidated()) {\n'),
            ('                                        allow_service_worker);'
              '\n',
             '                                        allow_service_worker);'
              '\n'
              '  if (!weak_this) {\n'
              '    return;\n'
              '  }\n'),
            ('  service_worker_accessed_callback_.Run(registration->scope(),'
              '\n',
             '  base::WeakPtr<ServiceWorkerControlleeRequestHandler> weak_th'
              'is =\n'
              '      weak_factory_.GetWeakPtr();\n'
              '  auto complete_if_invalidated = [&]() {\n'
              '    if (!context_ || !service_worker_client_ || registration->'
              'is_deleted()) {\n'
              '      TRACE_EVENT(\n'
              '          "ServiceWorker",\n'
              '          "ServiceWorkerControlleeRequestHandler::ContinueWith'
              'Registration",\n'
              '          perfetto::Flow::FromPointer(this), "Info",\n'
              '          "Context, container host, or registration invalidate'
              'd");\n'
              '      CompleteWithoutLoader();\n'
              '      return true;\n'
              '    }\n'
              '    return false;\n'
              '  };\n'
              '\n'
              '  service_worker_accessed_callback_.Run(registration->scope(),'
              '\n'),
        ],
        'content/browser/service_worker/service_worker_registration.cc': [
            ('  activating_version->SetStatus(ServiceWorkerVersion::ACTIVATE'
              'D);\n',
             '  activating_version->SetStatus(ServiceWorkerVersion::ACTIVATE'
              'D);\n'
              '  if (!context_ || is_deleted() ||\n'
              '      active_version() != activating_version.get() ||\n'
              '      activating_version->status() != ServiceWorkerVersion::AC'
              'TIVATED) {\n'
              '    return;\n'
              '  }\n'),
            ('    return;\n'
              '  DCHECK_EQ(ServiceWorkerVersion::ACTIVATING, activating_versi'
              'on->status());\n',
             '    return;\n'
              '  }\n'),
            ('    return;\n'
              '  if (active_version() != activating_version.get())\n',
             '    return;\n'
              '  }\n'
              '  if (active_version() != activating_version.get() ||\n'
              '      activating_version->status() != ServiceWorkerVersion::AC'
              'TIVATING) {\n'),
            ('    scoped_refptr<ServiceWorkerVersion> activating_version) {\n'
              '  if (!context_)\n',
             '    scoped_refptr<ServiceWorkerVersion> activating_version) {\n'
              '  if (!context_ || is_uninstalled()) {\n'),
            ('  in_activate_waiting_version_ = false;\n'
              '  if (delay) {\n',
             '  in_activate_reset.reset();\n'
              '  if (delay) {\n'),
            ('\n'
              '  in_activate_waiting_version_ = true;\n',
             '\n'
              '  std::optional<base::AutoReset<bool>> in_activate_reset(\n'
              '      std::in_place, &in_activate_waiting_version_, true);\n'),
            ('  DCHECK(IsReadyToActivate());\n',
             '  DCHECK(IsReadyToActivate());\n'
              '\n'
              '  scoped_refptr<ServiceWorkerRegistration> protect(this);\n'
              '\n'),
            ('#include "base/byte_size.h"\n',
             '#include "base/auto_reset.h"\n'
              '#include "base/byte_size.h"\n'),
            ('#include <utility>\n',
             '#include <optional>\n'
              '#include <utility>\n'),
        ],
        'content/browser/service_worker/service_worker_version.cc': [
            ('  } else if (status == ACTIVATED) {\n',
             '  } else if (status == ACTIVATED) {\n'
              '    if (status_ != ACTIVATED || !context_) {\n'
              '      return;\n'
              '    }\n'
              '    scoped_refptr<ServiceWorkerRegistration> live_registration'
              ' =\n'
              '        context_->GetLiveRegistration(registration_id_);\n'
              '    if (!live_registration || live_registration->is_deleted())'
              ' {\n'
              '      return;\n'
              '    }\n'),
            ('  if (status == INSTALLED) {\n'
              '    embedded_worker_->OnWorkerVersionInstalled();\n',
             '  if (status == INSTALLED) {\n'
              '    if (status_ != REDUNDANT) {\n'
              '      embedded_worker_->OnWorkerVersionInstalled();\n'
              '    }\n'),
            ('  status_ = status;\n',
             '  scoped_refptr<ServiceWorkerVersion> protect(this);\n'
              '\n'
              '  status_ = status;\n'),
        ],
    },
    'dd20b9fcde': {
        'content/browser/preloading/prerender/prerender_host_registry.cc': [
            ('                  PrerenderFinalStatus::kOtherPrerenderedPageA'
              'ctivated));\n'
              '  pending_prerenders_.clear();\n',
             '                  PrerenderFinalStatus::kOtherPrerenderedPageA'
              'ctivated));\n'
              '  if (!weak_this) {\n'
              '    return false;\n'
              '  }\n'),
            ('  CancelHosts(cancelled_prerenders,\n',
             '  base::WeakPtr<PrerenderHostRegistry> weak_this = weak_factor'
              'y_.GetWeakPtr();\n'
              '  pending_prerenders_.clear();\n'
              '  CancelHosts(cancelled_prerenders,\n'),
            ('  std::unique_ptr<PrerenderHost> host =\n'
              '      std::move(prerender_host_by_id_[expected_host_id]);\n'
              '  prerender_host_by_id_.erase(expected_host_id);\n'
              '  RemoveFromArrivalOrderQueues(expected_host_id);\n',
             '  std::unique_ptr<PrerenderHost> host = std::move(it->second);'
              '\n'
              '  prerender_host_by_id_.erase(it);\n'
              '  RemoveFromArrivalOrderQueues(expected_host_id);\n'),
            ('  auto& prerender_frame_tree = host_ref.GetPrerenderFrameTree('
              ');\n'
              '  if (prerender_frame_tree.root()->HasNavigation()) {\n',
             '  auto& prerender_frame_tree = it->second->GetPrerenderFrameTr'
              'ee();\n'
              '  if (prerender_frame_tree.root()->HasNavigation()) {\n'),
            ('\n'
              '  if (!CanNavigationActivateHost(navigation_request, host_ref)'
              ') {\n',
             '\n'
              '  base::WeakPtr<PrerenderHostRegistry> weak_this = weak_factor'
              'y_.GetWeakPtr();\n'
              '  base::WeakPtr<NavigationRequest> weak_navigation_request =\n'
              '      navigation_request.GetWeakPtr();\n'
              '  if (!CanNavigationActivateHost(navigation_request, host_ref)'
              ' || !weak_this ||\n'
              '      !weak_navigation_request) {\n'
              '    return std::nullopt;\n'
              '  }\n'
              '\n'
              '  it = prerender_host_by_id_.find(expected_host_id);\n'
              '  if (it == prerender_host_by_id_.end()) {\n'),
            ('\n'
              '  return CanNavigationActivateHost(navigation_request, *host)\n'
              '             ? host->prerender_host_id()\n'
              '             : PrerenderHostId();\n',
             '\n'
              '  base::WeakPtr<PrerenderHostRegistry> weak_this = weak_factor'
              'y_.GetWeakPtr();\n'
              '  base::WeakPtr<NavigationRequest> weak_navigation_request =\n'
              '      navigation_request.GetWeakPtr();\n'
              '  if (!CanNavigationActivateHost(navigation_request, *host) ||'
              ' !weak_this ||\n'
              '      !weak_navigation_request || !prerender_host_by_id_.conta'
              'ins(host_id)) {\n'
              '    return PrerenderHostId();\n'
              '  }\n'
              '  return host_id;\n'),
            ('  if (!host->GetInitialNavigationId().has_value()) {\n'
              '    CancelHost(host->prerender_host_id(),\n'
              '               PrerenderFinalStatus::kActivatedBeforeStarted);'
              '\n',
             '  if (!host->GetInitialNavigationId().has_value()) {\n'
              '    CancelHost(host_id, PrerenderFinalStatus::kActivatedBefore'
              'Started);\n'),
            ('  if (!host) {\n'
              '    return PrerenderHostId();\n'
              '  }\n',
             '  if (!host) {\n'
              '    return PrerenderHostId();\n'
              '  }\n'
              '  const PrerenderHostId host_id = host->prerender_host_id();\n'),
            ('      cancelled_ids.insert(host_id);\n',
             '      cancelled_ids.insert(host_id);\n'
              '    }\n'
              '    if (!weak_this) {\n'
              '      return cancelled_ids;\n'),
            ('  std::set<PrerenderHostId> cancelled_ids;\n',
             '  std::set<PrerenderHostId> cancelled_ids;\n'
              '  base::WeakPtr<PrerenderHostRegistry> weak_this = weak_factor'
              'y_.GetWeakPtr();\n'),
            ('#include "base/functional/bind.h"\n',
             '#include "base/functional/bind.h"\n'
              '#include "base/memory/weak_ptr.h"\n'),
        ],
        'content/browser/preloading/prerender/prerender_host_registry.h': [
            ('  PrerenderHostId FindPotentialHostToActivate(\n'
              '      NavigationRequest& navigation_request);\n'
              '\n',
             '  std::optional<ReservedPrerenderHostInfo> ReserveHostToActiva'
              'te(\n',
             '  PrerenderHostId FindPotentialHostToActivate(\n'
              '      NavigationRequest& navigation_request);\n'
              '\n'
              '  std::optional<ReservedPrerenderHostInfo> ReserveHostToActiva'
              'te(\n'),
            ('  void CancelAllHosts(PrerenderFinalStatus final_status);\n'
              '\n',
             '  PrerenderHostId FindPotentialHostToActivate(\n',
             '  void CancelAllHosts(PrerenderFinalStatus final_status);\n'
              '\n'
              '  PrerenderHostId FindPotentialHostToActivate(\n'),
        ],
        'content/browser/renderer_host/navigation_request.cc': [
            ('          *this, candidate_prerender_host_id.value());\n'
              '  if (!this_ptr) {\n',
             '          *this, candidate_prerender_host_id.value());\n'
              '  if (!this_ptr) {\n'
              '    CHECK(!reserved_prerender_host_info.has_value());\n'),
            ('  CHECK(!reserved_prerender_host_info_.has_value());\n'
              '\n',
             '  base::WeakPtr<NavigationRequest> this_ptr(weak_factory_.GetW'
              'eakPtr());\n'
              '  std::optional<ReservedPrerenderHostInfo> reserved_prerender_'
              'host_info =\n'
              '      GetPrerenderHostRegistry().ReserveHostToActivate(\n'
              '          *this, candidate_prerender_host_id.value());\n'
              '  if (!this_ptr) {\n',
             '  CHECK(!reserved_prerender_host_info_.has_value());\n'
              '\n'
              '  base::WeakPtr<NavigationRequest> this_ptr(weak_factory_.GetW'
              'eakPtr());\n'
              '  std::optional<ReservedPrerenderHostInfo> reserved_prerender_'
              'host_info =\n'
              '      GetPrerenderHostRegistry().ReserveHostToActivate(\n'
              '          *this, candidate_prerender_host_id.value());\n'
              '  if (!this_ptr) {\n'),
            ('      GetPrerenderHostRegistry().FindPotentialHostToActivate(*'
              'this);\n',
             '      GetPrerenderHostRegistry().FindPotentialHostToActivate(*'
              'this);\n'
              '  if (!weak_self) {\n'
              '    CHECK(candidate_prerender_host_id.is_null());\n'
              '    return false;\n'
              '  }\n'),
            ('  PrerenderHostId candidate_prerender_host_id =\n',
             '  base::WeakPtr<NavigationRequest> weak_self = weak_factory_.G'
              'etWeakPtr();\n'
              '  PrerenderHostId candidate_prerender_host_id =\n'),
        ],
    },
    'b463f60c58': {
        'content/browser/picture_in_picture/picture_in_picture_service_impl.cc': [
            ('      std::move(immersive_options), &session_remote, &window_s'
              'ize);\n',
             '      std::move(immersive_options), &session_remote, &window_s'
              'ize);\n'
              '  if (!weak_this) {\n'
              '    return;\n'
              '  }\n'),
            ('  auto result = GetController().StartSession(\n',
             '  base::WeakPtr<PictureInPictureServiceImpl> weak_this =\n'
              '      weak_factory_.GetWeakPtr();\n'
              '  auto result = GetController().StartSession(\n'),
            ('void PictureInPictureServiceImpl::StartSessionInternal(\n',
             'base::WeakPtr<PictureInPictureServiceImpl>\n'
              'PictureInPictureServiceImpl::GetWeakPtr() {\n'
              '  return weak_factory_.GetWeakPtr();\n'
              '}\n'
              '\n'
              'void PictureInPictureServiceImpl::StartSessionInternal(\n'),
            ('bool IsFrameActive(RenderFrameHost& rfh) {\n'
              '  return !rfh.IsInactiveAndDisallowActivation(\n'
              '      DisallowActivationReasonId::kPictureInPictureService);\n',
             'bool IsFrameActive(RenderFrameHost& rfh) {\n'
              '  auto& rfh_impl = static_cast<RenderFrameHostImpl&>(rfh);\n'
              '  if (rfh_impl.IsInactiveAndDisallowActivation(\n'
              '          DisallowActivationReasonId::kPictureInPictureService'
              ')) {\n'
              '    return false;\n'
              '  }\n'
              '\n'
              '  if (!rfh_impl.IsActive() || !rfh_impl.IsRenderFrameLive() ||'
              '\n'
              '      rfh_impl.GetMainFrame()->document_associated_data().is_d'
              'iscarded() ||\n'
              '      rfh_impl.GetOutermostMainFrame()\n'
              '          ->document_associated_data()\n'
              '          .is_discarded()) {\n'
              '    return false;\n'
              '  }\n'
              '\n'
              '  WebContents* web_contents = WebContents::FromRenderFrameHost'
              '(&rfh);\n'
              '  return web_contents && !web_contents->IsBeingDestroyed();\n'),
            ('#include "content/browser/picture_in_picture/video_picture_in_'
              'picture_window_controller_impl.h"\n',
             '#include "content/browser/picture_in_picture/video_picture_in_'
              'picture_window_controller_impl.h"\n'
              '#include "content/browser/renderer_host/document_associated_da'
              'ta.h"\n'),
            ('#include "base/functional/bind.h"\n',
             '#include "base/functional/bind.h"\n'
              '#include "base/memory/weak_ptr.h"\n'),
        ],
        'content/browser/picture_in_picture/picture_in_picture_service_impl.h': [
            ('      immersive_confirmation_weak_factory_{this};\n',
             '      immersive_confirmation_weak_factory_{this};\n'
              '\n'
              '  base::WeakPtrFactory<PictureInPictureServiceImpl> weak_facto'
              'ry_{this};\n'),
            (' private:\n',
             '  base::WeakPtr<PictureInPictureServiceImpl> GetWeakPtr();\n'
              '\n'
              ' private:\n'),
        ],
        'content/browser/picture_in_picture/video_picture_in_picture_window_controller_impl.cc': [
            ('    std::move(on_window_created_notify_observers_callback_).Ru'
              'n();\n',
             '    std::move(on_window_created_notify_observers_callback_).Ru'
              'n();\n'
              '    if (is_session_invalidated()) {\n'
              '      return PictureInPictureResult::kNotSupported;\n'
              '    }\n'),
            ('  Show();\n',
             '  Show();\n'
              '  if (is_session_invalidated()) {\n'
              '    return PictureInPictureResult::kNotSupported;\n'
              '  }\n'),
            ('  }\n'
              '  DCHECK(window_) << "Picture in Picture requires a valid wind'
              'ow.";\n',
             '  }\n'),
            ('            this);\n',
             '            this);\n'
              '    if (is_session_invalidated(/*require_window=*/false)) {\n'
              '      return PictureInPictureResult::kNotSupported;\n'
              '    }\n'
              '    if (!window) {\n'
              '      is_immersive_ = false;\n'
              '      on_window_created_notify_observers_callback_.Reset();\n'
              '      active_session_->Shutdown();\n'
              '      if (weak_web_contents && active_session_.get() == expect'
              'ed_session) {\n'
              '        active_session_ = nullptr;\n'
              '      }\n'
              '      *session_remote = mojo::NullRemote();\n'
              '      *window_size = gfx::Size();\n'
              '      return PictureInPictureResult::kNotSupported;\n'
              '    }\n'
              '    window_ = std::move(window);\n'),
            ('  if (!window_) {\n'
              '    window_ =\n',
             '  if (!window_) {\n'
              '    auto window =\n'),
            ('      session_remote->InitWithNewPipeAndPassReceiver(), std::m'
              'ove(observer));\n',
             '      session_remote->InitWithNewPipeAndPassReceiver(), std::m'
              'ove(observer));\n'
              '  const PictureInPictureSession* const expected_session = acti'
              've_session_.get();\n'
              '\n'
              '  auto is_session_invalidated = [&](bool require_window = true'
              ') {\n'
              '    if (!weak_web_contents || web_contents()->IsBeingDestroyed'
              '() ||\n'
              '        !weak_service || active_session_.get() != expected_ses'
              'sion ||\n'
              '        (require_window && !window_)) {\n'
              '      if (weak_web_contents && !active_session_) {\n'
              '        on_window_created_notify_observers_callback_.Reset();\n'
              '      }\n'
              '      *session_remote = mojo::NullRemote();\n'
              '      *window_size = gfx::Size();\n'
              '      return true;\n'
              '    }\n'
              '    return false;\n'
              '  };\n'),
            ('  if (result != PictureInPictureResult::kSuccess) {\n'
              '    is_immersive_ = false;\n',
             '  if (result != PictureInPictureResult::kSuccess) {\n'
              '    if (!active_session_) {\n'
              '      is_immersive_ = false;\n'
              '    } else if (active_session_.get() == previous_session) {\n'
              '      is_immersive_ = was_immersive;\n'
              '    }\n'),
            ('    if (!weak_web_contents) {\n',
             '    if (!weak_web_contents) {\n'
              '      return PictureInPictureResult::kNotSupported;\n'
              '    }\n'
              '    if (!weak_service || web_contents()->IsBeingDestroyed()) {'
              '\n'
              '      if (!active_session_) {\n'
              '        is_immersive_ = false;\n'
              '        on_window_created_notify_observers_callback_.Reset();\n'
              '        if (result == PictureInPictureResult::kSuccess &&\n'
              '            !web_contents()->IsBeingDestroyed()) {\n'
              '          GetWebContentsImpl()->ExitPictureInPicture();\n'
              '        }\n'
              '      } else if (active_session_.get() == previous_session) {\n'
              '        is_immersive_ = was_immersive;\n'
              '      }\n'),
            ('                                 : delegate->IsPictureInPictur'
              'eEnabled())) {\n'
              '    base::WeakPtr<WebContents> weak_web_contents = web_content'
              's()->GetWeakPtr();\n',
             '                                 : delegate->IsPictureInPictur'
              'eEnabled())) {\n'),
            ('  is_immersive_ = immersive_options.has_value();\n',
             '  const bool was_immersive = is_immersive_;\n'
              '  const PictureInPictureSession* const previous_session = acti'
              've_session_.get();\n'
              '  base::WeakPtr<WebContents> weak_web_contents = web_contents('
              ')->GetWeakPtr();\n'
              '  base::WeakPtr<PictureInPictureServiceImpl> weak_service =\n'
              '      service->GetWeakPtr();\n'
              '\n'
              '  is_immersive_ = immersive_options.has_value();\n'),
            ('  window_->ShowInactive();\n',
             '  window_->ShowInactive();\n'
              '  if (!weak_web_contents || web_contents()->IsBeingDestroyed()'
              ' ||\n'
              '      !active_session_ || !window_) {\n'
              '    return;\n'
              '  }\n'),
            ('  window_->ShowInactive();\n',
             '  base::WeakPtr<WebContents> weak_web_contents = web_contents('
              ')->GetWeakPtr();\n'
              '  window_->ShowInactive();\n'),
            ('#include "media/base/media_switches.h"\n',
             '#include "media/base/media_switches.h"\n'
              '#include "mojo/public/cpp/bindings/pending_remote.h"\n'),
            ('#include "content/browser/picture_in_picture/document_picture_'
              'in_picture_window_controller_impl.h"\n',
             '#include "content/browser/picture_in_picture/document_picture_'
              'in_picture_window_controller_impl.h"\n'
              '#include "content/browser/picture_in_picture/picture_in_pictur'
              'e_service_impl.h"\n'),
        ],
    },
    '150a163542': {
        'services/network/host_resolver.cc': [
            ('  std::move(connection_shutdown_callback_).Run(this);\n'
              '}\n'
              '\n',
             '  std::move(connection_shutdown_callback_).Run(this);\n'
              '}\n'
              '\n'
              'void HostResolver::ClearRequests() {\n'
              '  while (!requests_.empty()) {\n'
              '    auto request_to_delete = requests_.extract(requests_.begin'
              '());\n'
              '  }\n'
              '}\n'
              '\n'),
            ('\n'
              '  requests_.clear();\n',
             '\n'
              '  ClearRequests();\n'),
            ('  CHECK(found_request != requests_.end());\n'
              '  requests_.erase(found_request);\n',
             '  CHECK(found_request != requests_.end());\n'
              '  auto request_to_delete = requests_.extract(found_request);\n'),
            ('  receiver_.reset();\n',
             '  receiver_.reset();\n'
              '  ClearRequests();\n'),
            ('#include <optional>\n',
             '#include <memory>\n'
              '#include <optional>\n'),
        ],
        'services/network/host_resolver.h': [
            ('  void OnConnectionError();\n',
             '  void OnConnectionError();\n'
              '  void ClearRequests();\n'),
        ],
    },
    '4c89c303e4': {
        'media/mojo/clients/mojo_renderer.cc': [
            ('  if (cdm_attached_cb_)\n',
             '  if (track_change_cb_) {\n'
              '    std::move(track_change_cb_).Run();\n'
              '  }\n'
              '\n'
              '  if (cdm_attached_cb_)\n'),
            ('  }\n'
              '  if (!encountered_error_ && remote_renderer_.is_bound()) {\n'
              '    StartPlayingFrom(time);\n'
              '  }\n'
              '  std::move(change_completed_cb).Run();\n',
             '  }\n'
              '  std::move(track_change_cb_).Run();\n'),
            ('\n'
              'void MojoRenderer::OnFlushedForTrackChange(\n'
              '    DemuxerStream::Type track_type,\n'
              '    DemuxerStream* enabled_track,\n'
              '    base::TimeDelta time,\n'
              '    base::OnceClosure change_completed_cb) {\n'
              '  for (const auto& mojo_stream : streams_) {\n'
              '    if (mojo_stream->type() == track_type) {\n'
              '      mojo_stream->SetStream(enabled_track);\n'
              '      break;\n',
             '\n'
              'void MojoRenderer::OnFlushedForTrackChange(DemuxerStream::Type'
              ' track_type,\n'
              '                                           DemuxerStream* enab'
              'led_track,\n'
              '                                           base::TimeDelta tim'
              'e) {\n'
              '  DVLOG(1) << __func__;\n'
              '  CHECK(task_runner_->RunsTasksInCurrentSequence());\n'
              '  CHECK(track_change_cb_);\n'
              '\n'
              '  if (!encountered_error_) {\n'
              '    for (const auto& mojo_stream : streams_) {\n'
              '      if (mojo_stream && mojo_stream->type() == track_type) {\n'
              '        mojo_stream->SetStream(enabled_track);\n'
              '        break;\n'
              '      }\n'
              '    }\n'
              '    if (remote_renderer_.is_bound()) {\n'
              '      StartPlayingFrom(time);\n'),
            ('  target_mojo_stream->PrepareForTrackChange();\n'
              '  Flush(base::BindOnce(&MojoRenderer::OnFlushedForTrackChange,'
              '\n'
              '                       base::Unretained(this), track_type,\n'
              '                       base::Unretained(enabled_track), GetMed'
              'iaTime(),\n'
              '                       std::move(change_completed_cb)));\n',
             '  target_mojo_stream->PrepareForTrackChange();\n'
              '  {\n'
              '    base::AutoLock auto_lock(lock_);\n'
              '    if (media_time_interpolator_.interpolating()) {\n'
              '      media_time_interpolator_.StopInterpolating();\n'
              '    }\n'
              '  }\n'
              '\n'
              '  track_change_cb_ = std::move(change_completed_cb);\n'
              '  remote_renderer_->Flush(base::BindOnce(\n'
              '      &MojoRenderer::OnFlushedForTrackChange, base::Unretained'
              '(this),\n'
              '      track_type, base::Unretained(enabled_track), GetMediaTim'
              'e()));\n'),
            ('  target_mojo_stream->PrepareForTrackChange();\n',
             '  CHECK(!flush_cb_);\n'
              '  CHECK(!track_change_cb_);\n'
              '\n'
              '  target_mojo_stream->PrepareForTrackChange();\n'),
            ('  for (const auto& mojo_stream : streams_) {\n'
              '    if (mojo_stream->type() == track_type) {\n',
             '  for (const auto& mojo_stream : streams_) {\n'
              '    if (mojo_stream && mojo_stream->type() == track_type) {\n'),
            ('  MojoDemuxerStreamImpl* target_mojo_stream = nullptr;\n',
             '  if (encountered_error_ || !remote_renderer_.is_bound()) {\n'
              '    std::move(change_completed_cb).Run();\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  MojoDemuxerStreamImpl* target_mojo_stream = nullptr;\n'),
            ('  DCHECK(!flush_cb_);\n',
             '  DCHECK(!flush_cb_);\n'
              '  CHECK(!track_change_cb_);\n'),
            ('#include "base/feature_list.h"\n',
             '#include "base/check.h"\n'
              '#include "base/feature_list.h"\n'),
        ],
        'media/mojo/clients/mojo_renderer.h': [
            ('  base::OnceClosure flush_cb_;\n',
             '  base::OnceClosure flush_cb_;\n'
              '  base::OnceClosure track_change_cb_;\n'),
            ('                               DemuxerStream* enabled_track,\n'
              '                               base::TimeDelta time,\n'
              '                               base::OnceClosure change_comple'
              'ted_cb);\n',
             '                               DemuxerStream* enabled_track,\n'
              '                               base::TimeDelta time);\n'),
        ],
    },
    'a1e52d7212': {
        'third_party/blink/renderer/core/messaging/message_port.cc': [
            ('  msg.user_activation = PostMessageHelper::CreateUserActivatio'
              'nSnapshot(\n',
             '\n'
              '  if (!IsEntangled()) {\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  msg.user_activation = PostMessageHelper::CreateUserActivatio'
              'nSnapshot(\n'),
        ],
        'third_party/blink/renderer/core/workers/dedicated_worker.cc': [
            ('  transferable_message.user_activation =\n',
             '\n'
              '  if (!GetExecutionContext()) {\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  transferable_message.sender_origin =\n'
              '      GetExecutionContext()->GetSecurityOrigin()->IsolatedCopy'
              '();\n'
              '  transferable_message.user_activation =\n'),
            ('  transferable_message.message = serialized_message;\n'
              '  transferable_message.sender_origin =\n'
              '      GetExecutionContext()->GetSecurityOrigin()->IsolatedCopy'
              '();\n',
             '  transferable_message.message = serialized_message;\n'),
        ],
        'third_party/blink/renderer/modules/service_worker/service_worker.cc': [
            ('    return;\n'
              '\n',
             '    return;\n'
              '\n'
              '  if (!GetExecutionContext()) {\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  msg.sender_origin =\n'
              '      GetExecutionContext()->GetSecurityOrigin()->IsolatedCopy'
              '();\n'
              '\n'),
            ('  msg.message = serialized_message;\n'
              '  msg.sender_origin =\n'
              '      GetExecutionContext()->GetSecurityOrigin()->IsolatedCopy'
              '();\n',
             '  msg.message = serialized_message;\n'),
        ],
    },
    'f968707932': {
        'third_party/blink/renderer/platform/graphics/filters/fe_displacement_map.cc': [
            ('      InputEffect(1), OperatingInterpolationSpace());\n',
             '      InputEffect(1), OperatingInterpolationSpace());\n'
              '  const SourceGraphic* source = GetFilter()->GetSourceGraphic('
              ');\n'
              '  if (source->OriginTainted() || source->ContainsBackdrop()) {'
              '\n'
              '    displ = sk_make_sp<ComposePaintFilter>(\n'
              '        std::move(displ),\n'
              '        sk_make_sp<XfermodePaintFilter>(SkBlendMode::kClear, n'
              'ullptr, nullptr));\n'
              '  }\n'),
            ('#include "third_party/blink/renderer/platform/graphics/filters'
              '/paint_filter_builder.h"\n',
             '#include "third_party/blink/renderer/platform/graphics/filters'
              '/paint_filter_builder.h"\n'
              '#include "third_party/blink/renderer/platform/graphics/filters'
              '/source_graphic.h"\n'),
        ],
    },
    'd9756203d0': {
        'media/gfx/paint_canvas_video_renderer.cc': [
            ('  if (params.acquire_texture_backing && cache_->texture_backin'
              'g) {\n',
             '  if (params.is_read_back_disallowed) {\n'
              '    image = cc::PaintImageBuilder::WithCopy(image)\n'
              '                .set_is_read_back_disallowed(true)\n'
              '                .TakePaintImage();\n'
              '  }\n'
              '\n'
              '  if (params.acquire_texture_backing && cache_->texture_backin'
              'g) {\n'),
        ],
        'media/gfx/paint_canvas_video_renderer.h': [
            ('    bool acquire_texture_backing = false;\n',
             '    bool acquire_texture_backing = false;\n'
              '    bool is_read_back_disallowed = false;\n'),
        ],
        'third_party/blink/renderer/modules/mediastream/web_media_player_ms.cc': [
            ('  paint_params.acquire_texture_backing = acquire_texture_backi'
              'ng;\n',
             '  paint_params.acquire_texture_backing = acquire_texture_backi'
              'ng;\n'
              '  paint_params.is_read_back_disallowed = WouldTaintOrigin();\n'),
        ],
        'third_party/blink/renderer/platform/media/web_media_player_impl.cc': [
            ('  paint_params.acquire_texture_backing = acquire_texture_backi'
              'ng;\n',
             '  paint_params.acquire_texture_backing = acquire_texture_backi'
              'ng;\n'
              '  paint_params.is_read_back_disallowed = WouldTaintOrigin();\n'),
        ],
    },
    '613dae95ad': {
        'third_party/blink/renderer/core/css/style_rule_import.cc': [
            ('        cached_style_sheet->GetResponse().IsCorsSameOrigin(),\n'
              '        Referrer(cached_style_sheet->GetResponse().ResponseUrl'
              '(),\n'
              '                 cached_style_sheet->GetReferrerPolicy()),\n',
             '        cached_style_sheet->GetResponse().IsCorsSameOrigin(),\n'
              '        cached_style_sheet->GetReferrer(),\n'),
        ],
        'third_party/blink/renderer/core/dom/processing_instruction.cc': [
            ('        style_resource->GetResponse().IsCorsSameOrigin(),\n'
              '        Referrer(style_resource->GetResponse().ResponseUrl(),\n'
              '                 style_resource->GetReferrerPolicy()),\n'
              '        style_resource->Encoding());\n',
             '        style_resource->GetResponse().IsCorsSameOrigin(),\n'
              '        style_resource->GetReferrer(), style_resource->Encodin'
              'g());\n'),
        ],
        'third_party/blink/renderer/core/html/link_style.cc': [
            ('      cached_style_sheet->GetResponse().IsCorsSameOrigin(),\n'
              '      Referrer(cached_style_sheet->GetResponse().ResponseUrl()'
              ',\n'
              '               cached_style_sheet->GetReferrerPolicy()),\n'
              '      cached_style_sheet->Encoding());\n',
             '      cached_style_sheet->GetResponse().IsCorsSameOrigin(),\n'
              '      cached_style_sheet->GetReferrer(), cached_style_sheet->E'
              'ncoding());\n'),
        ],
        'third_party/blink/renderer/core/loader/resource/css_style_sheet_resource.cc': [
            ('  }\n'
              '  return referrer_policy;\n',
             '  }\n'
              '  const KURL referrer_url =\n'
              '      GetResponse().IsCorsSameOrigin() ? GetResponse().Respons'
              'eUrl() : Url();\n'
              '  return Referrer(referrer_url, referrer_policy);\n'),
            ('\n'
              'network::mojom::ReferrerPolicy CSSStyleSheetResource::GetRefer'
              'rerPolicy()\n'
              '    const {\n',
             '\n'
              'Referrer CSSStyleSheetResource::GetReferrer() const {\n'),
        ],
        'third_party/blink/renderer/core/loader/resource/css_style_sheet_resource.h': [
            ('  void SaveParsedStyleSheet(StyleSheetContents*);\n'
              '  network::mojom::ReferrerPolicy GetReferrerPolicy() const;\n',
             '  void SaveParsedStyleSheet(StyleSheetContents*);\n'
              '  Referrer GetReferrer() const;\n'),
            ('#include "third_party/blink/renderer/platform/loader/fetch/tex'
              't_resource_decoder_options.h"\n',
             '#include "third_party/blink/renderer/platform/loader/fetch/tex'
              't_resource_decoder_options.h"\n'
              '#include "third_party/blink/renderer/platform/weborigin/referr'
              'er.h"\n'),
        ],
    },
    '284568ce54': {
        'services/network/public/cpp/orb/orb_sniffers.cc': [
            ('\n'
              '  data = StripUtf8Bom(data);\n'
              '  SniffingResult has_parser_breaker = MatchesSignature(\n'
              '      data, kScriptBreakingPrefixes, base::CompareCase::SENSIT'
              'IVE);\n',
             '\n'
              '  SniffingResult has_parser_breaker =\n'
              '      MatchesSignature(TrimLeadingWhitespace(StripUtf8Bom(data'
              ')),\n'
              '                       kScriptBreakingPrefixes, base::CompareC'
              'ase::SENSITIVE);\n'),
        ],
        'services/network/public/cpp/orb/orb_sniffers.rs': [
            ('\n'
              '    let data = strip_utf8_bom(data);\n'
              '    match matches_signature(data, SCRIPT_BREAKING_PREFIXES, Co'
              'mpareCase::Sensitive) {\n',
             '\n'
              '    match matches_signature(\n'
              '        strip_utf8_bom(data).trim_ascii_start(),\n'
              '        SCRIPT_BREAKING_PREFIXES,\n'
              '        CompareCase::Sensitive,\n'
              '    ) {\n'),
        ],
    },
    'a08f9e4494': {
        'services/network/cors/cors_url_loader.cc': [
            ('  last_response_url_ = redirect_info.new_url;\n',
             '  should_strip_authorization_on_redirect_ =\n'
              '      request_.mode != mojom::RequestMode::kNavigate &&\n'
              '      (request_.headers.HasHeader(net::HttpRequestHeaders::kAu'
              'thorization) ||\n'
              '       request_.cors_exempt_headers.HasHeader(\n'
              '           net::HttpRequestHeaders::kAuthorization)) &&\n'
              '      !url::IsSameOriginWith(last_response_url_, redirect_info'
              '.new_url) &&\n'
              '      base::FeatureList::IsEnabled(\n'
              '          features::kStripAuthorizationOnCrossOriginRedirect);'
              '\n'
              '  last_response_url_ = redirect_info.new_url;\n'),
            ('  if (ContainsUserAgentHeaderName(headers_update_params.remove'
              'd_headers) &&\n'
              '      !headers_update_params.modified_headers.HasHeader(\n',
             '  if (ContainsHeaderName(headers_update_params.removed_headers'
              ',\n'
              '                         net::HttpRequestHeaders::kUserAgent) '
              '&&\n'
              '      !headers_update_params.modified_headers.HasHeader(\n'),
            ('  for (const auto& name : headers_update_params.removed_header'
              's) {\n',
             '\n'
              '  if (should_strip_authorization &&\n'
              '      !ContainsHeaderName(headers_update_params.removed_header'
              's,\n'
              '                          net::HttpRequestHeaders::kAuthorizat'
              'ion)) {\n'
              '    headers_update_params.removed_headers.push_back(\n'
              '        net::HttpRequestHeaders::kAuthorization);\n'
              '  }\n'
              '  for (const auto& name : headers_update_params.removed_header'
              's) {\n'),
            ('  deferred_redirect_url_.reset();\n',
             '  deferred_redirect_url_.reset();\n'
              '  const bool should_strip_authorization =\n'
              '      std::exchange(should_strip_authorization_on_redirect_, f'
              'alse);\n'),
            ('#include "services/network/url_loader_util.h"\n',
             '#include "services/network/url_loader_util.h"\n'
              '#include "url/origin.h"\n'),
            ('#include "base/debug/crash_logging.h"\n',
             '#include "base/debug/crash_logging.h"\n'
              '#include "base/feature_list.h"\n'),
            ('#include <utility>\n',
             '#include <utility>\n'
              '#include <vector>\n'),
            ('#include <sstream>\n',
             '#include <sstream>\n'
              '#include <string>\n'),
        ],
        'services/network/cors/cors_url_loader.h': [
            ('  std::unique_ptr<GURL> deferred_redirect_url_;\n'
              '\n',
             '  std::unique_ptr<GURL> deferred_redirect_url_;\n'
              '\n'
              '  bool should_strip_authorization_on_redirect_ = false;\n'
              '\n'),
        ],
        'services/network/public/cpp/features.cc': [
            ('BASE_FEATURE(kAvoidCorsURLLoaderRestartOnRedirect,\n',
             'BASE_FEATURE(kStripAuthorizationOnCrossOriginRedirect,\n'
              '             base::FEATURE_ENABLED_BY_DEFAULT);\n'
              '\n'
              'BASE_FEATURE(kAvoidCorsURLLoaderRestartOnRedirect,\n'),
        ],
        'services/network/public/cpp/features.h': [
            ('BASE_DECLARE_FEATURE(kUpdateRequestForCorsRedirect);\n',
             'BASE_DECLARE_FEATURE(kUpdateRequestForCorsRedirect);\n'
              '\n'
              'COMPONENT_EXPORT(NETWORK_CPP_FLAGS_AND_SWITCHES)\n'
              'BASE_DECLARE_FEATURE(kStripAuthorizationOnCrossOriginRedirect)'
              ';\n'),
        ],
        'services/network/public/cpp/header_util.cc': [
            ('\n'
              'bool ContainsUserAgentHeaderName(base::span<const std::string>'
              ' header_names) {\n'
              '  return std::ranges::any_of(header_names, [](const std::strin'
              'g& name) {\n'
              '    return base::EqualsCaseInsensitiveASCII(\n'
              '        name, net::HttpRequestHeaders::kUserAgent);\n'
              '  });\n',
             '\n'
              'bool ContainsHeaderName(base::span<const std::string> header_n'
              'ames,\n'
              '                        std::string_view header_name) {\n'
              '  return std::ranges::any_of(\n'
              '      header_names, [header_name](const std::string& name) {\n'
              '        return base::EqualsCaseInsensitiveASCII(name, header_n'
              'ame);\n'
              '      });\n'),
            ('#include <string>\n',
             '#include <string>\n'
              '#include <string_view>\n'),
        ],
        'services/network/public/cpp/header_util.h': [
            ('COMPONENT_EXPORT(NETWORK_CPP)\n'
              'bool ContainsUserAgentHeaderName(base::span<const std::string>'
              ' header_names);\n',
             'COMPONENT_EXPORT(NETWORK_CPP)\n'
              'bool ContainsHeaderName(base::span<const std::string> header_n'
              'ames,\n'
              '                        std::string_view header_name);\n'),
            ('                            std::string* out_forbidden_header_'
              'name = nullptr);\n'
              '\n',
             'COMPONENT_EXPORT(NETWORK_CPP)\n',
             '                            std::string* out_forbidden_header_'
              'name = nullptr);\n'
              '\n'
              'COMPONENT_EXPORT(NETWORK_CPP)\n'),
        ],
    },
    '0122c40c1c': {
        'services/network/p2p/socket_tcp.cc': [
            ('        !net::IsPortAllowedForScheme(remote_address.ip_address'
              '.port(), "stun");\n'
              '    if (is_restricted_port) {\n',
             '        !net::IsPortAllowedForScheme(remote_address.ip_address'
              '.port(), "stun");\n'
              '    if (is_restricted_port || !IsValidRemoteAddress(remote_add'
              'ress)) {\n'),
            ('          type == P2P_SOCKET_STUN_SSLTCP_CLIENT);\n',
             '          type == P2P_SOCKET_STUN_SSLTCP_CLIENT);\n'
              '}\n'
              '\n'
              'bool IsValidRemoteAddress(const P2PHostAndIPEndPoint& remote_a'
              'ddress) {\n'
              '  if (remote_address.hostname.empty()) {\n'
              '    return !remote_address.ip_address.address().empty();\n'
              '  }\n'
              '  url::CanonHostInfo host_info;\n'
              '  const std::string canonical_host = net::CanonicalizeHostSupp'
              'ortsBareIPV6(\n'
              '      remote_address.hostname, &host_info);\n'
              '  return host_info.IsIPAddress() ||\n'
              '         (host_info.family == url::CanonHostInfo::NEUTRAL &&\n'
              '          net::IsCanonicalizedHostCompliant(canonical_host));\n'),
            ('#include "url/gurl.h"\n',
             '#include "url/gurl.h"\n'
              '#include "url/url_canon.h"\n'),
            ('#include "net/base/port_util.h"\n',
             '#include "net/base/port_util.h"\n'
              '#include "net/base/url_util.h"\n'),
            ('#include <utility>\n',
             '#include <string>\n'
              '#include <utility>\n'),
        ],
    },
    '0d6ec99bf7': {
        'content/browser/renderer_host/ipc_utils.cc': [
            ('  if (!IsValidRendererDisposition(params.disposition)) {\n'
              '    bad_message::ReceivedBadMessage(\n',
             '  if (!kValidCreateNewWindowDispositions.Has(params.dispositio'
              'n)) {\n'
              '    bad_message::ReceivedBadMessage(\n'),
            ('  if (!IsValidRendererDisposition(params->disposition)) {\n'
              '    bad_message::ReceivedBadMessage(\n',
             '  if (!kValidOpenURLDispositions.Has(params->disposition)) {\n'
              '    bad_message::ReceivedBadMessage(\n'),
            ('namespace {\n'
              '\n',
             '      return false;\n'
              '  }\n'
              '}\n',
             'namespace {\n'
              '\n'
              'using DispositionSet = base::EnumSet<ui::mojom::WindowOpenDisp'
              'osition>;\n'
              '\n'
              '\n'
              'constexpr DispositionSet kValidCreateNewWindowDispositions = {'
              '\n'
              '    ui::mojom::WindowOpenDisposition::kNewForegroundTab,\n'
              '    ui::mojom::WindowOpenDisposition::kNewBackgroundTab,\n'
              '    ui::mojom::WindowOpenDisposition::kNewPopup,\n'
              '    ui::mojom::WindowOpenDisposition::kNewWindow,\n'
              '    ui::mojom::WindowOpenDisposition::kNewPictureInPicture,\n'
              '    ui::mojom::WindowOpenDisposition::kNewSplitView,\n'
              '};\n'
              '\n'
              'constexpr DispositionSet kValidOpenURLDispositions = base::Uni'
              'on(\n'
              '    kValidCreateNewWindowDispositions,\n'
              '    DispositionSet({ui::mojom::WindowOpenDisposition::kCurrent'
              'Tab,\n'
              '                    ui::mojom::WindowOpenDisposition::kSaveToD'
              'isk}));\n'),
            ('#include "base/debug/crash_logging.h"\n',
             '#include "base/containers/enum_set.h"\n'
              '#include "base/debug/crash_logging.h"\n'),
        ],
        'content/browser/renderer_host/ipc_utils.h': [
            ('bool VerifyOpenURLParams(RenderFrameHostImpl* current_rfh,\n'
              '                         RenderProcessHost* process,\n'
              '                         const blink::mojom::OpenURLParamsPtr&'
              ' params,\n'
              '                         GURL* out_validated_url,\n'
              '                         scoped_refptr<network::SharedURLLoade'
              'rFactory>*\n'
              '                             out_blob_url_loader_factory);\n'
              '\n',
             'CONTENT_EXPORT bool VerifyOpenURLParams(\n'
              '    RenderFrameHostImpl* current_rfh,\n'
              '    RenderProcessHost* process,\n'
              '    const blink::mojom::OpenURLParamsPtr& params,\n'
              '    GURL* out_validated_url,\n'
              '    scoped_refptr<network::SharedURLLoaderFactory>*\n'
              '        out_blob_url_loader_factory);\n'
              '\n'),
        ],
    },
    'c0b903ad9e': {
        'components/services/storage/dom_storage/session_storage_impl.cc': [
            ('  }\n'
              '\n'
              '  CHECK_EQ(connection_state_, CONNECTION_FINISHED);\n',
             '  }\n'),
            ('      return;\n'
              '    }\n'
              '  }\n'
              '\n',
             '      return;\n'
              '    }\n'
              '    return;\n'
              '  }\n'
              '\n'),
            ('  auto it = namespaces_.find(new_namespace_id);\n'
              '  if (it != namespaces_.end()) {\n'
              '    found = true;\n'
              '    if (it->second->IsPopulated()) {\n',
             '      receiver_.ReportBadMessage("Cannot clone to already popu'
              'lated namespace");\n'
              '      return;\n',
             '  auto it = namespaces_.find(new_namespace_id);\n'
              '  const bool found = it != namespaces_.end();\n'
              '  if ((found && it->second->IsPopulated()) ||\n'
              '      source_namespace_id == new_namespace_id ||\n'
              '      HasExistingMetadata(metadata_, new_namespace_id)) {\n'
              '    if (mojo::IsInMessageDispatch()) {\n'
              '      mojo::ReportBadMessage("Cannot clone to already populate'
              'd namespace");\n'),
            ('    const SessionStorageNamespaceImpl::StorageKeyAreas& clone_'
              'from_areas) {\n'
              '  bool found = false;\n',
             '    const SessionStorageNamespaceImpl::StorageKeyAreas& clone_'
              'from_areas) {\n'
              '  CHECK_EQ(connection_state_, CONNECTION_FINISHED);\n'
              '\n'),
            ('  if (namespaces_.find(clone_to_namespace_id) != namespaces_.e'
              'nd()) {\n',
             '    DCHECK_NE(clone_type, mojom::SessionStorageCloneType::kImm'
              'ediate);\n',
             '  if (namespaces_.find(clone_to_namespace_id) != namespaces_.e'
              'nd()) {\n'),
            ('\n'
              '  if (namespaces_.find(clone_to_namespace_id) != namespaces_.e'
              'nd()) {\n',
             '\n'
              '  const bool clone_to_exists = namespaces_.contains(clone_to_n'
              'amespace_id);\n'
              '  if (clone_from_namespace_id == clone_to_namespace_id ||\n'
              '      (clone_to_exists\n'
              '           ? clone_type == mojom::SessionStorageCloneType::kIm'
              'mediate\n'
              '           : HasExistingMetadata(metadata_, clone_to_namespace'
              '_id))) {\n'
              '    if (mojo::IsInMessageDispatch()) {\n'
              '      receiver_.ReportBadMessage("Cannot clone to already popu'
              'lated namespace");\n'
              '    }\n'
              '    return;\n'
              '  }\n'
              '\n'
              '  if (clone_to_exists) {\n'),
            ('#endif\n',
             '#endif\n'
              '\n'
              'bool HasExistingMetadata(const SessionStorageMetadata& metadat'
              'a,\n'
              '                         const std::string& namespace_id) {\n'
              '  auto it = metadata.namespace_storage_key_map().find(namespac'
              'e_id);\n'
              '  return it != metadata.namespace_storage_key_map().end() &&\n'
              '         !it->second.empty();\n'
              '}\n'),
            ('#include "mojo/public/cpp/bindings/callback_helpers.h"\n',
             '#include "mojo/public/cpp/bindings/callback_helpers.h"\n'
              '#include "mojo/public/cpp/bindings/message.h"\n'),
        ],
        'components/services/storage/dom_storage/session_storage_metadata.cc': [
            ('  for (const auto& storage_key_map_pair : source_storage_keys)'
              ' {\n'
              '    destination_storage_keys.emplace(\n'
              '        std::piecewise_construct,\n'
              '        std::forward_as_tuple(storage_key_map_pair.first),\n'
              '        std::forward_as_tuple(storage_key_map_pair.second));\n',
             '  for (const auto& storage_key_map_pair : source_storage_keys)'
              ' {\n'
              '    CHECK(destination_storage_keys\n'
              '              .emplace(std::piecewise_construct,\n'
              '                       std::forward_as_tuple(storage_key_map_p'
              'air.first),\n'
              '                       std::forward_as_tuple(storage_key_map_p'
              'air.second))\n'
              '              .second);\n'),
            ('      << "The destination already has data.";\n',
             '      << "The destination already has data.";\n'
              '  CHECK(source_namespace != destination_namespace);\n'),
            ('      destination_storage_keys = destination_namespace->second'
              ';\n'
              '  DCHECK_EQ(0ul, destination_storage_keys.size())\n',
             '      destination_storage_keys = destination_namespace->second'
              ';\n'
              '  CHECK(destination_storage_keys.empty())\n'),
        ],
    },
    'a0c38d61a6': {
        'third_party/libxml/src/HTMLtree.c': [
            ('            replSize = 5;\n',
             '            replSize = 5;\n'
              "        } else if (c == '<') {\n"
              '            repl = "&lt;";\n'
              '            replSize = 4;\n'
              '        } else {\n'
              '            repl = "&gt;";\n'
              '            replSize = 4;\n'),
            ('            replSize = 6;\n'
              '        } else {\n',
             '            replSize = 6;\n'
              "        } else if (c == '&') {\n"),
            ('\n'
              '        while ((c > 0x20) && (c < 0x7F) && (c != \'"\') && (c !='
              " '&')) {\n",
             '\n'
              '        while ((c > 0x20) && (c < 0x7F) &&\n'
              '               (c != \'"\') && (c != \'&\') && (c != \'<\') && (c !='
              " '>')) {\n"),
        ],
    },
    'a58878f327': {
        'third_party/libxml/src/HTMLtree.c': [
            ('            }\n'
              '\n'
              '            isRaw = 0;\n',
             '            }\n'),
            ('            } else {\n'
              '                xmlSerializeText(buf, cur->content, SIZE_MAX, '
              'XML_ESCAPE_HTML);\n',
             '            } else {\n'
              '                int isRaw = 0;\n'
              '\n'
              '                if ((parent != NULL) &&\n'
              '                    (parent->type == XML_ELEMENT_NODE) &&\n'
              '                    (parent->ns == NULL)) {\n'
              '                    info = htmlTagLookup(parent->name);\n'
              '                    if ((info != NULL) && (info->dataMode >= D'
              'ATA_RAWTEXT))\n'
              '                        isRaw = 1;\n'
              '                }\n'
              '\n'
              '                if (isRaw) {\n'
              '                    xmlOutputBufferWriteString(buf, (const cha'
              'r *)cur->content);\n'
              '                } else {\n'
              '                    xmlSerializeText(buf, cur->content, SIZE_M'
              'AX,\n'
              '                                     XML_ESCAPE_HTML);\n'
              '                }\n'),
            ('                break;\n'
              '            if ((cur->name == (const xmlChar *)xmlStringTextNo'
              'enc) ||\n'
              '                (isRaw)) {\n',
             '                break;\n'
              '            if (cur->name == (const xmlChar *)xmlStringTextNoe'
              'nc) {\n'),
            ('\n'
              '                if ((info != NULL) && (info->dataMode >= DATA_'
              'RAWTEXT))\n'
              '                    isRaw = 1;\n'
              '\n',
             '\n'),
            ('    const htmlElemDesc * info;\n'
              '    int isRaw = 0;\n',
             '    const htmlElemDesc * info;\n'),
        ],
    },
    'cde45b4155': {
        'net/http/http_cache.cc': [
            ('  if (!(transaction->mode() & Transaction::WRITE)) {\n'
              '    return false;\n'
              '  }\n'
              '\n',
             '  if (!is_match) {\n'
              '    return (!writers_ || writers_->IsEmpty()) && done_headers_'
              'queue_.empty() &&\n'
              '           readers_.empty();\n'
              '  }\n'
              '\n'
              '  return true;\n',
             '  if (!(transaction->mode() & Transaction::WRITE)) {\n'
              '    return false;\n'
              '  }\n'
              '\n'
              '  return (!writers_ || writers_->IsEmpty()) && done_headers_qu'
              'eue_.empty() &&\n'
              '         readers_.empty();\n'),
            ('    Transaction* transaction,\n'
              '    bool is_partial,\n'
              '    bool is_match) const {\n',
             '    Transaction* transaction,\n'
              '    bool is_partial) const {\n'),
        ],
        'net/http/http_cache.h': [
            ('    bool CanTransactionWriteResponseHeaders(Transaction* trans'
              'action,\n'
              '                                            bool is_partial,\n'
              '                                            bool is_match) con'
              'st;\n',
             '    bool CanTransactionWriteResponseHeaders(Transaction* trans'
              'action,\n'
              '                                            bool is_partial) c'
              'onst;\n'),
        ],
        'net/http/http_cache_transaction.cc': [
            ('  bool is_match = response_.headers->response_code() == HTTP_N'
              'OT_MODIFIED;\n'
              '  if (entry_ && !entry_->CanTransactionWriteResponseHeaders(\n'
              '                    this, partial_ != nullptr, is_match)) {\n'
              '    done_headers_create_new_entry_ = true;\n',
             '  if (entry_ &&\n'
              '      !entry_->CanTransactionWriteResponseHeaders(this, partia'
              'l_ != nullptr)) {\n'
              '    done_headers_create_new_entry_ = true;\n'),
            ('                      track_for_state_change_);\n'
              '  DCHECK(response_.headers);\n',
             '                      track_for_state_change_);\n'
              '  DCHECK(response_.headers);\n'
              '  DCHECK_NE(response_.headers->response_code(), HTTP_NOT_MODIF'
              'IED);\n'),
            ('  if (handling_206_ && !CanResume(false)) {\n',
             '  if (response_.headers->response_code() == HTTP_NOT_MODIFIED)'
              ' {\n'
              '    const bool keep_entry =\n'
              '        entry_ &&\n'
              '        !entry_->CanTransactionWriteResponseHeaders(this, part'
              'ial_ != nullptr);\n'
              '    DoneWithEntry(keep_entry);\n'
              '    new_response_ = nullptr;\n'
              '    TransitionToState(STATE_FINISH_HEADERS);\n'
              '    return OK;\n'
              '  }\n'
              '\n'
              '  if (handling_206_ && !CanResume(false)) {\n'),
            ('  DCHECK_NE(response_.headers->response_code(), HTTP_NOT_MODIF'
              'IED);\n'
              '  DCHECK(entry_->CanTransactionWriteResponseHeaders(this, part'
              'ial_ != nullptr,\n'
              '                                                    false));\n',
             '  DCHECK_NE(response_.headers->response_code(), HTTP_NOT_MODIF'
              'IED);\n'
              '  DCHECK(entry_->CanTransactionWriteResponseHeaders(this, part'
              'ial_ != nullptr));\n'),
        ],
    },
    'bb38f7977d': {
        'base/synchronization/waitable_event_apple.cc': [
            ('  MACH_CHECK(kr == KERN_SUCCESS || kr == MACH_SEND_TIMED_OUT, '
              'kr) << "mach_msg";\n',
             '  MACH_CHECK(kr == KERN_SUCCESS || kr == MACH_SEND_TIMED_OUT, '
              'kr) << "mach_msg";\n'
              '  if (kr == MACH_SEND_TIMED_OUT) {\n'
              '    mach_msg_destroy(&msg.header);\n'
              '  }\n'),
            ('  options.flags = MPO_INSERT_SEND_RIGHT;\n',
             '  options.flags = MPO_INSERT_SEND_RIGHT;\n'
              '  options.flags |= MPO_QLIMIT;\n'),
        ],
    },
    '15806bcf6a': {
        'content/browser/renderer_host/navigation_request.cc': [
            ('  SetState(WILL_FAIL_REQUEST);\n'
              '  processing_navigation_throttle_ = false;\n',
             '  pending_entry_ref_.reset();\n',
             '  SetState(WILL_FAIL_REQUEST);\n'
              '  processing_navigation_throttle_ = false;\n'
              '\n'
              '  base::WeakPtr<NavigationRequest> weak_self = weak_factory_.G'
              'etWeakPtr();\n'
              '  pending_entry_ref_.reset();\n'
              '  if (!weak_self) {\n'
              '    return;\n'
              '  }\n'),
        ],
    },
}

for files in LATER.values():
    for name, edits in files.items():
        CUTS.setdefault(name, []).extend(edits)

MORE = {
    'cc/trees/image_animation_controller.h': [
        ('  void set_did_navigate() { did_navigate_ = true; }\n',
         '  void set_did_navigate() { did_navigate_ = true; }\n'
         '  void set_host(int host) { host_ = host; }\n'),
        ('    void PushPendingToActive();\n',
         '    void PushPendingToActive();\n'
         '    void Shift(base::TimeDelta by) {\n'
         '      if (animation_started_) {\n'
         '        current_state_.next_desired_frame_time += by;\n'
         '        current_state_.next_desired_tick_time += by;\n'
         '      }\n'
         '    }\n'),
        ('  bool did_navigate_ = false;\n'
         '};\n',
         '  bool did_navigate_ = false;\n'
         '  int host_ = 0;\n'
         '  base::TimeTicks held_since_;\n'
         '};\n'
         '\n'
         'CC_EXPORT void HoldPictures(int host, bool on);\n'),
    ],
    'cc/trees/image_animation_controller.cc': [
        ('#include "base/notreached.h"\n',
         '#include "base/no_destructor.h"\n'
         '#include "base/notreached.h"\n'
         '#include "base/synchronization/lock.h"\n'),
        ('ImageAnimationController::ImageAnimationController(\n',
         'namespace {\n'
         '\n'
         'constexpr base::TimeDelta kLookAgain = base::Milliseconds(250)'
         ';\n'
         '\n'
         'struct Held {\n'
         '  base::Lock lock;\n'
         '  base::flat_set<int> hosts;\n'
         '};\n'
         '\n'
         'Held& AllHeld() {\n'
         '  static base::NoDestructor<Held> held;\n'
         '  return *held;\n'
         '}\n'
         '\n'
         'bool IsHeld(int host) {\n'
         '  base::AutoLock hold(AllHeld().lock);\n'
         '  return AllHeld().hosts.contains(host);\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         'void HoldPictures(int host, bool on) {\n'
         '  base::AutoLock hold(AllHeld().lock);\n'
         '  if (on) {\n'
         '    AllHeld().hosts.insert(host);\n'
         '  } else {\n'
         '    AllHeld().hosts.erase(host);\n'
         '  }\n'
         '}\n'
         '\n'
         'ImageAnimationController::ImageAnimationController(\n'),
        ('  scheduler_.WillAnimate();\n'
         '\n',
         '  scheduler_.WillAnimate();\n'
         '\n'
         '  const bool held = IsHeld(host_);\n'
         '  if (held && held_since_.is_null()) {\n'
         '    held_since_ = args.frame_time;\n'
         '  } else if (!held && !held_since_.is_null()) {\n'
         '    for (auto& entry : animation_state_map_) {\n'
         '      entry.second.Shift(args.frame_time - held_since_);\n'
         '    }\n'
         '    held_since_ = base::TimeTicks();\n'
         '  }\n'
         '  if (held) {\n'
         '    for (auto& entry : animation_state_map_) {\n'
         '      auto driver = driver_map.find(entry.first);\n'
         '      entry.second.UpdateStateFromDrivers(\n'
         '          driver == driver_map.end() ? nullptr : &driver->seco'
         'nd);\n'
         '    }\n'
         '    if (!animation_state_map_.empty()) {\n'
         '      scheduler_.Schedule(args.frame_time + kLookAgain);\n'
         '    }\n'
         '    return images_animated_on_sync_tree_;\n'
         '  }\n'
         '\n'),
    ],
    'cc/trees/layer_tree_host_impl.cc': [
        ('        GetTaskRunner(), this, settings_.enable_image_animatio'
         'n_resync);\n',
         '        GetTaskRunner(), this, settings_.enable_image_animatio'
         'n_resync);\n'
         '    image_animation_controller_->set_host(id_);\n'),
    ],
    'third_party/blink/renderer/core/html/media/html_media_element.cc': [
        ('HTMLMediaElement::HTMLMediaElement(const QualifiedName& tag_na'
         'me,\n',
         'void StillMedia(Document* document, bool on) {\n'
         '  auto it = DocumentToElementSetMap().find(document);\n'
         '  if (it == DocumentToElementSetMap().end()) {\n'
         '    return;\n'
         '  }\n'
         '  for (const auto& element : *it->value) {\n'
         '    if (WebMediaPlayer* player = element->GetWebMediaPlayer())'
         ' {\n'
         '      player->SetRate(on ? 0 : element->playbackRate());\n'
         '    }\n'
         '  }\n'
         '}\n'
         '\n'
         'HTMLMediaElement::HTMLMediaElement(const QualifiedName& tag_na'
         'me,\n'),
        ('#include "third_party/blink/renderer/core/html/media/html_medi'
         'a_element_controls_list.h"\n',
         '#include "third_party/blink/renderer/core/html/media/html_medi'
         'a_element_controls_list.h"\n'
         '#include "third_party/blink/renderer/core/page/still.h"\n'),
    ],
    'third_party/blink/renderer/modules/webaudio/base_audio_context.cc': [
        ('  } else if (state == mojom::blink::FrameLifecycleState::kFroz'
         'en) {\n'
         '    destinationNode()->GetAudioDestinationHandler().Pause();\n',
         '  } else if (state == mojom::blink::FrameLifecycleState::kFroz'
         'en ||\n'
         '             IsStill(GetExecutionContext())) {\n'
         '    destinationNode()->GetAudioDestinationHandler().Pause();\n'),
        ('#include "third_party/blink/renderer/core/frame/local_dom_wind'
         'ow.h"\n',
         '#include "third_party/blink/renderer/core/frame/local_dom_wind'
         'ow.h"\n'
         '#include "third_party/blink/renderer/core/page/still.h"\n'),
    ],
    'third_party/blink/renderer/core/page/build.gni': [
        ('  "scoped_page_pauser.h",\n',
         '  "scoped_page_pauser.h",\n'
         '  "still.cc",\n'
         '  "still.h",\n'),
    ],
    'content/public/browser/render_widget_host.h': [
        ('class CONTENT_EXPORT RenderWidgetHost {\n',
         'class RenderWidgetHost;\n'
         'inline bool (*g_keeps_focus)(RenderWidgetHost* widget) = nullp'
         'tr;\n'
         '\n'
         'class CONTENT_EXPORT RenderWidgetHost {\n'),
    ],
    'content/browser/renderer_host/render_widget_host_impl.cc': [
        ('void RenderWidgetHostImpl::LostFocus() {\n',
         'void RenderWidgetHostImpl::LostFocus() {\n'
         '  if (g_keeps_focus && g_keeps_focus(this)) {\n'
         '    return;\n'
         '  }\n'),
        ('void RenderWidgetHostImpl::SetActive(bool active) {\n',
         'void RenderWidgetHostImpl::SetActive(bool active) {\n'
         '  active |= g_keeps_focus && g_keeps_focus(this);\n'),
    ],
    'third_party/blink/renderer/core/inspector/dom_patch_support.cc': [
        ('    while (old_element->AttributesWithoutUpdate().size()) {\n',
         '      if (!dom_editor_->RemoveAttribute(\n'
         '              old_element, attribute.GetName().ToString(), exc'
         'eption_state))\n'
         '        return false;\n'
         '    }\n',
         '    const AttributeVector old_attributes(\n'
         '        old_element->AttributesWithoutUpdate());\n'
         '    for (const Attribute& attribute : old_attributes) {\n'
         '      if (!new_element->hasAttribute(attribute.GetName()) &&\n'
         '          !dom_editor_->RemoveAttribute(\n'
         '              old_element, attribute.GetName().ToString(), exc'
         'eption_state)) {\n'
         '        return false;\n'
         '      }\n'
         '    }\n'),
        ('    for (const Attribute& attribute : new_attributes) {\n',
         '    for (const Attribute& attribute : new_attributes) {\n'
         '      if (old_element->getAttribute(attribute.GetName()) ==\n'
         '          attribute.Value()) {\n'
         '        continue;\n'
         '      }\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_overlay_agent.cc': [
        ('  GetFrontend()->inspectNodeRequested(IdentifiersFactory::IntI'
         'dForNode(node));\n',
         '  dom_agent_->PushNodePathToFrontend(node);\n'
         '  GetFrontend()->inspectNodeRequested(IdentifiersFactory::IntI'
         'dForNode(node));\n'),
    ],
    'extensions/renderer/script_injection.cc': [
        ('  render_frame_->GetWebFrame()->RequestExecuteScript(\n',
         '  const bool ways = execution_world == mojom::ExecutionWorld::'
         'kMain &&\n'
         '                    injection_host_->id().type ==\n'
         '                        mojom::HostID::HostType::kExtensions;\n'
         '  if (ways) {\n'
         '    blink::WaysBefore(render_frame_->GetWebFrame(),\n'
         '                      injection_host_->id().id);\n'
         '  }\n'
         '  render_frame_->GetWebFrame()->RequestExecuteScript(\n'),
        ('      injector_->ExpectsResults(), injector_->ShouldWaitForPro'
         'mise(),\n'
         '      script_injector_id);\n',
         '      injector_->ExpectsResults(), injector_->ShouldWaitForPro'
         'mise(),\n'
         '      script_injector_id);\n'
         '  if (ways && did_inject_js_ && render_frame_ &&\n'
         '      render_frame_->GetWebFrame()) {\n'
         '    blink::WaysAfter(render_frame_->GetWebFrame(), host_string'
         '_id);\n'
         '  }\n'),
        ('#include "third_party/blink/public/web/web_script_source.h"\n',
         '#include "third_party/blink/public/web/web_script_source.h"\n'
         '#include "third_party/blink/public/web/web_ways.h"\n'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/BUILD.gn': [
        ('    "throttle_helper.cc",\n',
         '    "throttle_helper.cc",\n'
         '    "ways.cc",\n'
         '    "ways.h",\n'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/authentication_credentials_container.h': [
        ('  ScriptPromise<IDLNullable<Credential>> get(ScriptState*,\n'
         '                                             const CredentialR'
         'equestOptions*,\n',
         '  ScriptPromise<IDLNullable<Credential>> get(ScriptState*,\n'
         '                                             const ScriptValue'
         '&,\n'),
        ('  ScriptPromise<IDLNullable<Credential>> create(\n'
         '      ScriptState*,\n'
         '      const CredentialCreationOptions*,\n',
         '  ScriptPromise<IDLNullable<Credential>> create(\n'
         '      ScriptState*,\n'
         '      const ScriptValue&,\n'),
        ('  ScriptPromise<IDLUndefined> preventSilentAccess(ScriptState*'
         ') override;\n',
         '  ScriptPromise<IDLUndefined> preventSilentAccess(ScriptState*'
         ') override;\n'
         '  ScriptPromise<IDLNullable<Credential>> GetOwn(\n'
         '      ScriptState*,\n'
         '      const CredentialRequestOptions*,\n'
         '      ExceptionState&);\n'
         '  ScriptPromise<IDLNullable<Credential>> CreateOwn(\n'
         '      ScriptState*,\n'
         '      const CredentialCreationOptions*,\n'
         '      ExceptionState&);\n'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/authentication_credentials_container.cc': [
        ('AuthenticationCredentialsContainer::get(\n',
         'AuthenticationCredentialsContainer::GetOwn(\n'),
        ('AuthenticationCredentialsContainer::create(\n',
         'AuthenticationCredentialsContainer::CreateOwn(\n'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/credentials_container.h': [
        ('  get(ScriptState*, const CredentialRequestOptions*, Exception'
         'State&) = 0;\n',
         '  get(ScriptState*, const ScriptValue&, ExceptionState&) = 0;\n'),
        ('  create(ScriptState*, const CredentialCreationOptions*, Excep'
         'tionState&) = 0;\n',
         '  create(ScriptState*, const ScriptValue&, ExceptionState&) = '
         '0;\n'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/credentials_container.idl': [
        ('get(optional CredentialRequestOptions options = {});',
         'get(optional any options = null);'),
        ('create(optional CredentialCreationOptions options = {});',
         'create(optional any options = null);'),
    ],
    'third_party/blink/renderer/modules/credentialmanagement/public_key_credential.cc': [
        ('  auto* authenticator =\n'
         '      CredentialManagerProxy::From(script_state)->Authenticato'
         'r();\n'
         '  authenticator->IsUserVerifyingPlatformAuthenticatorAvailable'
         '(\n',
         '  if (const Ways* ways = Ways::From(script_state); ways && way'
         's->ready()) {\n'
         '    resolver->Resolve(true);\n'
         '    return promise;\n'
         '  }\n'
         '  auto* authenticator =\n'
         '      CredentialManagerProxy::From(script_state)->Authenticato'
         'r();\n'
         '  authenticator->IsUserVerifyingPlatformAuthenticatorAvailable'
         '(\n'),
        ('#include "third_party/blink/renderer/modules/credentialmanagem'
         'ent/scoped_promise_resolver.h"\n',
         '#include "third_party/blink/renderer/modules/credentialmanagem'
         'ent/scoped_promise_resolver.h"\n'
         '#include "third_party/blink/renderer/modules/credentialmanagem'
         'ent/ways.h"\n'),
    ],
    'third_party/blink/renderer/core/dom/container_node.cc': [
        ('    SoftNavigationHeuristics::InsertedNode(target_node,\n',
         '    if (g_inserted) {\n'
         '      g_inserted(*this, *target_node);\n'
         '    }\n'
         '    SoftNavigationHeuristics::InsertedNode(target_node,\n'),
        ('void ContainerNode::DidInsertNodeVector(\n',
         'void (*g_inserted)(ContainerNode& parent, Node& node) = nullpt'
         'r;\n'
         '\n'
         'void ContainerNode::DidInsertNodeVector(\n'),
        ('#include "third_party/blink/renderer/platform/wtf/casting.h"\n',
         '#include "third_party/blink/renderer/core/dom/inserted.h"\n'
         '#include "third_party/blink/renderer/platform/wtf/casting.h"\n'),
    ],
    'content/public/browser/authenticator_request_client_delegate.h': [
        ('  virtual void OnTransactionSuccessful(\n',
         '  virtual void CredentialUsed(const std::vector<uint8_t>& id) '
         '{}\n'
         '\n'
         '  virtual void OnTransactionSuccessful(\n'),
    ],
    'content/browser/webauth/authenticator_common_impl.cc': [
        ('      RequestSource(), device::FidoRequestType::kMakeCredentia'
         'l,\n'
         '      authenticator->GetType());\n',
         '      RequestSource(), device::FidoRequestType::kMakeCredentia'
         'l,\n'
         '      authenticator->GetType());\n'
         '  req_state_->request_delegate->CredentialUsed(\n'
         '      response_data->attestation_object.GetCredentialId());\n'),
        ('    device::AuthenticatorGetAssertionResponse response) {\n'
         '  CompleteGetAssertionRequest(blink::mojom::AuthenticatorStatu'
         's::SUCCESS,\n',
         '    device::AuthenticatorGetAssertionResponse response) {\n'
         '  if (response.credential) {\n'
         '    req_state_->request_delegate->CredentialUsed(response.cred'
         'ential->id);\n'
         '  }\n'
         '  CompleteGetAssertionRequest(blink::mojom::AuthenticatorStatu'
         's::SUCCESS,\n'),
    ],
    'third_party/blink/renderer/core/frame/web_frame_widget_impl.cc': [
        ('#include "third_party/blink/renderer/core/page/page.h"\n',
         '#include "third_party/blink/renderer/core/page/page.h"\n'
         '#include "third_party/blink/renderer/core/page/still.h"\n'),
        ('  if (ShouldIgnoreInputEvents()) {\n'
         '    return WebInputEventResult::kNotHandled;\n'
         '  }\n'
         '\n'
         '  base::AutoReset<const WebInputEvent*> current_event_change(\n',
         '  if (ShouldIgnoreInputEvents() ||\n'
         '      IsStill(LocalRootImpl()->GetFrame()->DomWindow())) {\n'
         '    return WebInputEventResult::kNotHandled;\n'
         '  }\n'
         '\n'
         '  base::AutoReset<const WebInputEvent*> current_event_change(\n'),
    ],
    'third_party/blink/public/mojom/devtools/devtools_agent.mojom': [
        ('  DispatchProtocolNotification(DevToolsMessage message,\n'
         '                               RendererOriginatingSessionState'
         '? updates);\n'
         '};\n',
         '  DispatchProtocolNotification(DevToolsMessage message,\n'
         '                               RendererOriginatingSessionState'
         '? updates);\n'
         '\n'
         '  Steady(pending_receiver<DevToolsSteady> receiver);\n'
         '};\n'
         '\n'
         'interface DevToolsSteady {\n'
         '  [Sync, NoInterrupt]\n'
         '  Settle(uint64 count) => ();\n'
         '};\n'),
    ],
    'third_party/blink/renderer/core/inspector/devtools_session.h': [
        ('  HeapMojoAssociatedRemote<mojom::blink::DevToolsSessionHost> '
         'host_remote_{\n',
         '  uint64_t sent_ = 0;\n'
         '  size_t unsettled_ = 0;\n'
         '  HeapMojoRemote<mojom::blink::DevToolsSteady> steady_{nullptr'
         '};\n'
         '  HeapMojoAssociatedRemote<mojom::blink::DevToolsSessionHost> '
         'host_remote_{\n'),
        ('#include "third_party/blink/renderer/platform/mojo/heap_mojo_a'
         'ssociated_remote.h"\n',
         '#include "third_party/blink/renderer/platform/mojo/heap_mojo_a'
         'ssociated_remote.h"\n'
         '#include "third_party/blink/renderer/platform/mojo/heap_mojo_r'
         'emote.h"\n'),
    ],
    'third_party/blink/renderer/core/inspector/devtools_session.cc': [
        ('      BindOnce(&DevToolsSession::Detach, WrapWeakPersistent(th'
         'is)));\n',
         '      BindOnce(&DevToolsSession::Detach, WrapWeakPersistent(th'
         'is)));\n'
         '  host_remote_->Steady(steady_.BindNewPipeAndPassReceiver(mojo'
         '_task_runner));\n'),
        ('  host_remote_.reset();\n'
         '  CHECK(io_session_);\n',
         '  host_remote_.reset();\n'
         '  steady_.reset();\n'
         '  CHECK(io_session_);\n'),
        ('    host_remote_->DispatchProtocolNotification(\n'
         '        FinalizeMessage(std::move(notification_queue_[i]).Run('
         '), std::nullopt),\n'
         '        session_state_.TakeUpdates());\n'
         '  }\n',
         '    mojom::blink::DevToolsMessagePtr message =\n'
         '        FinalizeMessage(std::move(notification_queue_[i]).Run('
         '), std::nullopt);\n'
         '    unsettled_ += message->data.size() + 1000;\n'
         '    ++sent_;\n'
         '    host_remote_->DispatchProtocolNotification(std::move(messa'
         'ge),\n'
         '                                               session_state_.'
         'TakeUpdates());\n'
         '    if (unsettled_ > (1 << 20)) {\n'
         '      unsettled_ = 0;\n'
         '      if (steady_.is_bound() && steady_.is_connected()) {\n'
         '        steady_->Settle(sent_);\n'
         '      }\n'
         '    }\n'
         '  }\n'),
        ('  visitor->Trace(host_remote_);\n',
         '  visitor->Trace(host_remote_);\n'
         '  visitor->Trace(steady_);\n'),
    ],
    'content/browser/devtools/devtools_session.h': [
        ('                        public blink::mojom::DevToolsSessionHo'
         'st,\n',
         '                        public blink::mojom::DevToolsSessionHo'
         'st,\n'
         '                        public blink::mojom::DevToolsSteady,\n'),
        ('  void DispatchProtocolNotification(\n'
         '      blink::mojom::DevToolsMessagePtr message,\n'
         '      blink::mojom::RendererOriginatingSessionStatePtr updates'
         ') override;\n',
         '  void DispatchProtocolNotification(\n'
         '      blink::mojom::DevToolsMessagePtr message,\n'
         '      blink::mojom::RendererOriginatingSessionStatePtr updates'
         ') override;\n'
         '  void Steady(mojo::PendingReceiver<blink::mojom::DevToolsStea'
         'dy> receiver)\n'
         '      override;\n'
         '  void Settle(uint64_t count, SettleCallback done) override;\n'
         '  void Loosen();\n'),
        ('  mojo::AssociatedReceiver<blink::mojom::DevToolsSessionHost> '
         'receiver_{this};\n',
         '  mojo::AssociatedReceiver<blink::mojom::DevToolsSessionHost> '
         'receiver_{this};\n'
         '  uint64_t taken_ = 0;\n'
         '  uint64_t until_ = 0;\n'
         '  SettleCallback settle_;\n'
         '  mojo::Receiver<blink::mojom::DevToolsSteady> steady_{this};\n'),
        ('#include "mojo/public/cpp/bindings/remote.h"\n',
         '#include "mojo/public/cpp/bindings/pending_receiver.h"\n'
         '#include "mojo/public/cpp/bindings/receiver.h"\n'
         '#include "mojo/public/cpp/bindings/remote.h"\n'),
    ],
    'content/browser/devtools/devtools_session.cc': [
        ('  if (!agent) {\n'
         '    receiver_.reset();\n',
         '  Loosen();\n'
         '  if (!agent) {\n'
         '    receiver_.reset();\n'),
        ('void DevToolsSession::MojoConnectionDestroyed() {\n',
         'void DevToolsSession::MojoConnectionDestroyed() {\n'
         '  Loosen();\n'),
        ('void DevToolsSession::DispatchProtocolNotification(\n'
         '    blink::mojom::DevToolsMessagePtr message,\n'
         '    blink::mojom::RendererOriginatingSessionStatePtr updates) '
         '{\n'
         '  ApplySessionStateUpdates(std::move(updates));\n',
         'void DevToolsSession::Loosen() {\n'
         '  steady_.reset();\n'
         '  settle_.Reset();\n'
         '  taken_ = 0;\n'
         '}\n'
         '\n'
         'void DevToolsSession::Steady(\n'
         '    mojo::PendingReceiver<blink::mojom::DevToolsSteady> receiv'
         'er) {\n'
         '  Loosen();\n'
         '  steady_.Bind(std::move(receiver));\n'
         '}\n'
         '\n'
         'void DevToolsSession::Settle(uint64_t count, SettleCallback do'
         'ne) {\n'
         '  if (taken_ >= count) {\n'
         '    client_->WhenReady(std::move(done));\n'
         '    return;\n'
         '  }\n'
         '  until_ = count;\n'
         '  settle_ = std::move(done);\n'
         '}\n'
         '\n'
         'void DevToolsSession::DispatchProtocolNotification(\n'
         '    blink::mojom::DevToolsMessagePtr message,\n'
         '    blink::mojom::RendererOriginatingSessionStatePtr updates) '
         '{\n'
         '  ++taken_;\n'
         '  if (settle_ && taken_ >= until_) {\n'
         '    client_->WhenReady(std::move(settle_));\n'
         '  }\n'
         '  ApplySessionStateUpdates(std::move(updates));\n'),
    ],
    'content/public/browser/devtools_agent_host_client.h': [
        ('  virtual void AgentHostClosed(DevToolsAgentHost* agent_host) '
         '= 0;\n',
         '  virtual void AgentHostClosed(DevToolsAgentHost* agent_host) '
         '= 0;\n'
         '\n'
         '  virtual void WhenReady(base::OnceClosure done);\n'),
        ('#include "base/containers/span.h"\n',
         '#include "base/containers/span.h"\n'
         '#include "base/functional/callback.h"\n'),
    ],
    'content/public/browser/devtools_agent_host_client.cc': [
        ('bool DevToolsAgentHostClient::IsTrusted() {\n',
         'void DevToolsAgentHostClient::WhenReady(base::OnceClosure done'
         ') {\n'
         '  std::move(done).Run();\n'
         '}\n'
         '\n'
         'bool DevToolsAgentHostClient::IsTrusted() {\n'),
    ],
}

TOOLS = {
    'third_party/devtools-frontend/src/front_end/panels/elements/metricsSidebarPane.css': [
        ('  color: var(--override-box-model-text-color);\n'
         '}\n',
         '  color: var(--override-box-model-text-color);\n'
         '}\n'
         '\n'
         '.metrics :is(.border, .padding, .content) {\n'
         '  background-image: linear-gradient(var(--own-mark), var(--own'
         '-mark));\n'
         '}\n'
         '\n'
         '.metrics .margin {\n'
         '  background-image: repeating-linear-gradient(135deg, var(--ow'
         'n-mark) 0 1px, transparent 1px 5px);\n'
         '}\n'
         '\n'
         '.metrics .margin > :is(.label, .top, .right, .bottom, .left) {'
         '\n'
         '  border-radius: 3px;\n'
         '  background-color: var(--sys-color-cdt-base-container);\n'
         '}\n'),
        ('  --override-box-model-separator-color: var(--ref-palette-neut'
         'ral0);\n'
         '  --override-box-model-text-color: var(--ref-palette-neutral10'
         ');\n',
         '  --override-box-model-separator-color: var(--sys-color-divide'
         'r);\n'
         '  --override-box-model-text-color: var(--sys-color-on-surface)'
         ';\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/MetricsSidebarPane.ts': [
        ('          style="background-color: ${shouldHighlight ? backgro'
         'undColor : \'\'}"\n',
         '          style="--own-mark: ${shouldHighlight ? backgroundCol'
         'or : \'transparent\'}"\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/OverlayModel.ts': [
        ('        baseSizeBox: {\n'
         '          hatchColor: Common.Color.PageHighlight.GapHatch.toPr'
         'otocolRGBA(),\n'
         '        },\n'
         '        baseSizeBorder: {\n'
         '          color: Common.Color.PageHighlight.LayoutLine.toProto'
         'colRGBA(),\n'
         '          pattern: Protocol.Overlay.LineStylePattern.Dotted,\n'
         '        },\n'
         '        flexibilityArrow: {\n'
         '          color: Common.Color.PageHighlight.LayoutLine.toProto'
         'colRGBA(),\n'
         '        },\n'
         '      };\n'
         '\n'
         '      highlightConfig.imcbHighlightConfig = {\n'
         '        imcbBorderColor: Common.Color.PageHighlight.AnchorIMCB'
         '.toProtocolRGBA(),\n'
         '        imcbBackgroundColor: Common.Color.PageHighlight.Anchor'
         'IMCBBackground.toProtocolRGBA(),\n'
         '        insetsBackgroundColor: Common.Color.PageHighlight.Anch'
         'orInsetsBackground.toProtocolRGBA(),\n'
         '        insetsHatchColor: Common.Color.PageHighlight.AnchorIns'
         'etsHatch.toProtocolRGBA(),\n'
         '        anchorBorderColor: Common.Color.PageHighlight.AnchorTa'
         'rget.toProtocolRGBA(),\n'
         '        anchorBackgroundColor: Common.Color.PageHighlight.Anch'
         'orTargetBackground.toProtocolRGBA(),\n'
         '        showPositionAreaGrid: true,\n'
         '        positionAreaGridLineColor: Common.Color.PageHighlight.'
         'AnchorTarget.toProtocolRGBA(),\n'
         '        positionAreaActiveRegionColor: Common.Color.PageHighli'
         'ght.AnchorTargetBackground.toProtocolRGBA(),\n',
         '        baseSizeBorder: {color, pattern: Protocol.Overlay.Line'
         'StylePattern.Dotted},\n'
         '        flexibilityArrow: {color},\n'),
        ('        containerBorder: {\n'
         '          color: Common.Color.PageHighlight.LayoutLine.toProto'
         'colRGBA(),\n'
         '          pattern: Protocol.Overlay.LineStylePattern.Dashed,\n'
         '        },\n'
         '        itemSeparator: {\n',
         '        columnGapSpace: {\n'
         '          hatchColor: Common.Color.PageHighlight.GapHatch.toPr'
         'otocolRGBA(),\n'
         '          fillColor: Common.Color.PageHighlight.GapBackground.'
         'toProtocolRGBA(),\n'
         '        },\n',
         '        mainDistributedSpace: {hatchColor},\n'
         '        crossDistributedSpace: {hatchColor},\n'
         '        rowGapSpace: {fillColor},\n'
         '        columnGapSpace: {fillColor},\n'),
        ('        rowGapColor: Common.Color.PageHighlight.GapBackground.'
         'toProtocolRGBA(),\n'
         '        rowHatchColor: Common.Color.PageHighlight.GapHatch.toP'
         'rotocolRGBA(),\n'
         '        columnGapColor: Common.Color.PageHighlight.GapBackgrou'
         'nd.toProtocolRGBA(),\n'
         '        columnHatchColor: Common.Color.PageHighlight.GapHatch.'
         'toProtocolRGBA(),\n'
         '        rowLineColor: Common.Color.PageHighlight.LayoutLine.to'
         'ProtocolRGBA(),\n'
         '        columnLineColor: Common.Color.PageHighlight.LayoutLine'
         '.toProtocolRGBA(),\n',
         '        rowGapColor: fillColor,\n'
         '        columnGapColor: fillColor,\n'
         '        rowLineColor: hatchColor,\n'
         '        columnLineColor: hatchColor,\n'),
        ('      highlightConfig.shapeMarginColor = Common.Color.PageHigh'
         'light.ShapeMargin.toProtocolRGBA();\n'
         '\n',
         '      highlightConfig.shapeMarginColor = Common.Color.PageHigh'
         'light.ShapeMargin.toProtocolRGBA();\n'
         '\n'
         '      const fillColor = Common.Color.PageHighlight.GapBackgrou'
         'nd.toProtocolRGBA();\n'
         '      const hatchColor = Common.Color.PageHighlight.GapHatch.t'
         'oProtocolRGBA();\n'
         '      const color = Common.Color.PageHighlight.LayoutLine.toPr'
         'otocolRGBA();\n'),
        ('    const highlightConfig = this.#buildHighlightConfig(mode);\n',
         '    const detailed = this.target().targetManager().settings.re'
         'solve(detailedSettingDescriptor).get();\n'
         '    const highlightConfig = this.#buildHighlightConfig(mode, d'
         'etailed);\n'),
        ("import type {TargetManager} from './TargetManager.js';\n",
         "import type {TargetManager} from './TargetManager.js';\n"
         '\n'
         'const detailedSettingDescriptor: Common.Settings.SettingDescri'
         'ptor<boolean> = {\n'
         "  name: 'show-detailed-inspect-tooltip',\n"
         '  type: Common.Settings.SettingType.BOOLEAN,\n'
         '  defaultValue: true,\n'
         '  storageType: Common.Settings.SettingStorageType.SYNCED,\n'
         '};\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/common/Color.ts': [
        ('  AnchorInsetsBackground: Legacy.fromRGBA([246, 178, 107, 0.25'
         ']),\n'
         '  AnchorInsetsHatch: Legacy.fromRGBA([246, 178, 107, 0.8]),\n',
         '  AnchorInsetsBackground: Legacy.fromRGBA([226, 142, 52, 0.1])'
         ',\n'
         '  AnchorInsetsHatch: Legacy.fromRGBA([226, 142, 52, 0.45]),\n'),
        ('  LayoutLine: Legacy.fromRGBA([...LAYOUT_LINES_HIGHLIGHT_COLOR'
         ', 1]),\n'
         '  GridBorder: Legacy.fromRGBA([...LAYOUT_LINES_HIGHLIGHT_COLOR'
         ', 1]),\n'
         '  GapBackground: Legacy.fromRGBA([...LAYOUT_LINES_HIGHLIGHT_CO'
         'LOR, .3]),\n'
         '  GapHatch: Legacy.fromRGBA([...LAYOUT_LINES_HIGHLIGHT_COLOR, '
         '.8]),\n',
         '  LayoutLine: Legacy.fromRGBA([150, 104, 238, 1]),\n'
         '  GridBorder: Legacy.fromRGBA([150, 104, 238, 1]),\n'
         '  GapBackground: Legacy.fromRGBA([150, 104, 238, .34]),\n'
         '  GapHatch: Legacy.fromRGBA([150, 104, 238, .6]),\n'),
        ('  Margin: Legacy.fromRGBA([246, 178, 107, .66]),\n',
         '  Margin: Legacy.fromRGBA([226, 142, 52, .7]),\n'),
        ('  Border: Legacy.fromRGBA([255, 229, 153, .66]),\n',
         '  Border: Legacy.fromRGBA([77, 150, 255, .7]),\n'),
        ('  Padding: Legacy.fromRGBA([147, 196, 125, .55]),\n',
         '  Padding: Legacy.fromRGBA([60, 180, 120, .3]),\n'),
        ('  Content: Legacy.fromRGBA([111, 168, 220, .66]),\n',
         '  Content: Legacy.fromRGBA([77, 150, 255, .3]),\n'),
        ('const LAYOUT_LINES_HIGHLIGHT_COLOR = [127, 32, 210];\n'
         '\n',
         ''),
    ],
    'third_party/devtools-frontend/src/inspector_overlay/highlight_flex_common.ts': [
        ('}\n'
         '\n'
         'function drawFlexAlignment(\n',
         '}\n'
         '\n'
         'export function flexGaps(highlight: FlexContainerHighlight): {'
         'across: PathCommands, down: PathCommands} {\n'
         '  const {containerBorder, lines, isHorizontalFlow, isReverse, '
         'flexContainerHighlightConfig: config} = highlight;\n'
         '  const all = lines?.length ?\n'
         '      getGapQuads(highlight, getLinesAndItemsQuads(containerBo'
         'rder, lines, isHorizontalFlow, isReverse)) :\n'
         '      {mainGaps: [], crossGaps: []};\n'
         '  const main = all.mainGaps.flat().flatMap(quadToPath);\n'
         '  const cross = all.crossGaps.flatMap(quadToPath);\n'
         '  return {\n'
         '    across: config.columnGapSpace ? (isHorizontalFlow ? main :'
         ' cross) : [],\n'
         '    down: config.rowGapSpace ? (isHorizontalFlow ? cross : mai'
         'n) : [],\n'
         '  };\n'
         '}\n'
         '\n'
         'function drawFlexAlignment(\n'),
    ],
    'third_party/devtools-frontend/src/inspector_overlay/tool_highlight.css': [
        ('.px {\n',
         '    color: canvastext;\n'
         '  }\n',
         '.mark-canvas {\n'
         '  pointer-events: none;\n'
         '  z-index: 1;\n'
         '}\n'
         '\n'
         '#mark-holder {\n'
         '  position: absolute;\n'
         '  top: 0;\n'
         '  left: 0;\n'
         '  z-index: 2;\n'
         '  box-sizing: border-box;\n'
         '  width: max-content;\n'
         '  padding: 7px 10px 8px;\n'
         '  border-radius: 9px;\n'
         '  background: var(--mark-ground);\n'
         '  box-shadow:\n'
         '    0 0 0 1px var(--mark-line),\n'
         '    0 6px 18px rgb(0 0 0 / 26%);\n'
         '  color: var(--mark-ink);\n'
         '  font: 400 12px/17px system-ui, sans-serif;\n'
         '  pointer-events: none;\n'
         '  user-select: none;\n'
         '}\n'
         '\n'
         '.mark-head {\n'
         '  display: flex;\n'
         '  gap: 12px;\n'
         '  align-items: baseline;\n'
         '  justify-content: space-between;\n'
         '}\n'
         '\n'
         '.mark-name {\n'
         '  min-width: 0;\n'
         '  font-family: ui-monospace, Menlo, monospace;\n'
         '  overflow: hidden;\n'
         '  font-size: 11.5px;\n'
         '  text-overflow: ellipsis;\n'
         '  white-space: nowrap;\n'
         '}\n'
         '\n'
         '.mark-name b {\n'
         '  font-weight: 600;\n'
         '}\n'
         '\n'
         '.mark-name span,\n'
         '.mark-size,\n'
         '.mark-spaces {\n'
         '  color: var(--mark-second);\n'
         '}\n'
         '\n'
         '.mark-size {\n'
         '  flex: none;\n'
         '  font-variant-numeric: tabular-nums;\n'
         '}\n'
         '\n'
         '.mark-row {\n'
         '  overflow: hidden;\n'
         '  text-overflow: ellipsis;\n'
         '  white-space: nowrap;\n'
         '}\n'
         '\n'
         '.mark-wide {\n'
         '  display: flex;\n'
         '  gap: 12px;\n'
         '}\n'
         '\n'
         '.mark-wide span {\n'
         '  overflow: hidden;\n'
         '  text-overflow: ellipsis;\n'
         '  white-space: pre;\n'
         '}\n'
         '\n'
         '.mark-wide span:empty {\n'
         '  display: none;\n'
         '}\n'
         '\n'
         '.mark-wide .mark-spaces {\n'
         '  flex: none;\n'
         '}\n'
         '\n'
         '.mark-head + .mark-row {\n'
         '  margin-top: 3px;\n'
         '}\n'
         '\n'
         '.mark-colors {\n'
         '  display: flex;\n'
         '  gap: 12px;\n'
         '}\n'
         '\n'
         '.mark-color {\n'
         '  display: flex;\n'
         '  gap: 5px;\n'
         '  align-items: center;\n'
         '}\n'
         '\n'
         '.mark-color i {\n'
         '  width: 11px;\n'
         '  height: 11px;\n'
         '  border-radius: 3px;\n'
         '  box-shadow: inset 0 0 0 1px var(--mark-line);\n'
         '}\n'
         '\n'
         '.mark-fails {\n'
         '  color: var(--mark-bad);\n'
         '}\n'
         '\n'
         '@media (forced-colors: active) {\n'
         '  :root,\n'
         '  body {\n'
         '    background-color: transparent;\n'
         '    forced-color-adjust: none;\n'
         '  }\n'
         '\n'
         '  #mark-holder {\n'
         '    forced-color-adjust: none;\n'
         '  }\n'),
    ],
    'third_party/devtools-frontend/src/inspector_overlay/tool_highlight.ts': [
        ('/**\n'
         ' * @param elementInfo The highlight config object passed to dr'
         'awHighlight\n',
         "  tooltipContent.style.setProperty('--arrow-left', (arrowX - b"
         "oxX) + 'px');\n"
         '}\n'
         '\n',
         ''),
        ('        drawLayoutFlexContainerHighlight(flex, this.context, t'
         'his.emulationScaleFactor);\n',
         '        drawLayoutFlexContainerHighlight(flex, this.context, t'
         'his.emulationScaleFactor);\n'
         '        if (marks) {\n'
         '          const {across, down} = flexGaps(flex);\n'
         '          this.marks.gaps(marks, border, across, false, this.e'
         'mulationScaleFactor);\n'
         '          this.marks.gaps(marks, border, down, true, this.emul'
         'ationScaleFactor);\n'
         '        }\n'),
        ('    if (highlight.flexInfo) {\n',
         '    if (highlight.flexInfo && rests) {\n'),
        ('            this.gridLabelState);\n',
         '            this.gridLabelState);\n'
         '        const {rowGapColor, columnGapColor} = grid.gridHighlig'
         'htConfig;\n'
         '        if (marks && isHorizontalWritingMode(grid.writingMode)'
         ') {\n'
         '          const filled = [rowGapColor ? grid.rowGaps : [], col'
         'umnGapColor ? grid.columnGaps : []];\n'
         '          this.marks.gapGround(filled, rowGapColor ?? columnGa'
         "pColor ?? '', this.emulationScaleFactor);\n"
         '          if (rowGapColor) {\n'
         '            this.marks.gaps(marks, border, grid.rowGaps, true,'
         ' this.emulationScaleFactor);\n'
         '          }\n'
         '          if (columnGapColor) {\n'
         '            this.marks.gaps(marks, border, grid.columnGaps, fa'
         'lse, this.emulationScaleFactor, grid.rowGaps);\n'
         '          }\n'
         '        }\n'),
        ('            grid, this.context, this.deviceScaleFactor, this.c'
         'anvasWidth, this.canvasHeight, this.emulationScaleFactor,\n',
         '            marks ? bare(grid) : grid, this.context, this.devi'
         'ceScaleFactor, this.canvasWidth, this.canvasHeight, this.emula'
         'tionScaleFactor,\n'),
        ('    if (highlight.gridInfo) {\n',
         "    const border = highlight.paths.find(one => one.name === 'b"
         "order')?.path;\n"
         '    if (highlight.gridInfo && rests) {\n'),
        ('      if (highlight.elementInfo) {\n'
         '        drawElementTitle(highlight.elementInfo, highlight.colo'
         'rFormat, bounds, this.canvasWidth, this.canvasHeight);\n',
         '      if (marks) {\n'
         '        const border = highlight.paths.find(one => one.name =='
         "= 'border')?.path;\n"
         '        const scale = this.emulationScaleFactor;\n'
         '        for (const grid of highlight.gridInfo ?? []) {\n'
         '          if (isHorizontalWritingMode(grid.writingMode)) {\n'
         '            const {rowGapColor, columnGapColor} = grid.gridHig'
         'hlightConfig;\n'
         '            this.marks.expect(marks, border, rowGapColor ? gri'
         'd.rowGaps : [], true, scale);\n'
         '            this.marks.expect(marks, border, columnGapColor ? '
         'grid.columnGaps : [], false, scale, grid.rowGaps);\n'
         '          }\n'
         '        }\n'
         '        for (const flex of highlight.flexInfo ?? []) {\n'
         '          const {across, down} = flexGaps(flex);\n'
         '          this.marks.expect(marks, border, across, false, scal'
         'e);\n'
         '          this.marks.expect(marks, border, down, true, scale);'
         '\n'
         '        }\n'
         '        rests = this.marks.draw({...highlight, marks}, this.em'
         'ulationScaleFactor);\n'),
        ('    if (highlight.paths.length) {\n',
         '    let rests = true;\n'
         '    if (highlight.paths.length) {\n'),
        ('          this.context, path.path, path.fillColor, path.outlin'
         'eColor, undefined, bounds, this.emulationScaleFactor);\n',
         '          this.context, path.path, own ? undefined : path.fill'
         'Color, own ? undefined : path.outlineColor, undefined, bounds,'
         ' this.emulationScaleFactor);\n'),
        ('      this.context.save();\n',
         '      this.context.save();\n'
         '      const own = marks && (Boolean(path.name) || !highlight.p'
         "aths.some(one => one.name === 'border'));\n"),
        ('  drawHighlight(highlight: Highlight): {bounds: PathBounds} {\n',
         '  drawHighlight(highlight: Highlight): {bounds: PathBounds} {\n'
         '    const {marks} = highlight;\n'
         '    if (marks) {\n'
         '      this.marks.look(marks);\n'
         '    }\n'),
        ('  drawHighlight(highlight: Highlight): {bounds: PathBounds} {\n',
         '  forget(): void {\n'
         '    this.marks.forget();\n'
         '  }\n'
         '\n'
         '  drawHighlight(highlight: Highlight): {bounds: PathBounds} {\n'),
        ('    this.setCanvas(canvas);\n',
         '    this.setCanvas(canvas);\n'
         '    this.marks.install(this.document);\n'),
        ("    const tooltip = this.document.createElement('div');\n"
         "    tooltip.id = 'tooltip-container';\n"
         '    this.document.body.append(tooltip);\n'
         '    this.tooltip = tooltip;\n'
         '\n',
         ''),
        ("    this.tooltip.innerHTML = '';\n",
         '    this.marks.reset(this.canvasWidth, this.canvasHeight, this'
         '.deviceScaleFactor);\n'),
        ('  private tooltip!: HTMLElement;\n',
         '  private readonly marks = new MarksView();\n'),
        ('  imcbInfo?: AnchorHighlight[];\n',
         '  imcbInfo?: AnchorHighlight[];\n'
         '  marks?: Marks;\n'
         '}\n'
         '\n'
         'function bare(grid: GridHighlight): GridHighlight {\n'
         '  const config = {...grid.gridHighlightConfig};\n'
         '  if (grid.rowGaps.length) {\n'
         "    config.rowLineColor = '';\n"
         '  }\n'
         '  if (grid.columnGaps.length) {\n'
         "    config.columnLineColor = '';\n"
         '  }\n'
         '  if (isHorizontalWritingMode(grid.writingMode)) {\n'
         '    config.rowGapColor = undefined;\n'
         '    config.columnGapColor = undefined;\n'
         '  }\n'
         '  return {...grid, gridHighlightConfig: config};\n'),
        ("import {PersistentOverlay} from './tool_persistent.js';\n",
         "import {type Marks, MarksView} from './marks.js';\n"
         "import {PersistentOverlay} from './tool_persistent.js';\n"),
        ('  type FlexItemHighlight,\n',
         '  flexGaps,\n'
         '  type FlexItemHighlight,\n'),
        ("import {type AnchorHighlight, drawAnchorHighlight} from './hig"
         "hlight_anchor.js';\n",
         "import {isHorizontalWritingMode} from './css_grid_label_helper"
         "s.js';\n"
         "import {type AnchorHighlight, drawAnchorHighlight} from './hig"
         "hlight_anchor.js';\n"),
        ('  type Bounds,\n'
         '  constrainNumber,\n',
         ''),
    ],
    'third_party/devtools-frontend/src/inspector_overlay/main.ts': [
        ("  } else if (functionName === 'drawingFinished') {\n",
         "  } else if (functionName === 'forget') {\n"
         '    highlightOverlay.forget();\n'
         "  } else if (functionName === 'drawingFinished') {\n"),
        ('    if (currentOverlay) {\n',
         "    if (overlayName !== 'highlight') {\n"
         '      highlightOverlay.forget();\n'
         '    }\n'
         '    if (currentOverlay) {\n'),
        ("  drawingFinished: '';\n",
         "  drawingFinished: '';\n"
         "  forget: '';\n"),
    ],
    'third_party/devtools-frontend/src/inspector_overlay/BUILD.gn': [
        ('    "tool_highlight.ts",\n',
         '    "marks.ts",\n'
         '    "tool_highlight.ts",\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_overlay_agent.cc': [
        ('  if (!inspect_tool) {\n',
         '  if (!inspect_tool) {\n'
         '    if (overlay_page_) {\n'
         '      EvaluateInOverlay("forget", "");\n'
         '    }\n'),
        ('  EvaluateInOverlay("drawingFinished", "");\n',
         '  EvaluateInOverlay("drawingFinished", "");\n'
         '  if (inspect_tool_ && MarksMove()) {\n'
         '    ScheduleUpdate();\n'
         '  }\n'),
        ('#include "third_party/blink/renderer/core/layout/layout_view.h'
         '"\n',
         '#include "third_party/blink/renderer/core/inspector/marks.h"\n'
         '#include "third_party/blink/renderer/core/layout/layout_view.h'
         '"\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_highlight.cc': [
        ('  if (grid_info_ && grid_info_->size() > 0)\n',
         '  if (marks_) {\n'
         '    object->setValue("marks", marks_->clone());\n'
         '  }\n'
         '  if (grid_info_ && grid_info_->size() > 0)\n'),
        ('  auto* text_node = DynamicTo<Text>(node);\n',
         '  marks_ = BuildMarks(node, scale_, append_element_info);\n'
         '  auto* text_node = DynamicTo<Text>(node);\n'),
        ('#include "third_party/blink/renderer/core/inspector/node_conte'
         'nt_visibility_state.h"\n',
         '#include "third_party/blink/renderer/core/inspector/marks.h"\n'
         '#include "third_party/blink/renderer/core/inspector/node_conte'
         'nt_visibility_state.h"\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_highlight.h': [
        ('  std::unique_ptr<protocol::ListValue> grid_info_;\n',
         '  std::unique_ptr<protocol::DictionaryValue> marks_;\n'
         '  std::unique_ptr<protocol::ListValue> grid_info_;\n'),
    ],
    'third_party/blink/renderer/core/inspector/build.gni': [
        ('  "network_resources_data.cc",\n',
         '  "marks.cc",\n'
         '  "marks.h",\n'
         '  "network_resources_data.cc",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/shell/shell.ts': [
        ("import '../../panels/coverage/coverage-meta.js';\n",
         ''),
        ("import '../../panels/changes/changes-meta.js';\n",
         ''),
        ("import '../../panels/linear_memory_inspector/linear_memory_ins"
         "pector-meta.js';\n",
         ''),
        ("import '../../panels/protocol_monitor/protocol_monitor-meta.js"
         "';\n",
         ''),
        ("import '../../panels/console_counters/console_counters-meta.js"
         "';\n",
         ''),
        ("import '../../panels/explain/explain-meta.js';\n",
         ''),
        ("import '../../panels/ai_assistance/ai_assistance-meta.js';\n",
         ''),
        ("import '../../panels/settings/settings-meta.js';\n",
         "import '../../panels/coverage/coverage-meta.js';\n"
         "import '../../panels/settings/settings-meta.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/shell/BUILD.gn': [
        ('    "../../panels/coverage:meta",\n',
         ''),
        ('    "../../panels/changes:meta",\n',
         ''),
        ('    "../../panels/linear_memory_inspector:meta",\n',
         ''),
        ('    "../../panels/protocol_monitor:meta",\n',
         ''),
        ('    "../../panels/console_counters:meta",\n',
         ''),
        ('    "../../panels/explain:meta",\n',
         ''),
        ('    "../../panels/ai_assistance:meta",\n',
         ''),
        ('    "../../panels/profiler:meta",\n',
         '    "../../panels/coverage:meta",\n'
         '    "../../panels/profiler:meta",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/devtools_app/devtools_app.ts': [
        ("import '../../panels/comments/comments-meta.js';\n",
         ''),
        ("import '../../panels/css_overview/css_overview-meta.js';\n",
         ''),
        ("import '../../panels/security/security-meta.js';\n",
         ''),
        ("import '../../panels/emulation/emulation-meta.js';\n",
         ''),
        ("import '../../panels/sensors/sensors-meta.js';\n",
         ''),
        ("import '../../panels/accessibility/accessibility-meta.js';\n",
         ''),
        ("import '../../panels/animation/animation-meta.js';\n",
         ''),
        ("import '../../panels/developer_resources/developer_resources-m"
         "eta.js';\n",
         ''),
        ("import '../../panels/autofill/autofill-meta.js';\n",
         ''),
        ("import '../../panels/issues/issues-meta.js';\n",
         ''),
        ("import '../../panels/layers/layers-meta.js';\n",
         ''),
        ("import '../../panels/lighthouse/lighthouse-meta.js';\n",
         ''),
        ("import '../../panels/media/media-meta.js';\n",
         ''),
        ("import '../../panels/performance_monitor/performance_monitor-m"
         "eta.js';\n",
         ''),
        ("import '../../panels/web_audio/web_audio-meta.js';\n",
         ''),
        ("import '../../panels/webauthn/webauthn-meta.js';\n",
         ''),
        ("import '../../panels/layer_viewer/layer_viewer-meta.js';\n",
         ''),
        ("import '../../panels/recorder/recorder-meta.js';\n",
         ''),
        ("import '../../panels/whats_new/whats_new-meta.js';\n",
         ''),
        ("import '../../panels/elements/elements-meta.js';\n",
         "import '../../panels/accessibility/accessibility-meta.js';\n"
         "import '../../panels/elements/elements-meta.js';\n"),
        ("import '../../panels/timeline/timeline-meta.js';\n",
         "import '../../panels/sensors/sensors-meta.js';\n"
         "import '../../panels/timeline/timeline-meta.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/devtools_app/BUILD.gn': [
        ('    "../../panels/comments:meta",\n',
         ''),
        ('    "../../panels/css_overview:meta",\n',
         ''),
        ('    "../../panels/security:meta",\n',
         ''),
        ('    "../../panels/emulation:meta",\n',
         ''),
        ('    "../../panels/sensors:meta",\n',
         ''),
        ('    "../../panels/accessibility:meta",\n',
         ''),
        ('    "../../panels/animation:meta",\n',
         ''),
        ('    "../../panels/developer_resources:meta",\n',
         ''),
        ('    "../../panels/autofill:meta",\n',
         ''),
        ('    "../../panels/issues:meta",\n',
         ''),
        ('    "../../panels/layers:meta",\n',
         ''),
        ('    "../../panels/lighthouse:meta",\n',
         ''),
        ('    "../../panels/media:meta",\n',
         ''),
        ('    "../../panels/performance_monitor:meta",\n',
         ''),
        ('    "../../panels/web_audio:meta",\n',
         ''),
        ('    "../../panels/webauthn:meta",\n',
         ''),
        ('    "../../panels/layer_viewer:meta",\n',
         ''),
        ('    "../../panels/recorder:meta",\n',
         ''),
        ('    "../../panels/whats_new:meta",\n',
         ''),
        ('    "../../panels/elements:meta",\n',
         '    "../../panels/accessibility:meta",\n'
         '    "../../panels/elements:meta",\n'),
        ('    "../../panels/timeline:meta",\n',
         '    "../../panels/sensors:meta",\n'
         '    "../../panels/timeline:meta",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/BUILD.gn': [
        ('    "entrypoints/inspector:entrypoint",\n',
         ''),
        ('    "entrypoints/js_app:entrypoint",\n',
         ''),
        ('    "entrypoints/ndb_app:entrypoint",\n',
         ''),
        ('    "entrypoints/node_app:entrypoint",\n',
         ''),
        ('    "entrypoints/trace_app:entrypoint",\n',
         ''),
        ('    "entrypoints/worker_app:entrypoint",\n',
         ''),
        ('    "entrypoints/lighthouse_worker:bundle",\n',
         ''),
        ('    "entrypoints/device_mode_emulation_frame",\n',
         ''),
        ('    "Tests.js",\n',
         ''),
        ('    "inspector",\n'
         '    "js_app",\n'
         '    "ndb_app",\n'
         '    "node_app",\n'
         '    "trace_app",\n'
         '    "worker_app",\n'
         '    "device_mode_emulation_frame",\n',
         ''),
        ('    "entrypoints/devtools_app:entrypoint",\n',
         '    "entrypoints/device_mode_emulation_frame",\n'
         '    "entrypoints/devtools_app:entrypoint",\n'),
        ('  _devtools_templates = [\n'
         '    "devtools_app",\n',
         '  _devtools_templates = [\n'
         '    "devtools_app",\n'
         '    "device_mode_emulation_frame",\n'),
    ],
    'third_party/devtools-frontend/src/BUILD.gn': [
        ('    ":assert_third_party_readmes",\n',
         ''),
        ('_expected_grd_files += grd_files_bundled_sources\n',
         '_expected_grd_files += filter_exclude(grd_files_bundled_source'
         's,\n'
         '                                      [\n'
         '                                        "front_end/device_mode'
         '_emulation_frame.html",\n'
         '                                        "front_end/entrypoints'
         '/device_mode_emulation_frame/device_mode_emulation_frame.js",\n'
         '                                        "front_end/entrypoints'
         '/inspector/inspector.js",\n'
         '                                        "front_end/entrypoints'
         '/js_app/js_app.js",\n'
         '                                        "front_end/entrypoints'
         '/lighthouse_worker/lighthouse_worker.js",\n'
         '                                        "front_end/entrypoints'
         '/ndb_app/ndb_app.js",\n'
         '                                        "front_end/entrypoints'
         '/node_app/app/app.js",\n'
         '                                        "front_end/entrypoints'
         '/node_app/node_app.js",\n'
         '                                        "front_end/entrypoints'
         '/trace_app/trace_app.js",\n'
         '                                        "front_end/entrypoints'
         '/worker_app/worker_app.js",\n'
         '                                        "front_end/inspector.h'
         'tml",\n'
         '                                        "front_end/js_app.html'
         '",\n'
         '                                        "front_end/ndb_app.htm'
         'l",\n'
         '                                        "front_end/node_app.ht'
         'ml",\n'
         '                                        "front_end/panels/ai_a'
         'ssistance/ai_assistance-meta.js",\n'
         '                                        "front_end/panels/ai_a'
         'ssistance/ai_assistance.js",\n'
         '                                        "front_end/panels/anim'
         'ation/animation-meta.js",\n'
         '                                        "front_end/panels/anim'
         'ation/animation.js",\n'
         '                                        "front_end/panels/auto'
         'fill/autofill-meta.js",\n'
         '                                        "front_end/panels/auto'
         'fill/autofill.js",\n'
         '                                        "front_end/panels/chan'
         'ges/changes-meta.js",\n'
         '                                        "front_end/panels/chan'
         'ges/changes.js",\n'
         '                                        "front_end/panels/comm'
         'ents/comments-meta.js",\n'
         '                                        "front_end/panels/comm'
         'ents/comments.js",\n'
         '                                        "front_end/panels/cons'
         'ole_counters/console_counters-meta.js",\n'
         '                                        "front_end/panels/cons'
         'ole_counters/console_counters.js",\n'
         '                                        "front_end/panels/cove'
         'rage/coverage-meta.js",\n'
         '                                        "front_end/panels/css_'
         'overview/css_overview-meta.js",\n'
         '                                        "front_end/panels/css_'
         'overview/css_overview.js",\n'
         '                                        "front_end/panels/deve'
         'loper_resources/developer_resources-meta.js",\n'
         '                                        "front_end/panels/deve'
         'loper_resources/developer_resources.js",\n'
         '                                        "front_end/panels/emul'
         'ation/emulation-meta.js",\n'
         '                                        "front_end/panels/expl'
         'ain/explain-meta.js",\n'
         '                                        "front_end/panels/expl'
         'ain/explain.js",\n'
         '                                        "front_end/panels/issu'
         'es/components/components.js",\n'
         '                                        "front_end/panels/issu'
         'es/issues-meta.js",\n'
         '                                        "front_end/panels/issu'
         'es/issues.js",\n'
         '                                        "front_end/panels/laye'
         'r_viewer/layer_viewer-meta.js",\n'
         '                                        "front_end/panels/laye'
         'rs/layers-meta.js",\n'
         '                                        "front_end/panels/laye'
         'rs/layers.js",\n'
         '                                        "front_end/panels/ligh'
         'thouse/lighthouse-meta.js",\n'
         '                                        "front_end/panels/ligh'
         'thouse/lighthouse.js",\n'
         '                                        "front_end/panels/line'
         'ar_memory_inspector/linear_memory_inspector-meta.js",\n'
         '                                        "front_end/panels/line'
         'ar_memory_inspector/linear_memory_inspector.js",\n'
         '                                        "front_end/panels/medi'
         'a/media-meta.js",\n'
         '                                        "front_end/panels/perf'
         'ormance_monitor/performance_monitor-meta.js",\n'
         '                                        "front_end/panels/perf'
         'ormance_monitor/performance_monitor.js",\n'
         '                                        "front_end/panels/prot'
         'ocol_monitor/protocol_monitor-meta.js",\n'
         '                                        "front_end/panels/reco'
         'rder/converters/converters.js",\n'
         '                                        "front_end/panels/reco'
         'rder/extensions/extensions.js",\n'
         '                                        "front_end/panels/reco'
         'rder/injected/injected.generated.js",\n'
         '                                        "front_end/panels/reco'
         'rder/models/models.js",\n'
         '                                        "front_end/panels/reco'
         'rder/recorder-actions/recorder-actions.js",\n'
         '                                        "front_end/panels/reco'
         'rder/recorder-meta.js",\n'
         '                                        "front_end/panels/reco'
         'rder/recorder.js",\n'
         '                                        "front_end/panels/reco'
         'rder/util/util.js",\n'
         '                                        "front_end/panels/scre'
         'encast/screencast-meta.js",\n'
         '                                        "front_end/panels/scre'
         'encast/screencast.js",\n'
         '                                        "front_end/panels/secu'
         'rity/security-meta.js",\n'
         '                                        "front_end/panels/secu'
         'rity/security.js",\n'
         '                                        "front_end/panels/sens'
         'ors/sensors-meta.js",\n'
         '                                        "front_end/panels/sens'
         'ors/sensors.js",\n'
         '                                        "front_end/panels/web_'
         'audio/web_audio-meta.js",\n'
         '                                        "front_end/panels/web_'
         'audio/web_audio.js",\n'
         '                                        "front_end/panels/weba'
         'uthn/webauthn-meta.js",\n'
         '                                        "front_end/panels/weba'
         'uthn/webauthn.js",\n'
         '                                        "front_end/panels/what'
         's_new/resources/WNDT.md",\n'
         '                                        "front_end/panels/what'
         's_new/whats_new-meta.js",\n'
         '                                        "front_end/panels/what'
         's_new/whats_new.js",\n'
         '                                        "front_end/services/pu'
         'ppeteer/puppeteer.js",\n'
         '                                        "front_end/Tests.js",\n'
         '                                        "front_end/third_party'
         '/lighthouse/lighthouse-dt-bundle.js",\n'
         '                                        "front_end/third_party'
         '/lighthouse/report/report.js",\n'
         '                                        "front_end/third_party'
         '/puppeteer-replay/puppeteer-replay.js",\n'
         '                                        "front_end/third_party'
         '/puppeteer/puppeteer.js",\n'
         '                                        "front_end/trace_app.h'
         'tml",\n'
         '                                        "front_end/ui/componen'
         'ts/panel_feedback/panel_feedback.js",\n'
         '                                        "front_end/ui/componen'
         'ts/panel_introduction_steps/panel_introduction_steps.js",\n'
         '                                        "front_end/worker_app.'
         'html",\n'
         '                                      ])\n'),
        ('                                        "front_end/device_mode'
         '_emulation_frame.html",\n',
         ''),
        ('                                        "front_end/entrypoints'
         '/device_mode_emulation_frame/device_mode_emulation_frame.js",\n',
         ''),
        ('                                        "front_end/panels/sens'
         'ors/sensors-meta.js",\n',
         ''),
        ('                                        "front_end/panels/sens'
         'ors/sensors.js",\n',
         ''),
        ('                                        "front_end/panels/cove'
         'rage/coverage-meta.js",\n',
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/main/BUILD.gn': [
        ('    "MainImpl.ts",\n',
         '    "MainImpl.ts",\n'
         '    "Own.ts",\n'
         '    "OwnIcons.ts",\n'),
        ('  sources = [ "./globalAiButton.css" ]\n',
         '  sources = [\n'
         '    "./globalAiButton.css",\n'
         '    "./own.css",\n'
         '  ]\n'),
        ('    "Own.ts",\n',
         '    "Ground.ts",\n'
         '    "Own.ts",\n'),
        ('    "Ground.ts",\n',
         '    "Bar.ts",\n'
         '    "Ground.ts",\n'),
        ('    "Bar.ts",\n',
         '    "Bar.ts",\n'
         '    "Find.ts",\n'),
        ('    "./globalAiButton.css",\n',
         '    "./find.css",\n'
         '    "./globalAiButton.css",\n'),
        ('    "SimpleApp.ts",\n'
         '  ]\n'
         '\n'
         '  ts_deps = [\n',
         '    "SimpleApp.ts",\n'
         '  ]\n'
         '\n'
         '  ts_deps = [\n'
         '    "../../core/text_utils:bundle",\n'
         '    "../../models/logs:bundle",\n'
         '    "../../panels/network/forward:bundle",\n'
         '    "../../ui/legacy/components/quick_open:bundle",\n'
         '    "../../ui/reader:bundle",\n'),
        ('    "Bar.ts",\n',
         '    "Bar.ts",\n'
         '    "Devices.ts",\n'),
        ('    "SimpleApp.ts",\n'
         '  ]\n'
         '\n'
         '  ts_deps = [\n',
         '    "SimpleApp.ts",\n'
         '  ]\n'
         '\n'
         '  ts_deps = [\n'
         '    "../../panels/emulation:bundle",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/main/MainImpl.ts': [
        ("import {ExecutionContextSelector} from './ExecutionContextSele"
         "ctor.js';\n",
         "import {ExecutionContextSelector} from './ExecutionContextSele"
         "ctor.js';\n"
         "import * as Own from './Own.js';\n"),
        ('    Object.assign(Root.Runtime.hostConfig, config);\n',
         '    Object.assign(Root.Runtime.hostConfig, config);\n'
         '    Own.begin();\n'),
        ("    contextMenu.defaultSection().appendAction('freestyler.main"
         "-menu', undefined, ",
         "    helpSubMenu.appendItemsAtLocation('mainMenuHelp');\n",
         '    Own.fill(contextMenu);\n'),
        ('      initAutomaticFilesystem: true,\n',
         '      initAutomaticFilesystem: false,\n'),
        ('    ThemeSupport.ThemeSupport.instance().fetchColorsAndApplyHo'
         'stTheme();\n',
         ''),
        ("import * as UIHelpers from '../../ui/helpers/helpers.js';\n",
         ''),
        ('    Own.begin();\n',
         '    Ground.begin(config);\n'
         '    Own.begin();\n'),
        ("import * as Own from './Own.js';\n",
         "import * as Ground from './Ground.js';\n"
         "import * as Own from './Own.js';\n"),
        ('    Own.begin();\n',
         '    Own.begin(prefs);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/profiler/profiler-meta.ts': [
        ("  id: 'heap-profiler',\n",
         "  id: 'heap-profiler',\n"
         '  persistence: UI.ViewManager.ViewPersistence.CLOSEABLE,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/main/main-meta.ts': [
        ('UI.Toolbar.registerToolbarItem({\n'
         '  separator: true,\n'
         '  location: UI.Toolbar.ToolbarItemLocation.MAIN_TOOLBAR_LEFT,\n',
         '});\n'
         '\n',
         ''),
        ('UI.Toolbar.registerToolbarItem({\n'
         '  separator: true,\n'
         '  order: 96,\n',
         '});\n'
         '\n',
         ''),
        ('UI.Toolbar.registerToolbarItem({\n'
         '  condition(config) {\n'
         '    const isFlagEnabled',
         '});\n'
         '\n',
         ''),
        ('UI.Toolbar.registerToolbarItem({\n'
         '  loadItem: Common.Lazy.lazy(async () => {\n'
         '    const Main = await loadMainModule();\n'
         '    return new Main.MainImpl.SettingsButtonProvider();',
         '});\n'
         '\n',
         ''),
        ('  category: Common.Settings.SettingCategory.APPEARANCE,\n'
         '  title: i18nLazyString(UIStrings.theme),\n',
         '  title: i18nLazyString(UIStrings.theme),\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/inspector_main/inspector_main-meta.ts': [
        ('UI.Toolbar.registerToolbarItem({\n'
         '  loadItem: Common.Lazy.lazy(async () => {\n'
         '    const InspectorMain = await loadInspectorMainModule();\n'
         '    return new InspectorMain.OutermostTargetSelector',
         '});\n'
         '\n',
         ''),
        ('UI.Toolbar.registerToolbarItem({\n'
         '  async loadItem() {\n'
         '    const InspectorMain = await loadInspectorMainModule();\n'
         '    return new InspectorMain.InspectorMain.NodeIndicatorProvid'
         'er',
         '});\n'
         '\n',
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/NetworkDataGridNode.ts': [
        ("      if (!this.#requestInternal.url().startsWith('data')) {\n",
         '      const one = owned(this.#requestInternal);\n'
         '      input.owner = one && badge(one) || undefined;\n'
         "      if (!this.#requestInternal.url().startsWith('data')) {\n"),
        ('    super.createCells(trElement);\n',
         '    super.createCells(trElement);\n'
         '    fit(this.dataGrid as DataGrid.DataGrid.DataGridImpl<unknow'
         'n>| null, trElement);\n'),
        ('    super.createCells(trElement);\n',
         "    trElement.classList.toggle('network-owned-row', Boolean(ow"
         'ned(this.#requestInternal, () => this.refresh())?.name));\n'
         '    super.createCells(trElement);\n'),
        ('              @click=${input.onLinkClick}>${input.text}</butto'
         'n>` : input.text}\n',
         '              @click=${input.onLinkClick}>${input.text}</butto'
         'n>` : input.owner ? html`\n'
         '      <span class="network-named"><span class=${input.text.len'
         "gth < 8 ? 'short' : ''}>${input.text}</span>${input.owner}</sp"
         'an>` : input.text}\n'),
        ('  subtitle?: string;\n',
         '  owner?: HTMLElement;\n'
         '  subtitle?: string;\n'),
        ('const {classMap, ifDefined} = Directives;\n',
         "import {badge, owned} from './Owned.js';\n"
         "import {fit} from './Widths.js';\n"
         'const {classMap, ifDefined} = Directives;\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/NetworkLogView.ts': [
        ('        filter = NetworkLogView.#requestHostAndPathFilter.bind'
         '(\n'
         '            null, new RegExp(Platform.StringUtilities.escapeFo'
         "rRegExp(text), 'i'));\n",
         '        const word = new RegExp(Platform.StringUtilities.escap'
         "eForRegExp(text), 'i');\n"
         '        filter = (request: SDK.NetworkRequest.NetworkRequest):'
         ' boolean =>\n'
         '            NetworkLogView.#requestHostAndPathFilter(word, req'
         'uest) || named(request, word);\n'),
        ('    this.#networkLogLargeRowsSetting.addChangeListener(updateR'
         'owHeight.bind(this), this);\n',
         '    heard(request => this.nodeForRequest(request)?.refresh());'
         '\n'
         '    this.#networkLogLargeRowsSetting.addChangeListener(updateR'
         'owHeight.bind(this), this);\n'),
        ("import type {NetworkWaterfallColumn} from './NetworkWaterfallC"
         "olumn.js';\n",
         "import {heard, named} from './Owned.js';\n"
         "import type {NetworkWaterfallColumn} from './NetworkWaterfallC"
         "olumn.js';\n"),
        ("import type {NetworkWaterfallColumn} from './NetworkWaterfallColum"
         "n.js';\n",
         "import type {NetworkWaterfallColumn} from './NetworkWaterfallColum"
         "n.js';\n"
         "import {offer} from './Told.js';\n"),
        ('    contextMenu.appendApplicableItems(request);\n'
         '    const filtered = this.#filterBar.hasActiveFilter();\n',
         '    contextMenu.appendApplicableItems(request);\n'
         '    if (request) {\n'
         '      offer(contextMenu, request);\n'
         '    }\n'
         '    const filtered = this.#filterBar.hasActiveFilter();\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/network.ts': [
        ('  RequestConditionsDrawer,\n',
         '  Owned,\n'
         '  RequestConditionsDrawer,\n'),
        ("import * as RequestConditionsDrawer from './RequestConditionsD"
         "rawer.js';\n",
         "import * as Owned from './Owned.js';\n"
         "import * as RequestConditionsDrawer from './RequestConditionsD"
         "rawer.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/NetworkLogViewColumns.ts': [
        ('      allowInSortByEvenWhenHidden: columnConfig.allowInSortByE'
         'venWhenHidden,\n',
         "      minWidth: columnConfig.id === 'name' ? 90 : undefined,\n"
         "      tightWidth: columnConfig.id === 'name' ? 52 : undefined,"
         '\n'
         '      allowInSortByEvenWhenHidden: columnConfig.allowInSortByE'
         'venWhenHidden,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/BUILD.gn': [
        ('    "../../ui/lit:bundle",\n'
         '    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n',
         '    "../../ui/reader:bundle",\n'
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/ConsoleViewMessage.ts': [
        ('  private linkifyStringAsFragment(string: string): LitTemplate'
         ' {\n',
         '  private readable(text: string, written = text): LitTemplate '
         '{\n'
         '    const inside = this.linkifyStringAsFragment(written);\n'
         '    if (!Reading.Decode.sure(text)) {\n'
         '      return inside;\n'
         '    }\n'
         '    const sign = (element?: Element): void => {\n'
         '      if (element) {\n'
         '        Reading.Reads.sign(element, {text, changed: () => this'
         '.messageResized({data: element as HTMLElement} as never)});\n'
         '      }\n'
         '    };\n'
         '    return html`<span ${ref(sign)}>${inside}</span>`;\n'
         '  }\n'
         '\n'
         '  private linkifyStringAsFragment(string: string): LitTemplate'
         ' {\n'),
        ('            parts.push(this.linkifyStringAsFragment(token.valu'
         'e));\n',
         '            parts.push(this.readable(token.value));\n'),
        ('      this.linkifyStringAsFragment(text)}</span>`;\n',
         '      this.readable(description, text)}</span>`;\n'),
        ('    void contextMenu.show();\n',
         '    Reading.Reads.items(contextMenu, event);\n'
         '    void contextMenu.show();\n'),
        ('        parts.push(this.linkifyStringAsFragment(parameters[i].'
         "description || ''));\n",
         '        parts.push(this.readable(parameters[i].description || '
         "''));\n"),
        ('const {ifDefined, styleMap, until} = Directives;\n',
         'const {ifDefined, ref, styleMap, until} = Directives;\n'),
        ("import * as Settings from '../../ui/settings/settings.js';\n",
         "import * as Reading from '../../ui/reader/reader.js';\n"
         "import * as Settings from '../../ui/settings/settings.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/consoleView.css': [
        ('    --override-error-text-color: HighlightText;\n'
         '  }\n'
         '}\n',
         '    --override-error-text-color: HighlightText;\n'
         '  }\n'
         '}\n'
         '\n'
         '.r-reads {\n'
         '  text-decoration: underline dotted;\n'
         '  text-decoration-color: var(--own-third);\n'
         '  text-decoration-thickness: 1px;\n'
         '  text-underline-offset: 3px;\n'
         '}\n'
         '\n'
         '.r-opened {\n'
         '  display: inline-block;\n'
         '  width: 100%;\n'
         '  white-space: normal;\n'
         '}\n'
         '\n'
         '.r-said {\n'
         '  display: inline-flex;\n'
         '  align-items: center;\n'
         '  margin-left: 5px;\n'
         '  color: var(--own-third);\n'
         '  vertical-align: -2px;\n'
         '\n'
         '  .r-glyph {\n'
         '    width: 12px;\n'
         '    height: 12px;\n'
         '  }\n'
         '}\n'
         '\n'
         '.r-value:has(> .r-note) {\n'
         '  display: flex;\n'
         '  flex: 1 1 auto;\n'
         '  align-items: center;\n'
         '  min-width: 0;\n'
         '\n'
         '  > .r-string {\n'
         '    flex: 0 4 auto;\n'
         '    min-width: 32px;\n'
         '    overflow: hidden;\n'
         '    text-overflow: ellipsis;\n'
         '  }\n'
         '}\n'
         '\n'
         '\n'
         '.r-free .r-row {\n'
         '  position: relative;\n'
         '  align-items: flex-start;\n'
         '  min-height: 20px;\n'
         '}\n'
         '\n'
         '.r-free .r-value:has(> .r-hint) {\n'
         '  flex: 1 1 0;\n'
         '  flex-wrap: wrap;\n'
         '  gap: 0 12px;\n'
         '\n'
         '  > .r-string {\n'
         '    flex: 0 1 auto;\n'
         '    max-width: 100%;\n'
         '  }\n'
         '\n'
         '  > .r-hint {\n'
         '    display: block;\n'
         '    padding-left: 0;\n'
         '    line-height: 18px;\n'
         '    white-space: normal;\n'
         '    overflow-wrap: anywhere;\n'
         '  }\n'
         '}\n'
         '\n'
         '.r-note {\n'
         '  display: inline-flex;\n'
         '  flex: 0 1 auto;\n'
         '  align-items: center;\n'
         '  min-width: 0;\n'
         '  max-width: 100%;\n'
         '  box-sizing: border-box;\n'
         '\n'
         '  > span:first-child {\n'
         '    min-width: 0;\n'
         '    overflow: hidden;\n'
         '    text-overflow: ellipsis;\n'
         '  }\n'
         '\n'
         '  > span:has(> .r-write) {\n'
         '    flex: 1 0 auto;\n'
         '    overflow: visible;\n'
         '  }\n'
         '\n'
         '  > .r-said {\n'
         '    flex: none;\n'
         '  }\n'
         '}\n'
         '\n'
         '.r-free .r-note > span:first-child:has(+ .r-said) {\n'
         '  padding-right: 17px;\n'
         '\n'
         '  + .r-said {\n'
         '    margin-left: -12px;\n'
         '  }\n'
         '}\n'
         '\n'
         '.r-write {\n'
         '  box-sizing: border-box;\n'
         '  max-width: 100%;\n'
         '  height: 18px;\n'
         '  margin: -1px -4px;\n'
         '  padding: 0 4px;\n'
         '  border: 0;\n'
         '  border-radius: 5px;\n'
         '  outline: 0;\n'
         '  font: inherit;\n'
         '  color: var(--own-ink);\n'
         '  background: var(--own-over);\n'
         '}\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/components/data_grid/DataGrid.ts': [
        ('  allowInSortByEvenWhenHidden?: boolean;\n',
         '  minWidth?: number;\n'
         '  tightWidth?: number;\n'
         '  wishWidth?: number;\n'
         '  allowInSortByEvenWhenHidden?: boolean;\n'),
        ('    if (leftColumn.weight && rightColumn.weight) {\n',
         '    if (given) {\n'
         '      const free = this.visibleColumnsArray.map((column, index'
         ') => ({column, index})).filter(one => !one.column.fixedWidth);'
         '\n'
         '      const weights = free.reduce((sum, one) => sum + (one.col'
         'umn.weight ?? 0), 0);\n'
         '      const widths = free.reduce((sum, one) => sum + this.getP'
         'referredWidth(one.index), 0);\n'
         '      for (const {column, index} of free) {\n'
         '        column.weight = this.getPreferredWidth(index) * weight'
         's / widths;\n'
         '      }\n'
         '    } else if (leftColumn.weight && rightColumn.weight) {\n'),
        ('    const leftMinimum = leftEdgeOfPreviousColumn + ColumnResiz'
         'ePadding;\n'
         '    const rightMaximum = rightEdgeOfNextColumn - ColumnResizeP'
         'adding;\n',
         '    const least = (index: number): number =>\n'
         '        Math.max(ColumnResizePadding, Math.min(this.visibleCol'
         'umnsArray[index].minWidth ?? 0, this.getPreferredWidth(index))'
         ');\n'
         '    const leftMinimum = leftEdgeOfPreviousColumn + least(leftC'
         'ellIndex);\n'
         '    let rightMaximum = rightEdgeOfNextColumn - least(rightCell'
         'Index);\n'
         '    let given = 0;\n'
         '    if (this.resizeMethod === ResizeMethod.LAST) {\n'
         '      for (let i = rightCellIndex - 1; i > leftCellIndex; --i)'
         ' {\n'
         '        const width = this.getPreferredWidth(i);\n'
         '        const give = this.visibleColumnsArray[i].fixedWidth ? '
         '0 : Math.max(0, Math.min(width - least(i), dragPoint - rightMa'
         'ximum - given));\n'
         '        if (give) {\n'
         '          this.setPreferredWidth(i, width - give);\n'
         '          given += give;\n'
         '        }\n'
         '      }\n'
         '      rightEdgeOfNextColumn += given;\n'
         '      rightMaximum += given;\n'
         '    }\n'),
        ('    const rightEdgeOfNextColumn =\n',
         '    let rightEdgeOfNextColumn =\n'),
        ('    this.positionResizers();\n'
         '  }\n',
         '    this.positionResizers();\n'
         '  }\n'
         '\n'
         '  #share(widths: number[], isTight = false): void {\n'
         '    const columns = this.visibleColumnsArray;\n'
         '    const least = (i: number): number => columns[i].fixedWidth'
         ' ? widths[i] : Math.max(ColumnResizePadding, (isTight ? column'
         's[i].tightWidth : undefined) ?? columns[i].minWidth ?? 0);\n'
         '    let need = widths.reduce((sum, width, i) => sum + Math.max'
         '(0, least(i) - width), 0);\n'
         '    const spare = widths.map((width, i) => Math.max(0, width -'
         ' least(i)));\n'
         '    const all = spare.reduce((sum, one) => sum + one, 0);\n'
         '    if (need && all < need && !isTight) {\n'
         '      this.#share(widths, true);\n'
         '      return;\n'
         '    }\n'
         '    if (!need) {\n'
         '      return;\n'
         '    }\n'
         '    if (all < need) {\n'
         '      const fixed = widths.reduce((sum, width, i) => sum + (co'
         'lumns[i].fixedWidth ? width : 0), 0);\n'
         '      const total = widths.reduce((sum, width) => sum + width,'
         ' 0) - fixed;\n'
         '      const wanted = widths.reduce((sum, _, i) => sum + (colum'
         'ns[i].fixedWidth ? 0 : least(i)), 0);\n'
         '      let left = total;\n'
         '      let last = -1;\n'
         '      for (let i = 0; i < widths.length; ++i) {\n'
         '        if (!columns[i].fixedWidth) {\n'
         '          widths[i] = Math.floor(least(i) * total / wanted);\n'
         '          left -= widths[i];\n'
         '          last = i;\n'
         '        }\n'
         '      }\n'
         '      if (last >= 0) {\n'
         '        widths[last] += left;\n'
         '      }\n'
         '      return;\n'
         '    }\n'
         '    const part = need / all;\n'
         '    for (let i = 0; i < widths.length; ++i) {\n'
         '      const give = Math.min(need, Math.ceil(spare[i] * part));'
         '\n'
         '      widths[i] = Math.max(widths[i], least(i)) - give;\n'
         '      need -= give;\n'
         '    }\n'
         '  }\n'
         '\n'
         '  #wish(widths: number[]): void {\n'
         '    const columns = this.visibleColumnsArray;\n'
         '    const at = columns.findIndex((column, i) => (column.wishWi'
         'dth ?? 0) > widths[i]);\n'
         '    if (at < 0 || this.columnWeightsSetting?.get()[columns[at]'
         '.id]) {\n'
         '      return;\n'
         '    }\n'
         '    for (let i = columns.length - 1; i >= 0; --i) {\n'
         '      const spare = i === at || columns[i].fixedWidth ? 0 : wi'
         'dths[i] - Math.max(ColumnResizePadding * 2, columns[i].minWidt'
         'h ?? 0);\n'
         '      const give = Math.max(0, Math.min(spare, (columns[at].wi'
         'shWidth ?? 0) - widths[at]));\n'
         '      widths[i] -= give;\n'
         '      widths[at] += give;\n'
         '    }\n'
         '  }\n'
         '\n'
         '  widen(id: string, width: number, wish = false): void {\n'
         '    const column = this.columns[id];\n'
         "    const which = wish ? 'wishWidth' : 'minWidth';\n"
         '    if (!column || (column[which] ?? 0) >= width) {\n'
         '      return;\n'
         '    }\n'
         '    column[which] = width;\n'
         '    if (!this.#widening) {\n'
         '      this.#widening = true;\n'
         '      window.requestAnimationFrame(() => {\n'
         '        this.#widening = false;\n'
         '        this.applyColumnWeights();\n'
         '      });\n'
         '    }\n'
         '  }\n'),
        ('      this.setPreferredWidth(i, width);\n',
         '      widths.push(width);\n'
         '    }\n'
         '    this.#share(widths);\n'
         '    this.#wish(widths);\n'
         '    for (let i = 0; i < widths.length; ++i) {\n'
         '      this.setPreferredWidth(i, widths[i]);\n'),
        ('    let lastOffset = 0;\n',
         '    let lastOffset = 0;\n'
         '    const widths: number[] = [];\n'),
        ('  private readonly dataTable: HTMLTableElement;\n',
         '  #widening = false;\n'
         '  private readonly dataTable: HTMLTableElement;\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/settings/BUILD.gn': [
        ('    "../../ui/lit:bundle",\n',
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/reader:bundle",\n'),
        ('    "SettingsScreen.ts",\n',
         '    "SettingsPage.ts",\n'
         '    "SettingsScreen.ts",\n'),
        ('    "settingsScreen.css",\n',
         '    "settingsCards.css",\n'
         '    "settingsPage.css",\n'
         '    "settingsScreen.css",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/settings/FrameworkIgnoreListSettingsTab.ts': [
        ('  constructor(view: View = DEFAULT_VIEW) {\n',
         '  constructor(view: View = IGNORE_VIEW) {\n'),
        ("import settingsScreenStyles from './settingsScreen.css.js';\n",
         "import {IGNORE_VIEW} from './SettingsPage.js';\n"
         "import settingsScreenStyles from './settingsScreen.css.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/settings/KeybindsSettingsTab.ts': [
        ('  constructor(view: View = DEFAULT_VIEW) {\n',
         '  constructor(view: View = KEYS_VIEW) {\n'),
        ("import settingsScreenStyles from './settingsScreen.css.js';\n",
         "import {KEYS_VIEW} from './SettingsPage.js';\n"
         "import settingsScreenStyles from './settingsScreen.css.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/elementsPanel.css': [
        ('  flex-shrink: 0;\n'
         '}\n',
         '  flex-shrink: 0;\n'
         '}\n'
         '\n'
         '#elements-crumbs {\n'
         '  display: flex;\n'
         '  flex: none;\n'
         '  align-items: center;\n'
         '\n'
         '  > :first-child {\n'
         '    flex: 1;\n'
         '    min-width: 0;\n'
         '  }\n'
         '}\n'
         '\n'
         '.elements-options {\n'
         '  display: grid;\n'
         '  flex: none;\n'
         '  place-items: center;\n'
         '  width: 28px;\n'
         '  height: 24px;\n'
         '  margin-right: 4px;\n'
         '  padding: 0;\n'
         '  border: 0;\n'
         '  border-radius: 7px;\n'
         '  color: var(--own-second);\n'
         '  background: transparent;\n'
         '\n'
         '  &:hover {\n'
         '    color: var(--own-ink);\n'
         '    background: var(--own-soft);\n'
         '  }\n'
         '\n'
         '  .r-glyph {\n'
         '    width: 16px;\n'
         '    height: 16px;\n'
         '    background: currentcolor;\n'
         '    mask: var(--r-glyph) center / contain no-repeat;\n'
         '  }\n'
         '}\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/NetworkPanel.ts': [
        ('    this.filterBar.show(panel.contentElement);\n',
         '    this.filterBar.show(networkToolbarContainer);\n'),
        ('    this.setupToolbarButtons(splitWidget);\n',
         '    this.setupToolbarButtons();\n'),
        ('  private setupToolbarButtons(splitWidget: UI.SplitWidget.Spli'
         'tWidget): void {\n',
         '    updateShowOptionsToGenerateHarWithSensitiveData();\n'
         '  }\n',
         '  private setupToolbarButtons(): void {\n'
         '    const settings = Common.Settings.Settings.instance();\n'
         '    const all = UI.FilterBar.NamedBitSetFilterUI.ALL_TYPES;\n'
         '    const kinds = settings.createSetting<Record<string, boolea'
         "n>>('network-resource-type-filters', {});\n"
         '    const kind = new UI.Toolbar.ToolbarMenuButton(menu => {\n'
         '      const chosen = kinds.get();\n'
         '      const none = !Object.keys(chosen).length || Boolean(chos'
         'en[all]);\n'
         '      menu.headerSection().appendCheckboxItem(\n'
         "          'All types', () => kinds.set({[all]: true}), {checke"
         'd: none, jslogContext: all});\n'
         '      for (const category of Object.values(Common.ResourceType'
         '.resourceCategories)) {\n'
         '        menu.defaultSection().appendCheckboxItem(category.titl'
         'e(), () => {\n'
         '          const next = {...chosen, [category.name]: !chosen[ca'
         'tegory.name]};\n'
         '          delete next[all];\n'
         '          kinds.set(Object.values(next).some(Boolean) ? next :'
         ' {[all]: true});\n'
         '        }, {checked: !none && Boolean(chosen[category.name]), '
         "jslogContext: 'kind'});\n"
         '      }\n'
         "    }, undefined, true, 'network-kind');\n"
         '    const name = (): void => {\n'
         '      const chosen = Object.values(Common.ResourceType.resourc'
         'eCategories).filter(({name}) => kinds.get()[name]);\n'
         "      kind.setText(kinds.get()[all] || !chosen.length ? 'All' "
         ':\n'
         '                       chosen.length === 1            ? chosen'
         '[0].shortTitle() :\n'
         '                                                        `${cho'
         'sen.length} types`);\n'
         '    };\n'
         '    kinds.addChangeListener(name);\n'
         '    name();\n'
         '\n'
         '    const more = new UI.Toolbar.ToolbarMenuButton(menu => {\n'
         '      const check = (title: string, setting: Common.Settings.S'
         'etting<boolean>): void => {\n'
         '        menu.defaultSection().appendCheckboxItem(\n'
         '            title, () => setting.set(!setting.get()), {checked'
         ": setting.get(), jslogContext: 'check'});\n"
         '      };\n'
         "      check('Keep the list when the page changes', this.preser"
         'veLogSetting);\n'
         "      check('Load without the cache', settings.resolve(SDK.SDK"
         'Settings.cacheDisabledSettingDescriptor));\n'
         "      check('Timeline', this.#networkLogShowOverviewSetting);\n"
         "      check('Large rows', this.#networkLogLargeRowsSetting);\n"
         "      check('Pictures while it loads', this.networkRecordFilmS"
         'tripSetting);\n'
         '      const manager = SDK.NetworkManager.MultitargetNetworkMan'
         'ager.instance();\n'
         "      const speed = menu.viewSection().appendSubMenuItem('Spee"
         "d', false, 'speed');\n"
         '      for (const [title, conditions] of [\n'
         "             ['As it is', SDK.NetworkManager.NoThrottlingCondi"
         'tions],\n'
         "             ['Fast 4G', SDK.NetworkManager.Fast4GConditions],"
         '\n'
         "             ['Slow 4G', SDK.NetworkManager.Slow4GConditions],"
         '\n'
         "             ['3G', SDK.NetworkManager.Slow3GConditions],\n"
         "             ['No network', SDK.NetworkManager.OfflineConditio"
         'ns],\n'
         '      ] as const) {\n'
         '        speed.defaultSection().appendCheckboxItem(\n'
         '            title, () => manager.setNetworkConditions(conditio'
         'ns),\n'
         '            {checked: manager.networkConditions().key === cond'
         "itions.key, jslogContext: 'speed'});\n"
         '      }\n'
         '      const file = menu.footerSection();\n'
         "      file.appendItem('Search in all requests', () => void thi"
         "s.searchToggleClick(), {jslogContext: 'search'});\n"
         "      file.appendItem('Save as HAR', () => void this.networkLo"
         'gView.exportAll({sanitize: true}),\n'
         "                      {jslogContext: 'export-har'});\n"
         "      file.appendItem('Open HAR', () => this.#settingsPaneOutp"
         "ut.openFileSelector?.(), {jslogContext: 'import-har'});\n"
         "    }, true, true, 'network-more', 'gear');\n"
         "    more.setTitle('Options');\n"
         '\n'
         '    this.panelToolbar.appendToolbarItem(UI.Toolbar.Toolbar.cre'
         'ateActionButton(this.toggleRecordAction));\n'
         '    this.panelToolbar.appendToolbarItem(UI.Toolbar.Toolbar.cre'
         "ateActionButton('network.clear'));\n"
         '    this.rightToolbar.appendToolbarItem(new UI.Toolbar.Toolbar'
         'Item(this.progressBarContainer));\n'
         '    this.rightToolbar.appendToolbarItem(kind);\n'
         '    this.rightToolbar.appendToolbarItem(more);\n'
         '  }\n'),
        ("createSetting('network-log-show-overview', true)",
         "createSetting('network-log-show-overview', false)"),
        ('    panel.setDefaultFocusedChild(this.filterBar);\n',
         '    panel.setDefaultFocusedChild(this.filterBar);\n'
         '    new ResizeObserver(() => this.splitWidget.setVertical(wind'
         'ow.innerWidth >= 640)).observe(this.element);\n'),
        ('      this.networkLogView.switchViewMode(!this.splitWidget.isR'
         'esizable());\n',
         '      this.networkLogView.switchViewMode(!this.splitWidget.isR'
         'esizable() || window.innerWidth < 640);\n'),
        ("import {NetworkItemView} from './NetworkItemView.js';\n",
         "import {RequestReader as NetworkItemView} from './RequestReade"
         "r.js';\n"),
        ('    this.networkItemView.show(this.detailsWidget.element);\n'
         '    this.splitWidget.showBoth();\n',
         '    this.networkItemView.show(this.detailsWidget.element);\n'
         '    this.#place();\n'),
        ('  hideRequestPanel(): void {\n',
         '  #place(): void {\n'
         '    if (window.innerWidth < 640) {\n'
         '      this.splitWidget.hideSidebar();\n'
         '    } else {\n'
         '      this.networkLogView.switchViewMode(false);\n'
         '      this.splitWidget.showBoth();\n'
         '    }\n'
         '  }\n'
         '\n'
         '  #step(by: number): void {\n'
         '    const grid = this.networkLogView.columns().dataGrid();\n'
         '    const next = by < 0 ? grid.selectedNode?.traversePreviousN'
         'ode(true) : grid.selectedNode?.traverseNextNode(true);\n'
         '    next?.revealAndSelect();\n'
         '  }\n'
         '\n'
         '  hideRequestPanel(): void {\n'),
        ('    if (this.splitWidget.showMode() === UI.SplitWidget.ShowMod'
         'e.BOTH && !shownTab && !takeFocus) {\n',
         '    if (this.networkItemView?.request() === this.currentReques'
         't && !shownTab) {\n'
         '      if (takeFocus) {\n'
         '        this.networkItemView?.focus();\n'
         '      }\n'),
        ('  private updateNetworkItemView(): void {\n'
         '    if (this.splitWidget.showMode() === UI.SplitWidget.ShowMod'
         'e.BOTH) {\n',
         '  private updateNetworkItemView(): void {\n'
         '    if (this.networkItemView) {\n'),
        ("    this.detailsWidget.element.classList.add('network-details-"
         "view');\n",
         "    this.detailsWidget.element.classList.add('network-details-"
         "view');\n"
         '    NetworkItemView.step = by => this.#step(by);\n'
         '    NetworkItemView.leave = () => this.hideRequestPanel();\n'
         '    let narrow = window.innerWidth < 640;\n'
         '    new ResizeObserver(() => {\n'
         '      if (narrow !== window.innerWidth < 640) {\n'
         '        narrow = !narrow;\n'
         '        if (this.networkItemView) {\n'
         '          this.#place();\n'
         '          this.#updateUI();\n'
         '        }\n'
         '      }\n'
         '    }).observe(this.element);\n'),
        ("    }, true, true, 'network-more', 'gear');\n",
         "    }, true, true, 'network-more', 'r-sliders');\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/ConsoleView.ts': [
        ('      showSettingsPane: this.showSettingsPaneSetting.get(),\n',
         '      showSettingsPane: false,\n'),
        ('          .accessibleExpanded=${input.showSettingsPaneSetting.'
         'get()}\n'
         "          jslog=${VisualLogging.toggleSubpane('console-setting"
         "s').track({click: true})}\n"
         '          ${bindToSetting(input.showSettingsPaneSetting, {jslo'
         'g: false})}>\n',
         "          @click=${(event: Event) => Reading.Options.open('con"
         "sole', event.currentTarget as HTMLElement)}>\n"),
        ("          .iconName=${'gear'}\n"
         "          .toggledIconName=${'gear-filled'}\n"
         '          .toggleType=${Buttons.Button.ToggleType.PRIMARY}\n'
         '          .variant=${Buttons.Button.Variant.ICON_TOGGLE}\n',
         "          .iconName=${'r-sliders'}\n"
         '          .variant=${Buttons.Button.Variant.ICON}\n'),
        ('    void contextMenu.show();\n'
         '  }\n',
         '    Reading.Reads.items(contextMenu, event);\n'
         '    void contextMenu.show();\n'
         '  }\n'),
        ("    this.element.classList.add('console-view');\n",
         "    this.element.classList.add('console-view');\n"
         '    Reading.Reads.watch(this.element);\n'),
        ("import * as Settings from '../../ui/settings/settings.js';\n",
         "import * as Reading from '../../ui/reader/reader.js';\n"
         "import * as Settings from '../../ui/settings/settings.js';\n"),
        ('      <devtools-button\n'
         '          class="toolbar-button"\n'
         "          .iconName=${input.isSidebarOpen ? 'left-panel-close'"
         " : 'left-panel-open'}\n",
         '      <devtools-button class="toolbar-button" ${bindToAction(\''
         "console.clear')}></devtools-button>\n",
         '      <devtools-button class="toolbar-button" ${bindToAction(\''
         "console.clear')}></devtools-button>\n"),
        ('      <devtools-button\n'
         '          class="toolbar-button"\n'
         "          .iconName=${input.allCollapsed ? 'expand' : 'compres"
         "s'}\n",
         '      <div class="toolbar-divider"></div>\n'
         '      ${input.textFilterUI.element}\n',
         '      ${input.textFilterUI.element}\n'),
        ('      <devtools-icon\n'
         '          name="info"\n'
         '          class="console-sidebar-levels-info"\n',
         '      <div class="toolbar-divider"></div>\n'
         '      <div class="toolbar-text dimmed"',
         '      ${input.contextSelectorToolbarItem.element}\n'
         '      <div>\n'
         '        ${renderProgress(input.progress)}\n'
         '      </div>\n'
         '      <div class="toolbar-text dimmed"'),
        ('      if (this.#isDetached) {\n'
         '        this.#needsRefilterOnShow = true;\n'
         '        return;\n'
         '      }\n'
         '      this.onFilterChanged();\n'
         '    });\n',
         '      if (this.#isDetached) {\n'
         '        this.#needsRefilterOnShow = true;\n'
         '        return;\n'
         '      }\n'
         '      if (this.filter.currentFilter.parsedFilters.length) {\n'
         '        this.onFilterChanged();\n'
         '      }\n'
         '    });\n'),
        ('    this.scheduledRefreshPromiseForTest = this.viewportThrottl'
         'er.schedule(this.invalidateViewport.bind(this));\n',
         '    const wait = this.#drawnAt + this.#drawingTook * 6 - perfo'
         'rmance.now();\n'
         '    if (wait > 0) {\n'
         '      this.#drawLater ??= window.setTimeout(() => {\n'
         '        this.#drawLater = undefined;\n'
         '        this.scheduleViewportRefresh();\n'
         '      }, wait);\n'
         '      return;\n'
         '    }\n'
         '    this.scheduledRefreshPromiseForTest = this.viewportThrottl'
         'er.schedule(async () => {\n'
         '      const began = performance.now();\n'
         '      await this.invalidateViewport();\n'
         '      this.#drawnAt = performance.now();\n'
         '      this.#drawingTook = this.#drawnAt - began;\n'
         '    });\n'),
        ('  private scheduleViewportRefresh(): void {\n',
         '  #drawnAt = 0;\n'
         '  #drawingTook = 0;\n'
         '  #drawLater?: number;\n'
         '\n'
         '  private scheduleViewportRefresh(): void {\n'),
        ('        this.viewport.setStickToBottom(this.isScrolledToBottom'
         '());\n'
         '      }\n'
         '      if (this.maybeDirtyWhileMuted) {\n',
         '        const marked = this.messagesElement.getComponentSelect'
         'ion();\n'
         '        this.viewport.setStickToBottom(this.isScrolledToBottom'
         '() && (!marked || marked.isCollapsed));\n'
         '      }\n'
         '      if (this.maybeDirtyWhileMuted) {\n'),
        ('  private updateStickToBottomOnPointerDown(isRightClick?: bool'
         'ean): void {\n',
         '  async reach(message: SDK.ConsoleModel.ConsoleMessage): Promi'
         'se<void> {\n'
         '    const at = (): number => {\n'
         '      const own = this.visibleViewMessages.findIndex(one => on'
         'e.consoleMessage() === message);\n'
         '      return own < 0 ? this.visibleViewMessages.findIndex(\n'
         '                           one => one.consoleMessage().message'
         'Text === message.messageText) :\n'
         '                       own;\n'
         '    };\n'
         '    if (at() < 0) {\n'
         '      this.filter.reset();\n'
         '      this.filter.messageLevelFiltersSetting.set(ConsoleFilter'
         '.allLevelsFilterValue());\n'
         '      this.updateMessageList();\n'
         '    }\n'
         '    for (let left = 40; left && at() < 0; --left) {\n'
         '      await new Promise(go => window.setTimeout(go, 50));\n'
         '    }\n'
         '    const index = at();\n'
         '    if (index < 0) {\n'
         '      return;\n'
         '    }\n'
         '    this.viewport.setStickToBottom(false);\n'
         '    this.viewport.scrollItemIntoView(index);\n'
         '    const element = this.visibleViewMessages[index].element();'
         '\n'
         "    element.scrollIntoView({block: 'center'});\n"
         "    element.animate([{background: 'var(--own-over)'}, {backgro"
         "und: 'transparent'}], {duration: 900, easing: 'ease-out'});\n"
         '  }\n'
         '\n'
         '  private updateStickToBottomOnPointerDown(isRightClick?: bool'
         'ean): void {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/application/ApplicationPanelSidebar.ts': [
        ('      {title: i18nString(UIStrings.application), jslogContext:'
         " 'application', children: this.#applicationChildren},\n",
         '        children: this.resourcesSection.topLevelFrameTreeEleme'
         'nts(),\n'
         '      },\n',
         '      {\n'
         "        title: i18n.i18n.lockedString('Kept by this site'),\n"
         "        jslogContext: 'storage',\n"
         '        children: [\n'
         '          this.cookieListTreeElement,\n'
         '          this.localStorageListTreeElement,\n'
         '          this.sessionStorageListTreeElement,\n'
         '          this.indexedDBListTreeElement,\n'
         '          this.cacheStorageListTreeElement,\n'
         '        ],\n'
         '      },\n'
         '      {\n'
         '        title: i18nString(UIStrings.application),\n'
         "        jslogContext: 'application',\n"
         '        children: [this.storageTreeElement, this.serviceWorker'
         'sTreeElement, this.#manifestTreeElement].filter(\n'
         '            one => one !== undefined),\n'
         '      },\n'),
        ("  application: 'Application',\n",
         "  application: 'This site',\n"),
        ("  storage: 'Storage',\n",
         "  storage: 'Storage used',\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/application/application-meta.ts': [
        ("  application: 'Application',\n",
         "  application: 'Storage',\n"),
        ('    return Resources.ResourcesPanel.ResourcesPanel.instance();'
         '\n',
         '    return Resources.Kept.Kept.instance();\n'),
        ('UI.ActionRegistration.registerActionExtension({\n'
         '  category: UI.ActionRegistration.ActionCategory.RESOURCES,\n'
         "  actionId: 'resources.clear',\n",
         '    return new Resources.StorageView.StorageRevealer();\n'
         '  },\n'
         '});\n',
         ''),
        ('function maybeRetrieveContextTypes<T',
         '  return getClassCallBack(loadedResourcesModule);\n'
         '}\n'
         '\n',
         ''),
        ("import * as Common from '../../core/common/common.js';\n",
         "import '../../core/common/common.js';\n"
         "import '../../core/sdk/sdk.js';\n"),
        ("import * as SDK from '../../core/sdk/sdk.js';\n",
         ''),
        ("import * as PreloadingHelper from './preloading/helper/helper."
         "js';\n",
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/SourcesPanel.ts': [
        ('    UI.Context.Context.instance().setFlavor(Workspace.UISource'
         'Code.UISourceCode, uiSourceCode);\n'
         '    if (!this.#showSourcesViewInWrapper &&\n',
         '    UI.Context.Context.instance().setFlavor(Workspace.UISource'
         'Code.UISourceCode, uiSourceCode);\n'
         '    if (window.innerWidth < 640) {\n'
         '      this.#setNavigatorSidebarOpen(false);\n'
         '      return;\n'
         '    }\n'
         '    if (!this.#showSourcesViewInWrapper &&\n'),
        ('      const copyDecodedValueHandler = async(): Promise<void> ='
         '> {\n',
         '                                         copyDecodedValueHandl'
         "er, {jslogContext: 'copy-object'});\n",
         '      const copyWhole = async(form: string): Promise<void> => '
         '{\n'
         '        const result = await remoteObject.callFunctionJSON(\n'
         '            SDK.PageFunctions.toStringForClipboard, [{value: {'
         'subtype: remoteObject.subtype, indent, form}}]);\n'
         '        inspectorFrontendHost.copyText(result ?? remoteObject.'
         'description);\n'
         '      };\n'
         "      if (remoteObject.subtype === 'node') {\n"
         '        ctxMenuClipboardSection.appendItem(i18nString(UIString'
         's.copyS, {PH1: String(copyContextMenuTitle)}),\n'
         '                                           () => void copyWhol'
         "e('json'), {jslogContext: 'copy-object'});\n"
         '      } else {\n'
         "        ctxMenuClipboardSection.appendItem('Copy as JSON', () "
         "=> void copyWhole('json'), {jslogContext: 'copy-object'});\n"
         "        ctxMenuClipboardSection.appendItem('Copy as JavaScript"
         "', () => void copyWhole('js'),\n"
         "                                           {jslogContext: 'cop"
         "y-object'});\n"
         '      }\n'),
        ('    function toStringForClipboard(this: Object, data: {subtype'
         ': string, indent: string}): string|undefined {\n',
         '        return String(this);\n'
         '      }\n'
         '    }\n',
         ''),
        ('  debuggerPausedMessage: DebuggerPausedMessage;\n'
         '  sidebarPaneStackWidget',
         '  paused: boolean;\n'
         '  stopped: UI.Widget.AnyWidget;\n'
         '  halts: UI.Widget.AnyWidget;\n'
         '  debuggerPausedMessage: DebuggerPausedMessage;\n'
         '  sidebarPaneStackWidget'),
        ('        name="sources-panel-split-view-state"\n'
         '        sidebar-initial-size="225"\n'
         '        show=${!input.isTraceApp && input.isDebuggerSidebarOpe'
         "n ? 'both' : 'main'}\n",
         '        name="sources-stopped"\n'
         '        sidebar-initial-size="0.42"\n'
         "        show=${input.paused ? 'both' : 'main'}\n"),
        ('      ${!input.isTraceApp && input.sidebarPaneStackWidget ? (i'
         'nput.isVertical ? html`\n',
         '      `) : nothing}\n'
         '    </devtools-split-view>\n',
         '      <devtools-widget slot="sidebar" ${widget(UI.Widget.Wrapp'
         'erWidget, {widget: input.paused ? input.stopped : null})}>\n'
         '      </devtools-widget>\n'
         '    </devtools-split-view>\n'
         '    <devtools-widget class="flex-none" ${widget(UI.Widget.Wrap'
         'perWidget, {widget: input.halts})}></devtools-widget>\n'),
        ('          isNavigatorSidebarOpen: this.#isNavigatorSidebarOpen'
         ',\n',
         '          isNavigatorSidebarOpen: this.#isNavigatorSidebarOpen'
         ' && !this.#aside,\n'),
        ('          onNavigatorSplitChange: (event: CustomEvent<string>)'
         ' => {\n',
         '          onNavigatorSplitChange: (event: CustomEvent<string>)'
         ' => {\n'
         '            if (this.#aside) {\n'
         '              return;\n'
         '            }\n'),
        ('  toggleNavigatorSidebar(): void {\n',
         '  toggleNavigatorSidebar(): void {\n'
         '    if (this.#aside) {\n'
         '      this.#aside = false;\n'
         '      this.performUpdate();\n'
         '      return;\n'
         '    }\n'),
        ('  #showDebuggerPausedDetails(details: SDK.DebuggerModel.Debugg'
         'erPausedDetails): void {\n',
         '  #showDebuggerPausedDetails(details: SDK.DebuggerModel.Debugg'
         'erPausedDetails): void {\n'
         '    window.clearTimeout(this.#back);\n'
         '    if (!this.#paused && !this.#seen) {\n'
         '      this.#aside = this.#isNavigatorSidebarOpen && window.inn'
         'erWidth < 1000;\n'
         '      this.#seen = true;\n'
         '    }\n'),
        ('  #clearInterface(): void {\n',
         '  #clearInterface(): void {\n'
         '    window.clearTimeout(this.#back);\n'
         '    this.#back = window.setTimeout(() => {\n'
         '      this.#seen = false;\n'
         '      if (this.#aside) {\n'
         '        this.#aside = false;\n'
         '        this.performUpdate();\n'
         '      }\n'
         '    }, 400);\n'),
        ('          debuggerPausedMessage: this.#debuggerPausedMessage,\n'
         '          sidebar',
         '          paused: Boolean(this.#paused),\n'
         '          stopped: this.#stopped,\n'
         '          halts: this.#halts,\n'
         '          debuggerPausedMessage: this.#debuggerPausedMessage,\n'
         '          sidebar'),
        ('  readonly #debuggerPausedMessage: DebuggerPausedMessage;\n',
         '  readonly #debuggerPausedMessage: DebuggerPausedMessage;\n'
         '  readonly #stopped: Stopped = new Stopped();\n'
         '  readonly #halts: Halts = new Halts();\n'
         '  #aside = false;\n'
         '  #seen = false;\n'
         '  #back = 0;\n'),
        ('      Breakpoints.BreakpointManager.BreakpointManager.instance'
         '(),\n'
         '      Common.Settings.Settings.instance(),\n'
         '    ]);\n',
         '      Breakpoints.BreakpointManager.BreakpointManager.instance'
         '(),\n'
         '      Common.Settings.Settings.instance(),\n'
         '    ], reason => this.#stopped.say(reason));\n'),
        ('    const paused = this.#paused;\n'
         '    const details = currentDebuggerModel',
         '    const paused = this.#paused;\n'
         '    this.performUpdate();\n'
         '    const details = currentDebuggerModel'),
        ('    this.sidebarPaneStack = UI.ViewManager.ViewManager.instanc'
         'e().createStackLocation(\n',
         '      this.#addExtensionSidebarPane(extensionSidebarPanes[i]);'
         '\n'
         '    }\n'
         '\n',
         ''),
        ("import {type EditorClosedEvent, Events, SourcesView} from './S"
         "ourcesView.js';\n",
         "import {type EditorClosedEvent, Events, SourcesView} from './S"
         "ourcesView.js';\n"
         "import {Halts, Stopped} from './Stopped.js';\n"),
        ("import {SourcesNavigatorView} from './SourcesNavigator.js';\n",
         "import {FileList} from './FileList.js';\n"
         "import {Page} from './Page.js';\n"
         "import {SourcesNavigatorView} from './SourcesNavigator.js';\n"),
        ("          show=${input.isNavigatorSidebarOpen ? 'both' : 'main"
         "'}\n"
         '          @change=${input.onNavigatorSplitChange}>\n',
         "          show=${!input.isNavigatorSidebarOpen ? 'main' : Page"
         ".on && window.innerWidth < 640 ? 'sidebar' : 'both'}\n"
         '          @change=${input.onNavigatorSplitChange}>\n'),
        ('            this.#setNavigatorSidebarOpen(event.detail === UI.'
         'SplitWidget.ShowMode.BOTH);\n',
         '            this.#setNavigatorSidebarOpen(event.detail !== UI.'
         'SplitWidget.ShowMode.ONLY_MAIN);\n'),
        ('  navigatorTabbedPane: UI.TabbedPane.TabbedPane;\n',
         '  navigatorTabbedPane: UI.Widget.Widget;\n'),
        ('          navigatorTabbedPane: this.navigatorTabbedLocation.ta'
         'bbedPane(),\n',
         '          navigatorTabbedPane: Page.on ? FileList.instance() :'
         ' this.navigatorTabbedLocation.tabbedPane(),\n'),
        ('    this.#isNavigatorSidebarOpen = isSidebarOpenInSplitSetting'
         "('sources-panel-navigator-split-view-state', true);\n",
         '    this.#isNavigatorSidebarOpen = isSidebarOpenInSplitSetting'
         "('sources-panel-navigator-split-view-state', true) &&\n"
         '        (!Page.on || window.innerWidth >= 900);\n'
         '    if (Page.on) {\n'
         '      Page.instance().chosen = () => {\n'
         '        if (window.innerWidth < 640) {\n'
         '          this.#setNavigatorSidebarOpen(false);\n'
         '        }\n'
         '      };\n'
         '    }\n'),
        ('  resolveLocation(locationName: string): UI.View.ViewLocation|'
         'null {\n',
         '  resolveLocation(locationName: string): UI.View.ViewLocation|'
         'null {\n'
         "    if (locationName === 'live-page') {\n"
         '      return Page.instance().location;\n'
         '    }\n'),
        ('  override searchableView(): UI.SearchableView.SearchableView|'
         'null {\n'
         '    return this.#sourcesView',
         '  override searchableView(): UI.SearchableView.SearchableView|'
         'null {\n'
         '    return (Page.on && Page.instance().searchable()) || this.#'
         'sourcesView'),
        ('  async revealInNavigator(uiSourceCode: Workspace.UISourceCode'
         '.UISourceCode, skipReveal?: boolean): Promise<void> {\n',
         '  async revealInNavigator(uiSourceCode: Workspace.UISourceCode'
         '.UISourceCode, skipReveal?: boolean): Promise<void> {\n'
         '    if (Page.on) {\n'
         '      if (!skipReveal) {\n'
         '        this.#setNavigatorSidebarOpen(true);\n'
         '      }\n'
         '      FileList.instance().reveal(uiSourceCode);\n'
         '      return;\n'
         '    }\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/UISourceCodeFrame.ts': [
        ('      CoveragePlugin,\n',
         ''),
        ("import {CoveragePlugin} from './CoveragePlugin.js';\n",
         ''),
        ("import {CSSPlugin} from './CSSPlugin.js';\n",
         "import {CoveragePlugin} from './CoveragePlugin.js';\n"
         "import {CSSPlugin} from './CSSPlugin.js';\n"),
        ('      CSSPlugin,\n',
         '      CSSPlugin,\n'
         '      CoveragePlugin,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoint_template.html': [
        (' https://chrome-devtools-frontend.appspot.com',
         ''),
        (" https://chromeuxreport.googleapis.com 'self' devtools: ws://1"
         '27.0.0.1:*',
         " 'self' devtools:"),
        ('<html lang="en">\n',
         '<html lang="en" style="color-scheme: light">\n'),
        ('<style>\n',
         '</style>\n',
         '<style>\n'
         '  body {\n'
         '    background: transparent;\n'
         '  }\n'
         '</style>\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/ElementsPanel.ts': [
        ('    this.stylesWidget.addEventListener(StylesSidebarPaneEvents'
         '.INITIAL_UPDATE_COMPLETED, () => {\n',
         "'computed-styles'));\n"
         '    });\n'
         '\n',
         ''),
        ('    if (this.splitMode !== SplitMode.VERTICAL) {\n'
         '      this.splitWidget.installResizer(tabbedPane.headerElement'
         '());\n'
         '    }\n'
         '\n'
         '    const headerElement',
         '    const headerElement'),
        ('    const tabbedPane = this.sidebarPaneView.tabbedPane();\n'
         '    this.splitWidget.uninstallResizer(tabbedPane.headerElement'
         '());\n'
         '\n',
         ''),
        ('\n'
         '    if (this.splitMode !== SplitMode.VERTICAL) {\n'
         '      this.splitWidget.installResizer(tabbedPane.headerElement'
         '());\n'
         '    }\n'
         '  }\n',
         '  }\n'),
        ('    this.breadcrumbs.show(crumbsContainer);\n',
         '    this.breadcrumbs.show(crumbsContainer);\n'
         "    const options = Reading.Kit.press('Elements options', 'r-s"
         "liders', () => Reading.Options.open('elements', options));\n"
         "    options.classList.add('elements-options');\n"
         '    crumbsContainer.append(options);\n'),
        ("import * as SettingsUI from '../../ui/settings/settings.js';\n",
         "import * as Reading from '../../ui/reader/reader.js';\n"
         "import * as SettingsUI from '../../ui/settings/settings.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/settings/SettingsScreen.ts': [
        ('    const preRegisteredSettings = Array.from(SettingUIRegistra'
         'tion.SettingUIRegistration.getRegisteredSettings())\n',
         '    const kept = new Set([\n'
         "      'ui-theme',\n"
         "      'js-source-maps-enabled',\n"
         "      'css-source-maps-enabled',\n"
         "      'text-editor-indent',\n"
         "      'text-editor-autocompletion',\n"
         "      'text-editor-bracket-closing',\n"
         "      'sources.word-wrap',\n"
         "      'show-whitespaces-in-editor',\n"
         "      'auto-pretty-print-minified',\n"
         "      'inline-variable-values',\n"
         "      'show-ua-shadow-dom',\n"
         "      'dom-word-wrap',\n"
         "      'show-html-comments',\n"
         "      'show-metrics-rulers',\n"
         "      'show-detailed-inspect-tooltip',\n"
         "      'console-timestamps-enabled',\n"
         "      'console-eager-eval',\n"
         "      'preserve-console-log',\n"
         "      'console-group-similar',\n"
         "      'java-script-disabled',\n"
         '    ]);\n'
         '    const preRegisteredSettings = SettingUIRegistration.Settin'
         'gUIRegistration.getRegisteredSettings()\n'
         '                                      .filter(({descriptor}) ='
         '> kept.has(descriptor.name))\n'),
        ('      Common.Settings.SettingCategory.EXTENSIONS,\n'
         '      Common.Settings.SettingCategory.PERSISTENCE,\n',
         ''),
        ('    this.updateSyncSection();\n'
         '  }\n'
         '\n'
         '  override willHide',
         '  }\n'
         '\n'
         '  override willHide'),
        ("      'ui-theme',\n"
         "      'js-source-maps-enabled',\n",
         "      'ui-theme',\n"
         "      'code-tab',\n"
         "      'js-source-maps-enabled',\n"),
        ("      'ui-theme',\n",
         ''),
        ('  constructor(element?: HTMLElement, view: GenericSettingsTabV'
         'iew = GENERIC_SETTINGS_TAB_DEFAULT_VIEW) {\n',
         '  constructor(element?: HTMLElement, view: GenericSettingsTabV'
         'iew = CARDS_VIEW) {\n'),
        ("    if (this.#selectedTabId === 'keybinds' && this.keybindsTab"
         ') {\n',
         '    if (back(event)) {\n'
         '      return;\n'
         '    }\n'
         '    if (this.keybindsTab) {\n'),
        ('  constructor(view: SettingsScreenView = SETTINGS_SCREEN_DEFAU'
         'LT_VIEW) {\n',
         '  constructor(view: SettingsScreenView = SCREEN_VIEW) {\n'),
        ("import settingsScreenStyles from './settingsScreen.css.js';\n",
         "import {back, CARDS_VIEW, SCREEN_VIEW} from './SettingsPage.js"
         "';\n"
         "import settingsScreenStyles from './settingsScreen.css.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/Panel.ts': [
        ("this.panelName + '-panel-split-view-state', defaultWidth || 20"
         '0);\n',
         "this.panelName + '-panel-split-view-state', defaultWidth || 20"
         '0, 300);\n'),
        ('    this.panelSplitWidget.setSidebarWidget(this.sidebarWidget)'
         ';\n',
         '    this.panelSplitWidget.setSidebarWidget(this.sidebarWidget)'
         ';\n'
         '    new ResizeObserver(() => this.panelSplitWidget.setVertical'
         '(window.innerWidth >= 640)).observe(this.element);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/timeline/TimelinePanel.ts': [
        ('i18nString(UIStrings.showMemoryTimeline));\n'
         '\n'
         '    if (canRecord) {\n',
         '      this.panelToolbar.appendToolbarItem(UI.Toolbar.Toolbar.c'
         "reateActionButton('components.collect-garbage'));\n"
         '    }\n'
         '\n',
         'i18nString(UIStrings.showMemoryTimeline));\n'
         '\n'),
        ('    this.panelToolbar.appendSeparator();\n'
         '    this.panelToolbar.appendToolbarItem(\n'
         '        new UI.Toolbar.ToolbarItem(TimelineComponents.IgnoreLi'
         'stSetting',
         'IgnoreListSetting.createWidgetElement()));\n'
         '\n',
         ''),
        ('      this.panelToolbar.appendToolbarItem(dimThirdPartiesCheck'
         'box);\n',
         ''),
        ('    if (this.#isolateSelector) {\n'
         '      this.panelToolbar.appendSeparator();\n',
         "    const coverage = new UI.Toolbar.ToolbarButton('Coverage', "
         "'coverage', undefined, 'coverage');\n"
         '    coverage.addEventListener(\n'
         '        UI.Toolbar.ToolbarButton.Events.CLICK,\n'
         '        () => void UI.ViewManager.ViewManager.instance().showV'
         "iew('coverage', true));\n"
         '    this.panelToolbar.appendToolbarItem(coverage);\n'
         '\n'
         '    if (this.#isolateSelector) {\n'
         '      this.panelToolbar.appendSeparator();\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/DebuggerPlugin.ts': [
        ("lineNumberArrow('#4285f4', '#1a73e8')",
         "lineNumberArrow('#171717', '#171717')"),
        ("lineNumberArrow('#5186EC', '#1a73e8')",
         "lineNumberArrow('#5c5c60', '#5c5c60')"),
        ("    backgroundColor: 'var(--sys-color-yellow-container)',\n"
         "    outline: '1px solid var(--sys-color-yellow-outline)',\n",
         "    backgroundColor: 'var(--own-warn-ground, var(--sys-color-y"
         "ellow-container))',\n"),
        ("    content: inlineBreakpointArrow('#4285F4', '#1A73E8'),\n",
         "    content: inlineBreakpointArrow('#171717', '#171717'),\n"),
        ("    content: inlineBreakpointArrow('#5186EC', '#1A73E8'),\n",
         "    content: inlineBreakpointArrow('#c8c8cc', '#c8c8cc'),\n"),
        ("    content: inlineBreakpointArrow('#4285F4', '#1A73E8', '0.2'"
         '),\n',
         "    content: inlineBreakpointArrow('#808080', '#808080', '0.3'"
         '),\n'),
        ('    to: {\n'
         "      backgroundColor: 'var(--sys-color-yellow-container)',\n",
         '    to: {\n'
         "      backgroundColor: 'var(--own-warn-ground, var(--sys-color"
         "-yellow-container))',\n"),
        ("    backgroundColor: 'var(--color-variable-values)',\n"
         "    marginLeft: '10px',\n"
         "    padding: '0 5px',\n",
         "    color: 'var(--sys-color-on-surface-light)',\n"
         "    marginLeft: '14px',\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/DOMTreeElementWidget.ts': [
        ('function renderLinkifiedSrcset(',
         'const ADDRESS_NAMES = new Set([\n'
         "  'action', 'archive', 'background', 'cite', 'codebase', 'data"
         "', 'formaction', 'icon', 'longdesc', 'manifest', 'poster',\n"
         "  'xlink:href',\n"
         ']);\n'
         'const ADDRESS_FILE = /^[\\w\\-.\\/%~@+]+\\.(png|jpe?g|gif|webp|avi'
         'f|svg|ico|mp4|webm|mp3|ogg|woff2?|m?js|css|json|html?|pdf|txt|'
         'xml)([?#]\\S*)?$/i;\n'
         'const ADDRESS_INSIDE = /https?:\\u200B?\\/\\u200B?\\/[^\\s"\'<>()\\\\]'
         '+|url\\([^)]+\\)/g;\n'
         '\n'
         'function addressOpener(address: string): (event: MouseEvent) ='
         '> void {\n'
         '  return event => {\n'
         '    if (event.button === 0 && UI.KeyboardShortcut.KeyboardShor'
         'tcut.eventHasEitherCtrlOrMeta(event)) {\n'
         '      event.consume(true);\n'
         '      Host.InspectorFrontendHost.InspectorFrontendHostInstance'
         '.openInNewTab(\n'
         '          address as Platform.DevToolsPath.UrlString);\n'
         '    }\n'
         '  };\n'
         '}\n'
         '\n'
         'function isAddress(name: string, value: string): boolean {\n'
         '  const text = value.trim();\n'
         '  return ADDRESS_NAMES.has(name) ||\n'
         '      (!/\\s/.test(text) && (/^(https?:\\/\\/|\\/\\/|\\.{0,2}\\/[^\\s\\'
         '/])/.test(text) || ADDRESS_FILE.test(text)));\n'
         '}\n'
         '\n'
         'function markAddresses(element: Element, node: SDK.DOMModel.DO'
         'MNode, whole = false): void {\n'
         '  const walker = element.ownerDocument.createTreeWalker(elemen'
         't, NodeFilter.SHOW_TEXT);\n'
         '  const texts: Text[] = [];\n'
         '  while (walker.nextNode()) {\n'
         '    texts.push(walker.currentNode as Text);\n'
         '  }\n'
         '  const mark = (text: Text, from: number, to: number): void =>'
         ' {\n'
         '    const shown = text.data.slice(from, to);\n'
         "    const plain = shown.replace(/\\u200B/g, '').replace(/^url\\("
         '\\s*([\'"]?)(.*?)\\1\\s*\\)$/, \'$2\');\n'
         "    const address = plain && !plain.startsWith('#') ? node.res"
         'olveURL(plain) : null;\n'
         '    if (!address || !/^https?:/.test(address)) {\n'
         '      return;\n'
         '    }\n'
         '    const range = element.ownerDocument.createRange();\n'
         '    range.setStart(text, from);\n'
         '    range.setEnd(text, to);\n'
         "    const link = element.ownerDocument.createElement('span');\n"
         "    link.className = 'devtools-link own-address';\n"
         "    link.addEventListener('click', addressOpener(address));\n"
         '    ImagePreviewPopover.setImageUrl(link, address);\n'
         '    range.surroundContents(link);\n'
         '  };\n'
         '  if (whole) {\n'
         '    texts.forEach(text => mark(text, 0, text.length));\n'
         '    return;\n'
         '  }\n'
         '  for (const text of texts) {\n'
         '    for (const found of [...text.data.matchAll(ADDRESS_INSIDE)'
         '].reverse()) {\n'
         "      const length = found[0].startsWith('url(') ? found[0].le"
         "ngth : found[0].replace(/[.,;:!?\\u200B]+$/, '').length;\n"
         '      mark(text, found.index, found.index + length);\n'
         '    }\n'
         '  }\n'
         '}\n'
         '\n'
         'function renderLinkifiedSrcset('),
        ('  return Components.Linkifier.Linkifier.renderLinkifiedUrl(rew'
         'rittenHref, {\n'
         '    text: value,\n'
         '    preventClick: true,\n'
         '    showColumnNumber: false,\n'
         '    bypassURLTrimming: true,\n',
         '      ImagePreviewPopover.setImageUrl(link, rewrittenHref);\n'
         '    },\n'
         '  });\n'
         '}\n',
         '  return html`<span class="own-address" @click=${addressOpener'
         '(rewrittenHref)}>${\n'
         '      Components.Linkifier.Linkifier.renderLinkifiedUrl(rewrit'
         'tenHref, {\n'
         '    text: value,\n'
         '    preventClick: true,\n'
         '    showColumnNumber: false,\n'
         '    bypassURLTrimming: true,\n'
         '    onRef: link => {\n'
         '      ImagePreviewPopover.setImageUrl(link, rewrittenHref);\n'
         '    },\n'
         '  })}</span>`;\n'
         '}\n'),
        ("  } else if ((nodeName === 'img' || nodeName === 'source') && "
         "name === 'srcset') {\n",
         "  } else if (name.endsWith('srcset') && value) {\n"),
        ('    valueContent = html`<span ${ref(el => {\n'
         '      if (el) {\n'
         '        setValueWithEntities(el, value);\n',
         '    valueContent = html`<span ${ref(el => {\n'
         '      if (el) {\n'
         '        setValueWithEntities(el, value);\n'
         '        if (node) {\n'
         '          markAddresses(el, node, isAddress(name, value));\n'
         '        }\n'),
        ('            Highlighting.highlightRangesWithStyleClass(el, res'
         "ult.entityRanges, 'webkit-html-entity-value');\n"
         '          }\n'
         '        });\n'
         '\n'
         '        return html`${openingTag}',
         '            Highlighting.highlightRangesWithStyleClass(el, res'
         "ult.entityRanges, 'webkit-html-entity-value');\n"
         '            markAddresses(el, node);\n'
         '          }\n'
         '        });\n'
         '\n'
         '        return html`${openingTag}'),
        ('          Highlighting.highlightRangesWithStyleClass(el, resul'
         "t.entityRanges, 'webkit-html-entity-value');\n"
         '        }\n'
         '      });\n'
         '      return html`"<span',
         '          Highlighting.highlightRangesWithStyleClass(el, resul'
         "t.entityRanges, 'webkit-html-entity-value');\n"
         '          markAddresses(el, node);\n'
         '        }\n'
         '      });\n'
         '      return html`"<span'),
        ('      return html`<span class="webkit-html-comment">&lt;!--${n'
         'ode.nodeValue()}--&gt;</span>`;\n',
         '      return html`<span class="webkit-html-comment" ${ref(el ='
         '> {\n'
         '        if (el) {\n'
         '          el.textContent = `<!--${node.nodeValue()}-->`;\n'
         '          markAddresses(el, node);\n'
         '        }\n'
         '      })}></span>`;\n'),
        ('export class DOMTreeElementWidget extends UI.Widget.Widget {\n',
         'export class DOMTreeElementWidget extends UI.Widget.Widget {\n'
         '  static readonly callsAreAlike = true;\n'),
        ('  disableEdits = false;\n'
         '  showAIButton = false;\n',
         '  override storeScrollPositions(): void {\n'
         '  }\n'
         '  override restoreScrollPositions(): void {\n'
         '  }\n'
         '  disableEdits = false;\n'
         '  showAIButton = false;\n'),
        ("import {ImagePreviewPopover} from './ImagePreviewPopover.js';\n",
         'import {htmlEditor, htmlOf, innerRange, type Message, show, te'
         "ll} from './HtmlEditor.js';\n"
         "import {ImagePreviewPopover} from './ImagePreviewPopover.js';\n"),
        ('  isEditAsHTML?: boolean;\n',
         '  isEditAsHTML?: boolean;\n'
         '  inside?: boolean;\n'),
        ('function createEditAsHTMLState(initialValue: string, callbacks'
         ': EditAsHTMLCallbacks): CodeMirror.EditorState {\n',
         '        contextmenu: (event, view) => {\n',
         "function editorMenu(callbacks: Pick<EditAsHTMLCallbacks, 'onCo"
         "ntextMenuToggled'>, event: MouseEvent,\n"
         '                    view: CodeMirror.EditorView): boolean {\n'),
        ('          void contextMenu.show();\n'
         '          return true;\n'
         '        },\n'
         '      }),\n'
         '    ],\n'
         '  });\n'
         '}\n',
         '          void contextMenu.show();\n'
         '          return true;\n'
         '}\n'
         '\n'
         'const droppedEdits = new WeakMap<SDK.DOMModel.DOMNode, string>'
         '();\n'),
        ('  private async startEditingAsHTML(commitCallback: (arg0: stri'
         'ng, arg1: string) => void, disposeCallback: () => void,\n',
         '    this.editing = {commit, cancel: dispose, resize};\n',
         '  private async startEditingAsHTML(inside: boolean, done: (wro'
         'te: boolean) => void,\n'
         '                                   source: string|null|undefin'
         'ed): Promise<void> {\n'
         '    if (source === null || source === undefined || this.editin'
         'g) {\n'
         '      done(false);\n'
         '      return;\n'
         '    }\n'
         '    const node = this.node;\n'
         '    let whole = convertUnicodeCharsToHTMLEntities(source).text'
         ';\n'
         '    const part = (html: string): [string, string, string] => {'
         '\n'
         '      const range = inside ? innerRange(html) : null;\n'
         '      return range ? [html.slice(0, range[0]), html.slice(...r'
         "ange), html.slice(range[1])] : ['', html, ''];\n"
         '    };\n'
         '    let [before, shownPart, after] = part(whole);\n'
         '    let base = source;\n'
         '    let wrote = false;\n'
         '    let busy = false;\n'
         '\n'
         '    const resize = (): void => {\n'
         '      if (this.visibleWidth) {\n'
         '        this.#editorWidth = this.visibleWidth() - this.#getLef'
         'tIndent() - 30;\n'
         '        this.requestUpdate();\n'
         '      }\n'
         '    };\n'
         '\n'
         '    const end = (): void => {\n'
         '      if (!this.editing && !this.#editorState) {\n'
         '        return;\n'
         '      }\n'
         '      this.editing = null;\n'
         '      this.#editorState = null;\n'
         '      this.requestUpdate();\n'
         '      this.setMultilineEditing?.(null);\n'
         '      done(wrote);\n'
         '    };\n'
         '\n'
         '    const say = (message: Message|null): void => {\n'
         '      if (this.#editorRef) {\n'
         '        tell(this.#editorRef.editor, message);\n'
         '      }\n'
         '    };\n'
         '\n'
         '    const put = (html: string): void => {\n'
         '      if (this.#editorRef) {\n'
         '        show(this.#editorRef.editor, html);\n'
         '      }\n'
         '    };\n'
         '\n'
         '    const save = async(close: boolean, force = false): Promise'
         '<void> => {\n'
         '      const view = this.#editorRef?.editor;\n'
         '      if (!view || busy) {\n'
         '        return;\n'
         '      }\n'
         '      const value = before + htmlOf(view.state) + after;\n'
         '      if (value === whole) {\n'
         '        if (close) {\n'
         '          end();\n'
         '        }\n'
         '        return;\n'
         '      }\n'
         '      busy = true;\n'
         '      const now = await node.getOuterHTML();\n'
         '      if (now === null || (!force && now !== base)) {\n'
         '        busy = false;\n'
         '        say(now === null ? {\n'
         "          text: 'This element is gone from the page.',\n"
         "          choices: [{name: 'Close', run: drop}],\n"
         '        } :\n'
         '                                  {\n'
         "                                    text: 'The page changed th"
         "is element meanwhile.',\n"
         '                                    choices: [\n'
         '                                      {\n'
         "                                        name: 'Take the page\\u"
         "2019s',\n"
         '                                        run: () => {\n'
         '                                          base = now;\n'
         '                                          whole = convertUnico'
         'deCharsToHTMLEntities(now).text;\n'
         '                                          [before, shownPart, '
         'after] = part(whole);\n'
         '                                          put(shownPart);\n'
         '                                        },\n'
         '                                      },\n'
         "                                      {name: 'Save mine', run:"
         ' () => void save(close, true)},\n'
         '                                    ],\n'
         '                                  });\n'
         '        return;\n'
         '      }\n'
         '      const changeTracker = this.changeTracker;\n'
         '      const selector = buildChangeSelector(changeTracker, node'
         ');\n'
         '      const error = await new Promise<string|null>(resolve => '
         'node.setOuterHTML(value, resolve));\n'
         '      if (error) {\n'
         '        busy = false;\n'
         "        say({text: error, choices: [{name: 'Go on', run: () =>"
         ' say(null)}]});\n'
         '        return;\n'
         '      }\n'
         '      Elements.DOMChanges.trackHTMLEdit(changeTracker, node, s'
         'elector, whole, value);\n'
         '      droppedEdits.delete(node);\n'
         '      wrote = true;\n'
         '      whole = value;\n'
         '      const after_ = await node.getOuterHTML();\n'
         '      busy = false;\n'
         '      if (close || after_ === null) {\n'
         '        end();\n'
         '      } else {\n'
         '        base = after_;\n'
         '        say(null);\n'
         '      }\n'
         '    };\n'
         '\n'
         '    const drop = (): void => {\n'
         '      const view = this.#editorRef?.editor;\n'
         '      if (view && before + htmlOf(view.state) + after !== whol'
         'e) {\n'
         '        droppedEdits.set(node, htmlOf(view.state));\n'
         '      }\n'
         '      end();\n'
         '    };\n'
         '\n'
         '    this.#editorState = htmlEditor(shownPart, {\n'
         '      save: close => void save(close),\n'
         '      drop,\n'
         '      onFocusOut: event => {\n'
         '        if (!this.#editorRef || this.#editAsHtmlMenuOpen) {\n'
         '          return;\n'
         '        }\n'
         '        const relatedTarget = (event.relatedTarget as Node | n'
         'ull);\n'
         '        if (relatedTarget && !relatedTarget.isSelfOrDescendant'
         '(this.#editorRef) &&\n'
         '            !relatedTarget.isSelfOrDescendant(this.contentElem'
         'ent)) {\n'
         '          void save(true);\n'
         '        }\n'
         '      },\n'
         '      onContextMenu: (event, view) => editorMenu(\n'
         '          {\n'
         '            onContextMenuToggled: open => {\n'
         '              this.#editAsHtmlMenuOpen = open;\n'
         '            },\n'
         '          },\n'
         '          event, view),\n'
         '    });\n'
         '    this.requestUpdate();\n'
         '    resize();\n'
         '    this.editing = {commit: () => void save(true), cancel: dro'
         'p, resize};\n'),
        ('    await this.updateComplete;\n'
         '    this.#editorRef?.focus();\n',
         '    await this.updateComplete;\n'
         '    this.#editorRef?.focus();\n'
         '    const dropped = droppedEdits.get(node);\n'
         '    if (dropped) {\n'
         '      const forget = (): void => {\n'
         '        droppedEdits.delete(node);\n'
         '        say(null);\n'
         '      };\n'
         '      say({\n'
         "        text: 'You left here with changes that weren\\u2019t sa"
         "ved.',\n"
         '        choices: [\n'
         "          {name: 'Forget them', run: forget},\n"
         '          {\n'
         "            name: 'Bring them back',\n"
         '            run: () => {\n'
         '              put(dropped);\n'
         '              forget();\n'
         '            },\n'
         '          },\n'
         '        ],\n'
         '      });\n'
         '    }\n'),
        ('    const output: ViewOutput = {};\n'
         '    this.#view({\n',
         '    if (this.#editorState && this.#editorRef) {\n'
         '      this.#editorState = this.#editorRef.state;\n'
         '    }\n'
         '    const output: ViewOutput = {};\n'
         '    this.#view({\n'),
        ('        this.toggleEditAsHTML(edit.editAsHTMLCallback);\n',
         '        this.toggleEditAsHTML(edit.editAsHTMLCallback, undefin'
         'ed, edit.inside);\n'),
        ('  toggleEditAsHTML(callback?: ((arg0: boolean) => void), start'
         'Editing?: boolean): void {\n',
         '  toggleEditAsHTML(callback?: ((arg0: boolean) => void), start'
         'Editing?: boolean, inside = false): void {\n'),
        ('    const node = this.node;\n'
         '    const selectNode = (error: string|null): void => {\n',
         '        .catch(disposeCallback);\n',
         '    const done = (wrote: boolean): void => callback?.(wrote);\n'
         '    void this.node.getOuterHTML().then(html => this.startEditi'
         'ngAsHTML(inside, done, html)).catch(() => done(false));\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/DOMTreeWidget.ts': [
        ('      if (event.detail < 2 || UI.UIUtils.isBeingEdited(event.t'
         'arget as Node)) {\n',
         '      (event.currentTarget as HTMLElement).draggable = isDragg'
         'able && event.altKey;\n'
         '      if (event.detail < 2 || UI.UIUtils.isBeingEdited(event.t'
         'arget as Node)) {\n'),
        ('          ?open=${hasChildren && isExpanded && !isEditingAsHTM'
         'L}\n'
         "          draggable=${isDraggable ? 'true' : 'false'}\n",
         '          ?open=${hasChildren && isExpanded && !isEditingAsHTM'
         'L}\n'),
        ("                    draggable=${isDraggable ? 'true' : 'false'"
         '}\n',
         ''),
        ('    if (!originalEvent?.target) {\n'
         '      return;\n'
         '    }\n',
         '    if (!originalEvent?.target) {\n'
         '      return;\n'
         '    }\n'
         "    const marked = this.contentElement.querySelector('devtools"
         "-tree')?.shadowRoot?.getSelection();\n"
         '    const text = marked && !marked.isCollapsed ? marked.toStri'
         "ng().replace(/\\u200B/g, '') : '';\n"
         '    if (!isCut && text && originalEvent.clipboardData && !UI.U'
         'IUtils.isEditing()) {\n'
         "      originalEvent.clipboardData.setData('text/plain', text);"
         '\n'
         '      originalEvent.preventDefault();\n'
         '      (event as {handled?: boolean}).handled = true;\n'
         '      return;\n'
         '    }\n'),
        ('  expandedChildrenLimit: (node: SDK.DOMModel.DOMNode) => numbe'
         'r;\n',
         '  expandedChildrenLimit: (node: SDK.DOMModel.DOMNode) => numbe'
         'r;\n'
         '  childrenFrom: (node: SDK.DOMModel.DOMNode) => number;\n'),
        ('  remainingChildrenCount: number;\n',
         '  remainingChildrenCount: number;\n'
         '  earlierChildrenCount: number;\n'),
        ('    const children = allChildren.slice(0, input.expandedChildr'
         'enLimit(node));\n',
         '    const from = Math.min(input.childrenFrom(node), Math.max(0'
         ', allChildren.length - 1));\n'
         '    const children = allChildren.slice(from, input.expandedChi'
         'ldrenLimit(node));\n'),
        ('      remainingChildrenCount: allChildren.length - children.le'
         'ngth,\n',
         '      remainingChildrenCount: allChildren.length - from - chil'
         'dren.length,\n'
         '      earlierChildrenCount: from,\n'),
        ('    const {isEditingAsHTML, hasChildren, isCollapsible, isExpa'
         'nded, children, remainingChildrenCount, needsClosingTag} =\n'
         '        resolveNodeShape(node);\n',
         '    const {\n'
         '      isEditingAsHTML,\n'
         '      hasChildren,\n'
         '      isCollapsible,\n'
         '      isExpanded,\n'
         '      children,\n'
         '      remainingChildrenCount,\n'
         '      earlierChildrenCount,\n'
         '      needsClosingTag,\n'
         '    } = resolveNodeShape(node);\n'),
        ('              ${repeat(children, child => child.id, child => r'
         'enderNode(child, depth + 1))}\n',
         '              ${earlierChildrenCount > 0 ? html`\n'
         '                <li role="treeitem"\n'
         '                    selectable="false"\n'
         '                    class="elements-tree-expand-all own-more"\n'
         '                    data-own-more=${`up ${node.id}`}\n'
         "                    style=${styleMap({'--indent': `${computeLe"
         'ftIndent(depth + 1, false)}px`})}>${\n'
         '                      earlierChildrenCount} more above</li>\n'
         '              ` : nothing}\n'
         '              ${repeat(children, child => child.id, child => r'
         'enderNode(child, depth + 1))}\n'),
        ('                <li role="treeitem"\n'
         '                    selectable="false"\n'
         '                    class="elements-tree-expand-all"\n'
         "                    style=${styleMap({'--indent': `${computeLe"
         'ftIndent(depth + 1, false)}px`})}\n'
         "                    jslog=${treeItemJslog('show-all-nodes')}><"
         'devtools-button\n',
         'PH1: remainingChildrenCount})}</devtools-button></li>\n',
         '                <li role="treeitem"\n'
         '                    selectable="false"\n'
         '                    class="elements-tree-expand-all own-more"\n'
         '                    data-own-more=${`down ${node.id}`}\n'
         "                    style=${styleMap({'--indent': `${computeLe"
         'ftIndent(depth + 1, false)}px`})}>${\n'
         '                      remainingChildrenCount} more below</li>\n'),
        ('  #expandedChildrenLimitByNode = new WeakMap<SDK.DOMModel.DOMN'
         'ode, number>();\n',
         '  #expandedChildrenLimitByNode = new WeakMap<SDK.DOMModel.DOMN'
         'ode, number>();\n'
         '  #childrenFromByNode = new WeakMap<SDK.DOMModel.DOMNode, numb'
         'er>();\n'
         '  #drawn = new Set<SDK.DOMModel.DOMNode>();\n'
         '  #drawingTook = 0;\n'
         '  #more = new IntersectionObserver(entries => {\n'
         '    for (const entry of entries) {\n'
         '      const [where, id] = (entry.target as HTMLElement).datase'
         "t.ownMore?.split(' ') ?? [];\n"
         '      const node = entry.isIntersecting ? [...this.#drawn].fin'
         'd(one => String(one.id) === id) : undefined;\n'
         '      if (node) {\n'
         "        this.#moveWindow(node, where === 'up');\n"
         '      }\n'
         '    }\n'
         "  }, {rootMargin: '400px'});\n"
         '\n'
         '  #moveWindow(node: SDK.DOMModel.DOMNode, up: boolean): void {'
         '\n'
         '    const all = getVisibleChildren(node, this).length;\n'
         '    let from = this.#childrenFromByNode.get(node) ?? 0;\n'
         '    let to = Math.min(this.expandedChildrenLimit(node), all);\n'
         '    if (up) {\n'
         '      from = Math.max(0, from - WINDOW_STEP);\n'
         '      to = Math.min(to, from + WINDOW_MOST);\n'
         '    } else {\n'
         '      to = Math.min(all, to + WINDOW_STEP);\n'
         '      from = Math.max(from, to - WINDOW_MOST);\n'
         '    }\n'
         '    this.#childrenFromByNode.set(node, from);\n'
         '    this.#expandedChildrenLimitByNode.set(node, to);\n'
         '    this.requestUpdate();\n'
         '  }\n'
         '\n'
         '  #watchMore(): void {\n'
         '    requestAnimationFrame(() => {\n'
         '      this.#more.disconnect();\n'
         "      const tree = this.contentElement.querySelector('devtools"
         "-tree');\n"
         "      for (const row of tree?.shadowRoot?.querySelectorAll('li"
         ".own-more') ?? []) {\n"
         '        this.#more.observe(row);\n'
         '      }\n'
         '    });\n'
         '  }\n'
         '\n'
         '  #isDrawn(node: SDK.DOMModel.DOMNode|null|undefined): boolean'
         ' {\n'
         '    return Boolean(node) && (node === this.#rootDOMNode || thi'
         's.#drawn.has(node as SDK.DOMModel.DOMNode));\n'
         '  }\n'),
        ('    this.#updateModifiedNodesTimeout = window.setTimeout(this.'
         'updateModifiedNodes.bind(this), 50);\n',
         '    this.#updateModifiedNodesTimeout =\n'
         '        window.setTimeout(this.updateModifiedNodes.bind(this),'
         ' Math.max(50, this.#drawingTook * 4));\n'),
        ('    const node = event.data;\n'
         '    if (node.parentNode) {\n'
         '      this.#addUpdateRecord(node.parentNode).nodeInserted(node'
         ');\n',
         '    const node = event.data;\n'
         '    if (!this.#isDrawn(node.parentNode)) {\n'
         '      return;\n'
         '    }\n'
         '    if (node.parentNode) {\n'
         '      this.#addUpdateRecord(node.parentNode).nodeInserted(node'
         ');\n'),
        ('    if (parent) {\n'
         '      this.#addUpdateRecord(parent).nodeRemoved(node);\n',
         '    if (parent && this.#isDrawn(parent)) {\n'
         '      this.#addUpdateRecord(parent).nodeRemoved(node);\n'),
        ('    const node = event.data;\n'
         '    this.#addUpdateRecord(node).charDataModified();\n',
         '    const node = event.data;\n'
         '    if (!this.#isDrawn(node) && !this.#isDrawn(node.parentNode'
         ')) {\n'
         '      return;\n'
         '    }\n'
         '    this.#addUpdateRecord(node).charDataModified();\n'),
        ('    if (node) {\n'
         '      this.#addUpdateRecord(node);\n'
         '    }\n'
         '    this.performUpdate();\n',
         '    if (node && this.#isDrawn(node)) {\n'
         '      this.#addUpdateRecord(node);\n'
         '      this.requestUpdate();\n'
         '    }\n'),
        ('          record(event.data);\n'
         '          this.#updateModifiedNodesSoon();\n',
         '          if (this.#isDrawn(event.data)) {\n'
         '            record(event.data);\n'
         '            this.#updateModifiedNodesSoon();\n'
         '          }\n'),
        ('          record(event.data.node, event.data.name);\n'
         '          this.#updateModifiedNodesSoon();\n',
         '          if (this.#isDrawn(event.data.node)) {\n'
         '            record(event.data.node, event.data.name);\n'
         '            this.#updateModifiedNodesSoon();\n'
         '          }\n'),
        ('            this.#ensureChildVisible(ancestor, child);\n'
         '            this.performUpdate();\n',
         '            this.#ensureChildVisible(ancestor, child);\n'
         '            this.requestUpdate();\n'),
        ('    if (focus) {\n'
         '      this.focus();\n'
         '    }\n'
         '    this.performUpdate();\n',
         '    if (focus) {\n'
         '      this.focus();\n'
         '    }\n'
         '    this.requestUpdate();\n'),
        ('    if (childIndex !== -1 && childIndex >= this.expandedChildr'
         'enLimit(ancestor)) {\n'
         '      this.#expandedChildrenLimitByNode.set(ancestor, childInd'
         'ex + 1);\n',
         '    if (childIndex !== -1 && (childIndex >= this.expandedChild'
         'renLimit(ancestor) || childIndex < this.childrenFrom(ancestor)'
         ')) {\n'
         '      this.#childrenFromByNode.set(ancestor, Math.max(0, child'
         'Index - 15));\n'
         '      this.#expandedChildrenLimitByNode.set(ancestor, childInd'
         'ex + 35);\n'),
        ('    return this.#expandedChildrenLimitByNode.get(node) ?? Init'
         'ialChildrenLimit;\n'
         '  }\n',
         '    return this.#expandedChildrenLimitByNode.get(node) ?? WIND'
         'OW_FIRST;\n'
         '  }\n'
         '\n'
         '  childrenFrom(node: SDK.DOMModel.DOMNode): number {\n'
         '    return this.#childrenFromByNode.get(node) ?? 0;\n'
         '  }\n'),
        ('        if (visibleChildren.length > this.expandedChildrenLimi'
         't(n)) {\n'
         '          this.#expandedChildrenLimitByNode.set(n, visibleChil'
         'dren.length);\n'
         '        }\n',
         ''),
        ('    const updatedNodes = [...this.#updateRecords.keys()];\n',
         '    const updatedNodes = [...this.#updateRecords.keys()];\n'
         '    const began = performance.now();\n'
         '    this.#drawn = new Set();\n'),
        ('      expandedChildrenLimit: (node: SDK.DOMModel.DOMNode) => t'
         'his.expandedChildrenLimit(node),\n',
         '      expandedChildrenLimit: (node: SDK.DOMModel.DOMNode) => t'
         'his.expandedChildrenLimit(node),\n'
         '      childrenFrom: (node: SDK.DOMModel.DOMNode) => this.child'
         'renFrom(node),\n'),
        ('      updateRecordForNode: (node: SDK.DOMModel.DOMNode) => thi'
         's.#updateRecords.get(node) ?? null,\n',
         '      updateRecordForNode: (node: SDK.DOMModel.DOMNode) => {\n'
         '        this.#drawn.add(node);\n'
         '        return this.#updateRecords.get(node) ?? null;\n'
         '      },\n'),
        ('    this.#updateRecords.clear();\n'
         '    if (updatedNodes.length > 0) {\n',
         '    this.#updateRecords.clear();\n'
         '    this.#drawingTook = performance.now() - began;\n'
         '    this.#watchMore();\n'
         '    if (updatedNodes.length > 0) {\n'),
        ('    this.#nodeAdornerVersions.set(node, version);\n'
         '    this.performUpdate();\n',
         '    this.#nodeAdornerVersions.set(node, version);\n'
         '    if (this.#isDrawn(node)) {\n'
         '      this.requestUpdate();\n'
         '    }\n'),
        ('const {html, nothing, render, Directives: {classMap, ifDefined'
         ', repeat, styleMap}} = Lit;\n',
         'const {html, nothing, render, Directives: {classMap, ifDefined'
         ', repeat, styleMap}} = Lit;\n'
         'const WINDOW_FIRST = 50;\n'
         'const WINDOW_STEP = 80;\n'
         'const WINDOW_MOST = 240;\n'),
        ('  toggleEditAsHTML(node: SDK.DOMModel.DOMNode, startEditing?: '
         'boolean, callback?: (() => void)): void {\n',
         '  toggleEditAsHTML(node: SDK.DOMModel.DOMNode, startEditing?: '
         'boolean, callback?: (() => void), inside = false): void {\n'),
        ('      isEditAsHTML: true,\n'
         '      editAsHTMLCallback: editingFinished,\n',
         '      isEditAsHTML: true,\n'
         '      inside,\n'
         '      editAsHTMLCallback: editingFinished,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/domTreeWidget.css': [
        ('.ad-provenance-tooltip {\n',
         "li[role='treeitem'] {\n"
         '  user-select: text;\n'
         '}\n'
         '\n'
         '.adorner-container,\n'
         '.gutter-container,\n'
         '.selected-hint,\n'
         'devtools-adorner {\n'
         '  user-select: none;\n'
         '}\n'
         '\n'
         '.own-address,\n'
         '.own-address .devtools-link {\n'
         '  text-decoration: underline;\n'
         '  text-decoration-color: color-mix(in srgb, currentcolor 35%, '
         'transparent);\n'
         '  text-underline-offset: 2px;\n'
         '}\n'
         '\n'
         '.ad-provenance-tooltip {\n'),
        ('  font-style: italic;\n'
         '  content: " == $0";\n'
         '  opacity: 0%;\n'
         '  position: absolute;\n'
         '  white-space: pre;\n',
         '  content: "$0";\n'
         '  opacity: 0%;\n'
         '  position: absolute;\n'
         '  margin-left: 6px;\n'
         '  padding: 0 5px;\n'
         '  border-radius: 5px;\n'
         '  font: 500 11px/16px var(--default-font-family);\n'
         '  color: var(--own-second);\n'
         '  background: var(--own-soft);\n'),
        ('  position: static;\n'
         '  opacity: 60%;\n',
         '  display: inline-block;\n'
         '  position: static;\n'
         '  opacity: 100%;\n'),
    ],
    'third_party/devtools-frontend/src/front_end/devtools_compatibility.js': [
        ('    dispatchMessage(message) {\n',
         '    dispatchMessages(messages) {\n'
         '      this._waiting ??= [];\n'
         '      this._waiting.push(...messages);\n'
         '      const take = () => {\n'
         '        const until = performance.now() + 10;\n'
         '        let at = 0;\n'
         '        let picked = false;\n'
         '        while (at < this._waiting.length && !picked && perform'
         'ance.now() < until) {\n'
         '          const message = this._waiting[at++];\n'
         '          picked = message.startsWith(\'{"method":"Overlay.insp'
         'ectNodeRequested"\');\n'
         '          try {\n'
         '            this.dispatchMessage(message);\n'
         '          } catch (problem) {\n'
         '            console.error(problem);\n'
         '          }\n'
         '        }\n'
         '        this._waiting.splice(0, at);\n'
         '        const next = () => {\n'
         '          if (this._waiting.length) {\n'
         '            setTimeout(take);\n'
         '          } else {\n'
         '            this._taking = false;\n'
         "            this.sendMessageToEmbedder('took', [], null);\n"
         '          }\n'
         '        };\n'
         '        if (picked) {\n'
         '          setTimeout(next, 80);\n'
         '        } else {\n'
         '          next();\n'
         '        }\n'
         '      };\n'
         '      if (!this._taking) {\n'
         '        this._taking = true;\n'
         '        take();\n'
         '      }\n'
         '    }\n'
         '\n'
         '    dispatchMessage(message) {\n'),
        ('        while (at < this._waiting.length && !picked && perform'
         'ance.now() < until) {\n'
         '          const message = this._waiting[at++];\n'
         '          picked = message.startsWith(\'{"method":"Overlay.insp'
         'ectNodeRequested"\');\n',
         '        let answered = false;\n'
         '        while (at < this._waiting.length && !picked && !answer'
         'ed && performance.now() < until) {\n'
         '          const message = this._waiting[at++];\n'
         '          picked = message.startsWith(\'{"method":"Overlay.insp'
         'ectNodeRequested"\');\n'
         '          answered = message.startsWith(\'{"id":\');\n'),
        ('            setTimeout(take);\n',
         '            if (!this._turn) {\n'
         '              this._turn = new MessageChannel();\n'
         '              this._turn.port1.onmessage = () => this._take();'
         '\n'
         '            }\n'
         '            this._take = take;\n'
         '            this._turn.port2.postMessage(0);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/Widget.ts': [
        ('    if (this.#updateState !== UpdateState.SHIELDED) {\n',
         '    if (!currentUpdateQueue && nextUpdateQueue.has(this) && !c'
         'urrentlyProcessed.has(this)) {\n'
         '      return;\n'
         '    }\n'
         '    if (this.#updateState !== UpdateState.SHIELDED) {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/models/computed_style/ComputedStyleModel.ts': [
        ('    const node = event.data;\n'
         '    if (!this.#node ||\n',
         '      return;\n'
         '    }\n'
         '    this.onCSSModelChanged(null);\n',
         '    const node = event.data;\n'
         '    if (this.#soon || !this.#node ||\n'
         '        this.#node !== node && node.parentNode !== this.#node.'
         'parentNode && !node.isAncestor(this.#node)) {\n'
         '      return;\n'
         '    }\n'
         '    this.#soon = globalThis.setTimeout(() => {\n'
         '      this.#soon = undefined;\n'
         '      this.onCSSModelChanged(null);\n'
         '    }, this.#node === node ? 0 : 150);\n'),
        ('  private onDOMModelChanged(',
         '  #soon?: ReturnType<typeof globalThis.setTimeout>;\n'
         '\n'
         '  private onDOMModelChanged('),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/ConsoleViewport.ts': [
        ('    this.partialViewportUpdate(prepare.bind(this));\n'
         '    this.#expandContent = false;\n'
         '    this.#render();\n',
         '    const top = (item: ConsoleViewportElement): number => item'
         '.element().getBoundingClientRect().top;\n'
         '    const edge = this.element.getBoundingClientRect().top;\n'
         '    const held = this.#stickToBottom ?\n'
         '        undefined :\n'
         '        this.renderedItems.find(item => item.element().getBoun'
         'dingClientRect().bottom > edge);\n'
         '    const before = held && top(held);\n'
         '    this.partialViewportUpdate(prepare.bind(this));\n'
         '    this.#expandContent = false;\n'
         '    this.#render();\n'
         '    if (held && before !== undefined) {\n'
         '      const hold = (): void => {\n'
         '        const moved = held.element().isConnected ? top(held) -'
         ' before : 0;\n'
         '        if (Math.abs(moved) >= 1) {\n'
         '          this.element.scrollTop += moved;\n'
         '        }\n'
         '      };\n'
         '      hold();\n'
         '      const at = this.element.scrollTop;\n'
         '      requestAnimationFrame(() => {\n'
         '        if (!this.#stickToBottom && this.element.scrollTop ==='
         ' at) {\n'
         '          hold();\n'
         '        }\n'
         '      });\n'
         '    }\n'),
        ('    const activeHeight = visibleHeight * 2;\n',
         '    const activeHeight = this.#stickToBottom ? visibleHeight :'
         ' visibleHeight * 2;\n'),
        ("    if (element.closest('.hidden-stack-trace, .hidden')) {\n",
         "    if (!this.#placesToo && element.closest('.console-message-"
         "anchor')) {\n"
         '      return false;\n'
         '    }\n'
         "    if (element.closest('.hidden-stack-trace, .hidden')) {\n"),
        ('  private selectedText(): string|null {\n'
         '    this.updateSelectionModel(this.element.getComponentSelecti'
         'on());\n'
         '    if (!this.headSelection || !this.anchorSelection) {\n'
         '      return null;\n'
         '    }\n',
         '  #placesToo = false;\n'
         '\n'
         '  private selectedText(): string|null {\n'
         '    this.updateSelectionModel(this.element.getComponentSelecti'
         'on());\n'
         '    if (!this.headSelection || !this.anchorSelection) {\n'
         '      return null;\n'
         '    }\n'
         '    this.#placesToo = [this.headSelection.node, this.anchorSel'
         'ection.node].every(node => {\n'
         '      return (node instanceof Element ? node : node?.parentEle'
         "ment)?.closest('.console-message-anchor');\n"
         '    });\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/DOMModel.ts': [
        ('  async resolvePromise(): Promise<DOMNode|null> {\n',
         '  async resolvePromise(): Promise<DOMNode|null> {\n'
         '    for (const node of this.#domModelInternal.idToDOMNode.valu'
         'es()) {\n'
         '      if (node.backendNodeId() === this.#backendNodeIdInternal'
         ') {\n'
         '        return node;\n'
         '      }\n'
         '    }\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/UIUtils.ts': [
        ('            (widget as any)[key] = config.widgetParams[key];\n'
         '            needsUpdate = true;\n',
         '            (widget as any)[key] = config.widgetParams[key];\n'
         '            needsUpdate ||= !((widget.constructor as unknown a'
         's {callsAreAlike?: boolean}).callsAreAlike &&\n'
         '                              typeof config.widgetParams[key] '
         "=== 'function' &&\n"
         '                              typeof oldConfig?.widgetParams?.'
         "[key] === 'function');\n"),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/PageFunctions.ts': [
        ('export function toStringForClipboard(',
         '    return String(this);\n'
         '  }\n'
         '}\n',
         'export function toStringForClipboard(this: Object, data: {\n'
         '  subtype: string|undefined,\n'
         '  indent: string,\n'
         '  form?: string,\n'
         '}): string|undefined {\n'
         "  const script = data.form === 'js';\n"
         "  const step = typeof data.indent === 'string' ? data.indent :"
         " '  ';\n"
         "  if (typeof this === 'undefined') {\n"
         '    return String(data.subtype);\n'
         '  }\n'
         "  if (data.subtype === 'node') {\n"
         '    return this instanceof Element ? this.outerHTML : this ins'
         'tanceof Node ? String(this.nodeValue) : undefined;\n'
         '  }\n'
         '  const open = new Map<unknown, string>();\n'
         '  const quote = (text: string): string => JSON.stringify(text)'
         ';\n'
         '  const key = (name: string): string => script && /^[A-Za-z_$]'
         '[\\w$]*$/.test(name) ? name : quote(name);\n'
         '  const list = (parts: string[], before: string, after: string'
         ', space: string): string => {\n'
         '    return parts.length ? `${before}\\n${parts.map(part => spac'
         "e + step + part).join(',\\n')}\\n${space}${after}` :\n"
         '                          before + after;\n'
         '  };\n'
         '  const write = (value: unknown, path: string, space: string):'
         ' string|undefined => {\n'
         '    switch (typeof value) {\n'
         "      case 'string':\n"
         '        return quote(value);\n'
         "      case 'boolean':\n"
         '        return String(value);\n'
         "      case 'number':\n"
         "        return Object.is(value, -0) && script ? '-0' :\n"
         '            Number.isFinite(value) || script  ? String(value) '
         ':\n'
         '                                                quote(String(v'
         'alue));\n'
         "      case 'bigint':\n"
         '        return script ? `${value}n` : quote(String(value));\n'
         "      case 'undefined':\n"
         "        return script ? 'undefined' : undefined;\n"
         "      case 'symbol':\n"
         "        return script ? `Symbol(${quote(value.description ?? '"
         "')})` : undefined;\n"
         "      case 'function':\n"
         '        return script ? Function.prototype.toString.call(value'
         ') : undefined;\n'
         '    }\n'
         '    if (value === null) {\n'
         "      return 'null';\n"
         '    }\n'
         '    const above = open.get(value);\n'
         '    if (above !== undefined) {\n'
         '      return quote(`[the same as ${above}]`);\n'
         '    }\n'
         '    if (value instanceof Date) {\n'
         "      const time = Number.isNaN(value.getTime()) ? 'Invalid Da"
         "te' : value.toISOString();\n"
         '      return script ? `new Date(${quote(time)})` : quote(time)'
         ';\n'
         '    }\n'
         '    if (value instanceof RegExp) {\n'
         '      return script ? String(value) : quote(String(value));\n'
         '    }\n'
         '    if (value instanceof Element) {\n'
         '      return quote(value.outerHTML);\n'
         '    }\n'
         '    if (value instanceof Boolean || value instanceof Number ||'
         ' value instanceof String) {\n'
         '      return write(value.valueOf(), path, space);\n'
         '    }\n'
         '    open.set(value, path);\n'
         '    const below = space + step;\n'
         '    const inside = (one: unknown, name: string): string => wri'
         "te(one, name, below) ?? 'null';\n"
         '    let text: string;\n'
         '    if (Array.isArray(value)) {\n'
         '      text = list(Array.from(value as unknown[], (one, at) => '
         "inside(one, `${path}[${at}]`)), '[', ']', space);\n"
         '    } else if (ArrayBuffer.isView(value) && !(value instanceof'
         ' DataView)) {\n'
         '      const kind = value.constructor.name;\n'
         '      const all = [...(value as unknown as Iterable<number>)].'
         "map(one => write(one, path, below)).join(', ');\n"
         '      text = script ? `new ${kind}([${all}])` : `[${all}]`;\n'
         '    } else if (value instanceof Map) {\n'
         '      const entries = [...value];\n'
         "      if (script || entries.some(([name]) => typeof name !== '"
         "string')) {\n"
         '        const pairs = entries.map(([name, one]) => `[${inside('
         'name, path)}, ${inside(one, `${path}.get(…)`)}]`);\n'
         "        text = list(pairs, script ? 'new Map([' : '[', script "
         "? '])' : ']', space);\n"
         '      } else {\n'
         '        text = list(entries.map(([name, one]) => `${quote(name'
         ")}: ${inside(one, `${path}.${name}`)}`), '{', '}', space);\n"
         '      }\n'
         '    } else if (value instanceof Set) {\n'
         '      text = list([...value].map(one => inside(one, path)), sc'
         "ript ? 'new Set([' : '[', script ? '])' : ']', space);\n"
         '    } else {\n'
         '      const one = value as object;\n'
         '      const names = Object.keys(one);\n'
         '      if (value instanceof Error) {\n'
         "        names.unshift(...['name', 'message', 'stack', 'cause']"
         '.filter(name => name in one && !names.includes(name)));\n'
         '      }\n'
         '      const parts: string[] = [];\n'
         '      for (const name of names) {\n'
         '        let part: string|undefined;\n'
         '        try {\n'
         '          part = write((value as Record<string, unknown>)[name'
         '], `${path}.${name}`, below);\n'
         '        } catch (problem) {\n'
         '          if (problem instanceof RangeError) {\n'
         '            throw problem;\n'
         '          }\n'
         '          part = quote(`[not readable: ${problem}]`);\n'
         '        }\n'
         '        if (part !== undefined) {\n'
         '          parts.push(`${key(name)}: ${part}`);\n'
         '        }\n'
         '      }\n'
         "      text = list(parts, '{', '}', space);\n"
         '    }\n'
         '    open.delete(value);\n'
         '    return text;\n'
         '  };\n'
         '  try {\n'
         "    return write(this, 'the whole', '');\n"
         '  } catch {\n'
         '    try {\n'
         '      return JSON.stringify(this, null, step);\n'
         '    } catch (problem) {\n'
         '      return `[too deep or too large to copy: ${problem}]`;\n'
         '    }\n'
         '  }\n'
         '}\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/sdk.ts': [
        ("import * as OverlayModel from './OverlayModel.js';\n",
         "import * as OverlayModel from './OverlayModel.js';\n"
         "import * as PageFunctions from './PageFunctions.js';\n"),
        ('  OverlayModel,\n',
         '  OverlayModel,\n'
         '  PageFunctions,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/Treeoutline.ts': [
        ('    if (!element || treeElementBylistItemNode.get(element) !=='
         ' this || element.hasSelection()) {\n',
         '    if (!element || treeElementBylistItemNode.get(element) !=='
         ' this || element.hasSelection() ||\n'
         '        Math.hypot(event.clientX - pressedAt.x, event.clientY '
         '- pressedAt.y) > 4) {\n'),
        ("    this.listItemNode.addEventListener('mousedown', (this.hand"
         'leMouseDown.bind(this) as EventListener), false);\n',
         "    this.listItemNode.addEventListener('mousedown', (this.hand"
         'leMouseDown.bind(this) as EventListener), false);\n'
         '    watchPresses();\n'),
        ('class TreeViewTreeElement extends TreeElement {\n',
         'const pressedAt = {x: 0, y: 0};\n'
         'let watching = false;\n'
         '\n'
         'function watchPresses(): void {\n'
         '  if (!watching) {\n'
         '    watching = true;\n'
         "    window.addEventListener('mousedown', event => Object.assig"
         'n(pressedAt, {x: event.clientX, y: event.clientY}), true);\n'
         '  }\n'
         '}\n'
         '\n'
         'class TreeViewTreeElement extends TreeElement {\n'),
        ("import {Keys} from './KeyboardShortcut.js';\n",
         "import {Keys} from './KeyboardShortcut.js';\n"
         "import * as Motion from './Motion.js';\n"),
        ("    this.listItemNode.classList.remove('expanded');\n"
         "    this.childrenListNode.classList.remove('expanded');\n"
         '    ARIAUtils.setExpanded(this.listItemNode, false);\n'
         '    this.expanded = false;\n',
         '    const fold = this.treeOutline && Motion.fold(this.children'
         'ListNode, this.treeOutline.contentElement);\n'
         "    this.listItemNode.classList.remove('expanded');\n"
         "    this.childrenListNode.classList.remove('expanded');\n"
         '    ARIAUtils.setExpanded(this.listItemNode, false);\n'
         '    this.expanded = false;\n'
         '    fold?.();\n'),
        ("    this.childrenListNode.classList.add('expanded');\n"
         '    ARIAUtils.setExpanded(this.listItemNode, true);\n'
         '\n'
         '    if (this.treeOutline) {\n',
         "    this.childrenListNode.classList.add('expanded');\n"
         '    ARIAUtils.setExpanded(this.listItemNode, true);\n'
         '\n'
         '    if (this.treeOutline) {\n'
         '      Motion.unfold(this.childrenListNode, this.treeOutline.co'
         'ntentElement);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/BUILD.gn': [
        ('    "ImagePreviewPopover.ts",\n',
         '    "HtmlEditor.ts",\n'
         '    "ImagePreviewPopover.ts",\n'),
        ('    "ComputedStyleWidget.ts",\n',
         '    "Mutations.ts",\n'
         '    "ComputedStyleWidget.ts",\n'),
        ('  ts_deps = [\n'
         '    "../../core/common:bundle",\n',
         '  ts_deps = [\n'
         '    "../../ui/reader:bundle",\n'
         '    "../../core/common:bundle",\n'),
        ('    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n',
         '    "../../ui/reader:bundle",\n'
         '    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/DOMTreeContextMenu.ts': [
        ("  editAsHtml: 'Edit as HTML',\n",
         "  editAsHtml: 'Edit HTML',\n"),
        ("                                         {jslogContext: 'eleme"
         "nts.edit-as-html'});\n",
         "                                         {jslogContext: 'eleme"
         "nts.edit-as-html'});\n"
         '    if (domNode.nodeType() === Node.ELEMENT_NODE && domNode.ch'
         'ildNodeCount()) {\n'
         "      contextMenu.editSection().appendItem('Edit what\\u2019s i"
         "nside',\n"
         '                                           () => domTreeWidget'
         '.toggleEditAsHTML(domNode, undefined, undefined, true),\n'
         "                                           {jslogContext: 'ele"
         "ments.edit-as-html'});\n"
         '    }\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/components/text_editor/BUILD.gn': [
        ('    "AccessiblePlaceholder.ts",\n',
         '    "AccessiblePlaceholder.ts",\n'
         '    "Addresses.ts",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/components/text_editor/text_editor.ts': [
        ("export * as AccessiblePlaceholder from './AccessiblePlaceholde"
         "r.js';\n",
         "export * as AccessiblePlaceholder from './AccessiblePlaceholde"
         "r.js';\n"
         "export * as Addresses from './Addresses.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/ui/components/text_editor/config.ts': [
        ("import {editorTheme} from './theme.js';\n",
         "import {addresses} from './Addresses.js';\n"
         "import {editorTheme} from './theme.js';\n"),
        ('    CM.highlightSelectionMatches(),\n'
         '    CM.history(),\n',
         '    CM.highlightSelectionMatches(),\n'
         '    addresses(),\n'
         '    CM.history(),\n'),
        ("          const iconName = open ? 'triangle-down' : 'triangle-"
         "right';\n",
         "          const iconName = open ? 'chevron-down' : 'chevron-ri"
         "ght';\n"),
        ('  const setting = Common.Settings.Settings.instance().resolve('
         'SettingsUI.MainSettings.uiThemeSettingDescriptor).get();\n'
         "  return setting === 'systemPreferred' ? window.matchMedia('(p"
         "refers-color-scheme: dark)').matches : setting === 'dark';\n",
         "  return document.documentElement.classList.contains('theme-wi"
         "th-dark-background');\n"),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/components/object_ui/ObjectPropertiesSection.ts': [
        ('    content = tooLong ? widget(ExpandableTextPropertyValue, {t'
         'ext}) : text;\n'
         '  } else if (isTrustedType) {\n',
         '    content = tooLong ? widget(ExpandableTextPropertyValue, {t'
         'ext}) : TextEditor.Addresses.withAddresses(text);\n'
         '  } else if (isTrustedType) {\n'),
        ('export function renderPropertyValue(value: SDK.RemoteObject.Re'
         'moteObject, wasThrown: boolean, showPreview: boolean,\n',
         'function copyRow(event: Event, object?: SDK.RemoteObject.Remot'
         'eObject): void {\n'
         '  const marked = (event.currentTarget as Node | null)?.getComp'
         'onentSelection();\n'
         '  if (!object || event.handled || (marked && !marked.isCollaps'
         'ed)) {\n'
         '    return;\n'
         '  }\n'
         '  event.handled = true;\n'
         '  event.stopPropagation();\n'
         '  const host = Host.InspectorFrontendHost.InspectorFrontendHos'
         'tInstance;\n'
         "  if (object.type === 'string') {\n"
         '    host.copyText(object.value as string);\n'
         '    return;\n'
         '  }\n'
         "  if (object.type !== 'object') {\n"
         '    host.copyText(object.description);\n'
         '    return;\n'
         '  }\n'
         '  void object\n'
         '      .callFunctionJSON(SDK.PageFunctions.toStringForClipboard'
         ", [{value: {subtype: object.subtype, indent: '  '}}])\n"
         '      .then(text => host.copyText(text ?? object.description))'
         ';\n'
         '}\n'
         '\n'
         'export function renderPropertyValue(value: SDK.RemoteObject.Re'
         'moteObject, wasThrown: boolean, showPreview: boolean,\n'),
        ('      @contextmenu=${onContextMenu}\n'
         '      @expand=${onExpand}\n'
         '      data-object-property-name-for-test=${property.name}\n',
         '      @contextmenu=${onContextMenu}\n'
         '      @expand=${onExpand}\n'
         '      @clipboard-copy=${(e: Event) => copyRow(e, property.obje'
         'ct ?? property.property.value)}\n'
         '      data-object-property-name-for-test=${property.name}\n'),
        ('                         e.detail.expanded, e.detail.recursive'
         'ly)} @contextmenu=${onRootItemContextMenuHandler}>\n',
         '                         e.detail.expanded, e.detail.recursive'
         'ly)} @contextmenu=${onRootItemContextMenuHandler} @clipboard-c'
         'opy=${\n'
         '                     (e: Event) => copyRow(e, input.objectTree'
         '.object)}>\n'),
    ],
    'third_party/devtools-frontend/src/config/gni/devtools_grd_files.gni': [
        ('  "front_end/ui/lit/lit.js",\n',
         '  "front_end/ui/lit/lit.js",\n'
         '  "front_end/ui/reader/reader.js",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/application/BUILD.gn': [
        ('    "KeyValueStorageItemsView.ts",\n',
         '    "Kept.ts",\n'
         '    "KeptWorld.ts",\n'
         '    "KeyValueStorageItemsView.ts",\n'),
        ('    "../../models/issues_manager:bundle",\n'
         '    "../../models/stack_trace:bundle",\n'
         '    "../../models/web_mcp:bundle",\n'
         '    "../../models/workspace:bundle",\n'
         '    "../../panels/console:bundle",\n',
         '    "../../models/issues_manager:bundle",\n'
         '    "../../models/logs:bundle",\n'
         '    "../../models/stack_trace:bundle",\n'
         '    "../../models/web_mcp:bundle",\n'
         '    "../../models/workspace:bundle",\n'
         '    "../../panels/console:bundle",\n'),
        ('    "../../ui/lit:bundle",\n'
         '    "../../ui/settings:bundle",\n',
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/reader:bundle",\n'
         '    "../../ui/settings:bundle",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/application/application.ts': [
        ("import * as ApplicationPanelSidebar from './ApplicationPanelSi"
         "debar.js';\n",
         '  WebMCPView,\n'
         '};\n',
         "import * as Kept from './Kept.js';\n"
         '\n'
         'export {\n'
         '  Kept,\n'
         '};\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/BUILD.gn': [
        ('    "requestPayloadView.css",\n',
         '    "requestPayloadView.css",\n'
         '    "requestReader.css",\n'),
        ('    "RequestPreviewView.ts",\n',
         '    "RequestPreviewView.ts",\n'
         '    "RequestReader.ts",\n'),
        ('    "RequestTimingView.ts",\n',
         '    "RequestTimingView.ts",\n'
         '    "RequestWords.ts",\n'),
        ('    "../../models/emulation:bundle",\n'
         '    "../../models/har:bundle",\n',
         '    "../../models/emulation:bundle",\n'
         '    "../../models/har:bundle",\n'
         '    "../../models/issues_manager:bundle",\n'),
        ('    "../../services/tracing:bundle",\n'
         '    "../../ui/components/adorners:bundle",\n',
         '    "../../services/tracing:bundle",\n'
         '    "../../third_party/diff:bundle",\n'
         '    "../../ui/components/adorners:bundle",\n'),
        ('    "../../ui/legacy/theme_support:bundle",\n'
         '    "../../ui/lit:bundle",\n',
         '    "../../ui/legacy/theme_support:bundle",\n'
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/reader:bundle",\n'),
        ('    "ResourceChunkView.ts",\n',
         '    "Widths.ts",\n'
         '    "ResourceChunkView.ts",\n'),
        ('    "RequestConditionsDrawer.ts",\n',
         '    "Owned.ts",\n'
         '    "RequestConditionsDrawer.ts",\n'),
        ('    "RequestWords.ts",\n',
         '    "RequestWords.ts",\n'
         '    "Told.ts",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/networkLogView.css': [
        ('  .network-log-grid.data-grid tr.selected,\n',
         '  .network-log-grid.data-grid tbody tr.revealed.selected,\n'
         '  .network-log-grid.data-grid tbody tr.revealed {\n'
         '    outline: none;\n'
         '    box-shadow: none;\n'
         '  }\n'
         '\n'
         '  .network-log-grid.data-grid .initiator-column .devtools-link'
         ',\n'
         '  .network-log-grid.data-grid .initiator-column button.link {\n'
         '    color: var(--sys-color-on-surface-subtle);\n'
         '    text-decoration: none;\n'
         '\n'
         '    &:hover {\n'
         '      text-decoration: underline;\n'
         '    }\n'
         '  }\n'
         '\n'
         '  .network-log-grid.data-grid :is(.status-column, .type-column'
         ', .size-column, .time-column) {\n'
         '    color: var(--sys-color-on-surface-subtle);\n'
         '    font-variant-numeric: tabular-nums;\n'
         '  }\n'
         '\n'
         '  .network-log-grid.data-grid tr.selected,\n'),
        ('    white-space: nowrap;\n'
         '    text-overflow: ellipsis;\n'
         '    overflow: hidden;\n'
         '    user-select: text;\n'
         '  }\n'
         '\n'
         '  devtools-toolbar.network-summary-bar {\n'
         '    border-bottom: 0;\n',
         '    white-space: nowrap;\n'
         '    overflow: hidden;\n'
         '    user-select: text;\n'
         '  }\n'
         '\n'
         '  devtools-toolbar.network-summary-bar {\n'
         '    border-bottom: 0;\n'
         '    flex-wrap: wrap;\n'
         '    max-height: 28px;\n'
         '    box-sizing: border-box;\n'),
        ('    background-color: transparent;\n'
         '  }\n'
         '}\n',
         '    background-color: transparent;\n'
         '  }\n'
         '}\n'
         '\n'
         '@scope to (devtools-widget > *) {\n'
         '  .network-named {\n'
         '    display: inline-flex;\n'
         '    width: calc(100% - 24px);\n'
         '    vertical-align: top;\n'
         '    container-type: inline-size;\n'
         '\n'
         '    & > span {\n'
         '      overflow: hidden;\n'
         '      text-overflow: ellipsis;\n'
         '      white-space: nowrap;\n'
         '    }\n'
         '\n'
         '    & > :first-child {\n'
         '      flex: 0 1 auto;\n'
         '      min-width: 44px;\n'
         '\n'
         '      &.short {\n'
         '        flex: none;\n'
         '        min-width: 0;\n'
         '      }\n'
         '\n'
         '      &.short + .network-owner {\n'
         '        flex: 0 1 auto;\n'
         '        max-width: none;\n'
         '      }\n'
         '    }\n'
         '  }\n'
         '\n'
         '  td:has(.network-console-icon) .network-named {\n'
         '    width: calc(100% - 44px);\n'
         '  }\n'
         '\n'
         '  @container (width < 84px) {\n'
         '    .network-named > .network-owner {\n'
         '      display: none;\n'
         '    }\n'
         '\n'
         '    .network-named > :first-child.short {\n'
         '      flex: 0 1 auto;\n'
         '    }\n'
         '  }\n'
         '\n'
         '  .network-owner {\n'
         '    flex: none;\n'
         '    max-width: calc(100% - 60px);\n'
         '    margin-left: 8px;\n'
         '    color: var(--own-third);\n'
         '  }\n'
         '\n'
         '  .network-owner .network-unsure {\n'
         '    width: 11px;\n'
         '    margin: 0 0 0 3px;\n'
         '  }\n'
         '\n'
         '  .network-owner .r-glyph:not(.network-unsure) {\n'
         '    display: inline-block;\n'
         '    width: 13px;\n'
         '    height: 13px;\n'
         '    margin-right: 5px;\n'
         '    vertical-align: -2px;\n'
         '    background: currentcolor;\n'
         '    mask: var(--r-glyph) center / contain no-repeat;\n'
         '  }\n'
         '\n'
         '  .network-log-grid.data-grid .network-owned-row:not(.selected'
         ', .network-error-row, .network-warning-row) .name-column {\n'
         '    color: var(--own-second);\n'
         '  }\n'
         '}\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/NetworkManager.ts': [
        ('      maxPostDataSize: MAX_EAGER_POST_REQUEST_BODY_LENGTH,\n',
         '      maxPostDataSize: MAX_EAGER_POST_REQUEST_BODY_LENGTH,\n'
         '      maxResourceBufferSize: 120 * 1000 * 1000,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/BUILD.gn': [
        ('    "sourcesView.css",\n',
         '    "sourcesView.css",\n'
         '    "stopped.css",\n'),
        ('    "SourcesView.ts",\n',
         '    "SourcesView.ts",\n'
         '    "Stopped.ts",\n'),
        ('    "../../ui/lit:bundle",\n'
         '    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n'
         '    "../common:bundle",\n',
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/reader:bundle",\n'
         '    "../../ui/settings:bundle",\n'
         '    "../../ui/visual_logging:bundle",\n'
         '    "../common:bundle",\n'),
        ('    "DebuggerPlugin.ts",\n'
         '    "Edit',
         '    "DebuggerPlugin.ts",\n'
         '    "Difference.ts",\n'
         '    "Edit'),
        ('    "FilePathScoreFunction.ts",\n'
         '    "Filtered',
         '    "FileList.ts",\n'
         '    "FilePathScoreFunction.ts",\n'
         '    "Filtered'),
        ('    "NavigatorView.ts",\n'
         '    "Open',
         '    "Lines.ts",\n'
         '    "NavigatorView.ts",\n'
         '    "Open'),
        ('    "PersistenceActions.ts",\n',
         '    "Page.ts",\n'
         '    "PersistenceActions.ts",\n'),
        ('    "dialog.css",\n',
         '    "dialog.css",\n'
         '    "fileList.css",\n'),
        ('    "../../third_party/codemirror.next:bundle",\n'
         '    "../../ui/components/buttons',
         '    "../../third_party/codemirror.next:bundle",\n'
         '    "../../third_party/third-party-web:bundle",\n'
         '    "../../ui/components/buttons'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/SourcesView.ts': [
        ('import {Events as UISourceCodeFrameEvents, UISourceCodeFrame} '
         "from './UISourceCodeFrame.js';\n",
         "import {pause, pauseOn} from './Stopped.js';\n"
         'import {Events as UISourceCodeFrameEvents, UISourceCodeFrame} '
         "from './UISourceCodeFrame.js';\n"),
        ('  const debuggerHidden = !isDebuggerSidebarOpen;\n',
         '    ></devtools-button>`;\n',
         '  if (!isDebuggerSidebarButtonEnabled) {\n'
         '    return nothing;\n'
         '  }\n'
         '  return html`\n'
         '    <devtools-button\n'
         '      class="toolbar-button"\n'
         '      title="Pause script execution"\n'
         '      aria-label="Pause script execution"\n'
         "      .iconName=${'pause'}\n"
         '      .variant=${Buttons.Button.Variant.TOOLBAR}\n'
         '      @click=${() => pause()}\n'
         '    ></devtools-button>\n'
         '    <devtools-button\n'
         '      class="toolbar-button"\n'
         '      title="Pause on…"\n'
         '      aria-label="Pause on…"\n'
         "      .iconName=${'chevron-down'}\n"
         '      .variant=${Buttons.Button.Variant.TOOLBAR}\n'
         '      @click=${(event: MouseEvent) => pauseOn(event)}\n'
         '    ></devtools-button>`;\n'),
        ('      ((!input.isInWrapper && !input.isTraceApp && input.isVer'
         'tical) ?\n',
         '      ((!input.isInWrapper && !input.isTraceApp) ?\n'),
        ('  const bottomToolbarContent: LitTemplate = (!input.isInWrappe'
         'r && !input.isTraceApp && !input.isVertical) ?\n',
         '      nothing;\n',
         '  const bottomToolbarContent: LitTemplate = nothing;\n'),
        ('import sourcesViewStyles from',
         "import {Page} from './Page.js';\n"
         'import sourcesViewStyles from'),
        ('    <div class="sources-toolbar" jslog',
         '    <div class="sources-toolbar" ?hidden=${Page.on && !input.s'
         'earchTarget} jslog'),
        ('  const bottomToolbarContent: LitTemplate = nothing;\n',
         '  const bottomToolbarContent: LitTemplate = html`<devtools-but'
         'ton class="toolbar-button" .iconName=${\'r-sliders\'}\n'
         '      .variant=${Buttons.Button.Variant.TOOLBAR} title="Source'
         's options"\n'
         "      @click=${(event: Event) => Reading.Options.open('sources"
         "', event.currentTarget as HTMLElement)}></devtools-button>`;\n"),
        ("import * as VisualLogging from '../../ui/visual_logging/visual"
         "_logging.js';\n",
         "import * as Reading from '../../ui/reader/reader.js';\n"
         "import * as VisualLogging from '../../ui/visual_logging/visual"
         "_logging.js';\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/accessibility/accessibility.ts': [
        ("import * as AccessibilityAnnouncementRecordingListView from '."
         "/AccessibilityAnnouncementRecordingListView.js';\n",
         '};\n',
         "import * as Reach from './Reach.js';\n"
         '\n'
         'export {\n'
         '  Reach,\n'
         '};\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/accessibility/accessibility-meta.ts': [
        ('  location: UI.ViewManager.ViewLocationValues.ELEMENTS_SIDEBAR'
         ',\n',
         '  location: UI.ViewManager.ViewLocationValues.PANEL,\n'),
        ('  order: 10,\n'
         '  persistence: UI.ViewManager.ViewPersistence.PERMANENT,\n',
         '  order: 90,\n'
         '  persistence: UI.ViewManager.ViewPersistence.CLOSEABLE,\n'),
        ('    return Accessibility.AccessibilitySidebarView.Accessibilit'
         'ySidebarView.instance();\n',
         '    return Accessibility.Reach.Reach.instance();\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/accessibility/BUILD.gn': [
        ('    "AccessibilitySubPane.ts",\n',
         '    "AccessibilitySubPane.ts",\n'
         '    "Reach.ts",\n'),
        ('    "../../ui/lit:bundle",\n',
         '    "../../ui/lit:bundle",\n'
         '    "../../ui/reader:bundle",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/theme_support/ThemeSupport.ts': [
        ("    const systemPreferredTheme = window.matchMedia('(prefers-c"
         "olor-scheme: dark)').matches ? 'dark' : 'default';\n"
         '\n'
         "    const useSystemPreferred = this.setting.get() === 'systemP"
         "referred' || isForcedColorsMode;\n"
         '    this.#themeName = useSystemPreferred ? systemPreferredThem'
         'e : this.setting.get();\n',
         "    const dark = isForcedColorsMode ? window.matchMedia('(pref"
         "ers-color-scheme: dark)').matches :\n"
         '                                      document.documentElement'
         ".classList.contains('theme-with-dark-background');\n"
         "    this.#themeName = dark ? 'dark' : 'default';\n"),
        ('  #applyTheme(): void {\n',
         '  refresh(): void {\n'
         '    this.#applyTheme();\n'
         '  }\n'
         '\n'
         '  #applyTheme(): void {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/BUILD.gn': [
        ('    "ListWidget.ts",\n',
         '    "ListWidget.ts",\n'
         '    "Motion.ts",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/legacy.ts': [
        ("import * as ListWidget from './ListWidget.js';\n",
         "import * as ListWidget from './ListWidget.js';\n"
         "import * as Motion from './Motion.js';\n"),
        ('  ListWidget,\n',
         '  ListWidget,\n'
         '  Motion,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/TabbedPane.ts': [
        ("import {ContextMenu} from './ContextMenu.js';\n",
         "import {ContextMenu} from './ContextMenu.js';\n"
         "import * as Motion from './Motion.js';\n"),
        ('    this.suspendInvalidations();\n'
         '    this.hideCurrentTab();\n'
         '    this.showTab(tab);\n'
         '    this.resumeInvalidations();\n',
         '    const left = this.currentTab?.view.element;\n'
         '    Motion.release(tab.view.element);\n'
         '    const glide = Motion.glide(this.tabsElement as HTMLElement'
         ', this.currentTab?.tabElement, tab.tabElement);\n'
         '    this.suspendInvalidations();\n'
         '    this.hideCurrentTab();\n'
         '    this.showTab(tab);\n'
         '    this.resumeInvalidations();\n'
         '    glide?.(tab.view.element, left);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/GlassPane.ts': [
        ("import glassPaneStyles from './glassPane.css.js';\n",
         "import glassPaneStyles from './glassPane.css.js';\n"
         "import * as Motion from './Motion.js';\n"),
        ('    this.#widget.show(document.body);\n'
         '    panes.add(this);\n'
         '    this.positionContent();\n',
         '    Motion.still(this.contentElement);\n'
         '    this.#widget.show(document.body);\n'
         '    panes.add(this);\n'
         '    this.positionContent();\n'
         '    Motion.open(this.contentElement, this.anchorBox);\n'),
        ('  }\n'
         '\n'
         '  #onDetach(): void {\n',
         '    if (!this.isShowing()) {\n'
         '      Motion.leave(this.element, this.contentElement);\n'
         '    }\n'
         '  }\n'
         '\n'
         '  #onDetach(): void {\n'),
        ('    const gutterSize = this.marginBehavior === MarginBehavior.'
         'NO_MARGIN ? 0 : 3;\n',
         '    const opening = Motion.still(this.contentElement);\n'
         '    const gutterSize = this.marginBehavior === MarginBehavior.'
         'NO_MARGIN ? 0 : 3;\n'),
        ('    this.contentElement.positionAt(positionX, positionY, conta'
         'iner);\n'
         '    this.#widget.doResize();\n',
         '    this.contentElement.positionAt(positionX, positionY, conta'
         'iner);\n'
         '    this.#widget.doResize();\n'
         '    if (opening) {\n'
         '      Motion.open(this.contentElement, this.anchorBox);\n'
         '    }\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/SplitWidget.ts': [
        ("import * as ARIAUtils from './ARIAUtils.js';\n",
         "import * as ARIAUtils from './ARIAUtils.js';\n"
         "import * as Motion from './Motion.js';\n"),
        ('    if (this.#showMode === ShowMode.BOTH) {\n'
         '      animate = false;\n'
         '    }\n'
         '\n'
         '    this.#cancelAnimation();\n',
         '    const both = this.#showMode === ShowMode.BOTH;\n'
         '    animate = !both && this.isShowing() && Motion.ready();\n'
         '    if (!both) {\n'
         '      this.#cancelAnimation();\n'
         '      this.#arriving = this.#showMode === ShowMode.ONLY_SIDEBA'
         'R ? this.#mainElement : this.#sidebarElement;\n'
         '    }\n'),
        ('    const animationTime = 50;\n',
         '    this.#animationFrameHandle = this.contentElement.window().'
         'requestAnimationFrame(boundAnimationFrame);\n'
         '  }\n',
         '    this.#animationCallback = callback || null;\n'
         '    const one = !reverse && this.#arriving || this.#sidebarEle'
         'ment;\n'
         '    Motion.side(one as HTMLElement, this.#isVertical, this.#se'
         'condIsSidebar === (one === this.#sidebarElement), reverse,\n'
         '                () => this.#cancelAnimation());\n'
         '  }\n'),
        ('    this.#updateShowMode(ShowMode.BOTH);\n'
         '    this.#updateLayout(animate);\n',
         '    this.#updateShowMode(ShowMode.BOTH);\n'
         '    this.#updateLayout();\n'
         '    if (animate) {\n'
         '      this.#animate(false);\n'
         '    }\n'),
        ('    if (animate) {\n'
         '      this.#animate(false);\n'
         '    } else {\n',
         'SIDEBAR_SIZE_CHANGED, this.sidebarSize());\n'
         '    }\n',
         '    this.doResize();\n'
         '    this.dispatchEventToListeners(Events.SIDEBAR_SIZE_CHANGED,'
         ' this.sidebarSize());\n'),
        ('    this.#setSidebarSizeDIP(this.#preferredSidebarSizeDIP(), B'
         'oolean(animate));\n',
         '    this.#setSidebarSizeDIP(this.#preferredSidebarSizeDIP());\n'),
        ('  #updateLayout(animate?: boolean): void {\n',
         '  #updateLayout(): void {\n'),
        ('    this.#setSidebarSizeDIP(sizeDIP, false, true);\n',
         '    this.#setSidebarSizeDIP(sizeDIP, true);\n'),
        ('    this.#setSidebarSizeDIP(constrainedSizeDIP, false, true);\n',
         '    this.#setSidebarSizeDIP(constrainedSizeDIP, true);\n'),
        ('  #setSidebarSizeDIP(sizeDIP: number, animate: boolean, userAc'
         'tion?: boolean): void {\n',
         '  #setSidebarSizeDIP(sizeDIP: number, userAction?: boolean): v'
         'oid {\n'),
        ('  #cancelAnimation(): void {\n',
         '  #arriving: Element|null = null;\n'
         '\n'
         '  #cancelAnimation(): void {\n'
         '    Motion.still(this.#sidebarElement);\n'
         '    Motion.still(this.#mainElement);\n'),
        ('    } else {\n'
         '      callback.call(this);\n'
         '    }\n'
         '\n'
         '    this.#sidebarSizeDIP = -1;\n'
         '    this.setResizable(false);\n',
         '    } else {\n'
         '      const only = this.#showMode === ShowMode.ONLY_MAIN ? thi'
         's.#mainElement :\n'
         '          this.#showMode === ShowMode.ONLY_SIDEBAR       ? thi'
         's.#sidebarElement :\n'
         '                                                           sha'
         'dowToShow;\n'
         '      callback.call(this);\n'
         '      if (only !== shadowToShow && this.isShowing() && Motion.'
         'ready()) {\n'
         '        Motion.enter(shadowToShow, shadowToShow === this.#main'
         'Element ? 1 : -1);\n'
         '      }\n'
         '    }\n'
         '\n'
         '    this.#sidebarSizeDIP = -1;\n'
         '    this.setResizable(false);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/console/ConsolePanel.ts': [
        ('    this.#drawerWasMinimized = inspectorView.isDrawerMinimized'
         '();\n'
         '    const wrapper = wrapperViewInstance;\n',
         '    const wrapper = wrapperViewInstance;\n'
         '    const from = wrapper?.isShowing() ? ConsoleView.instance()'
         '.element.getBoundingClientRect() : null;\n'),
        ('      inspectorView.setDrawerMinimized(true);\n'
         '    }\n'
         '    this.#ownsConsoleView = true;\n'
         '    this.performUpdate();\n',
         '      inspectorView.closeDrawer();\n'
         '    }\n'
         '    this.#ownsConsoleView = true;\n'
         '    this.performUpdate();\n'
         '    if (from) {\n'
         '      UI.Motion.carry(ConsoleView.instance().element, from);\n'
         '    }\n'),
        ('  #drawerWasMinimized = false;\n',
         ''),
        ('    this.#ownsConsoleView = false;\n'
         '    this.performUpdate();\n'
         '    const inspectorView',
         '      inspectorView.setDrawerMinimized(true);\n'
         '    }\n',
         '    this.#ownsConsoleView = false;\n'
         '    this.performUpdate();\n'
         '    wrapperViewInstance?.showViewInWrapper();\n'),
        ('      this.performUpdate();\n'
         '      UI.InspectorView.InspectorView.instance().setDrawerMinim'
         'ized(true);\n',
         '      this.performUpdate();\n'
         '      queueMicrotask(() => UI.InspectorView.InspectorView.inst'
         'ance().closeDrawer());\n'),
        ('  static updateContextFlavor(): void {\n',
         "  async reach(message: Parameters<ConsoleView['reach']>[0]): P"
         'romise<void> {\n'
         '    await ConsoleView.instance().reach(message);\n'
         '  }\n'
         '\n'
         '  static updateContextFlavor(): void {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/InspectorDrawerView.ts': [
        ('  setMinimized(minimized: boolean): void {\n'
         '    this.#setMinimizedInternal(minimized, this.isVisibleForEve'
         'nts());\n',
         '  setMinimized(_minimized: boolean): void {\n'
         '    this.#setMinimizedInternal(false, this.isVisibleForEvents('
         '));\n'),
        ('    splitWidget.installResizer(this.tabbedPane.headerElement()'
         ');\n',
         ''),
        ("  closeDrawer: 'Close drawer',\n",
         "  closeDrawer: 'Close',\n"),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/InspectorView.ts': [
        ('          InspectorView.instance().closeDrawer();\n'
         '        } else {\n',
         '          InspectorView.instance().closeDrawer();\n'
         '        } else if (InspectorView.instance().tabbedPane.selecte'
         "dTabId !== 'console') {\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/timeline/TimelineFlameChartView.ts': [
        ('            detailsSplit?.installResizer(details.headerElement'
         '());\n',
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/panels/network/forward/BUILD.gn': [
        ('  visibility = [\n'
         '    "../../../models/*",\n',
         '  visibility = [\n'
         '    "../../../entrypoints/main/*",\n'
         '    "../../../models/*",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/components/quick_open/BUILD.gn': [
        ('    "../../../../panels/snippets/*",\n',
         '    "../../../../entrypoints/main/*",\n'
         '    "../../../../panels/snippets/*",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/main/SimpleApp.ts': [
        ("import * as UI from '../../ui/legacy/legacy.js';\n",
         "import * as UI from '../../ui/legacy/legacy.js';\n"
         '\n'
         "import * as Find from './Find.js';\n"),
        ('    UI.InspectorView.InspectorView.instance().show(rootView.el'
         'ement);\n',
         '    rootView.element.append(Find.begin());\n'
         '    UI.InspectorView.InspectorView.instance().show(rootView.el'
         'ement);\n'),
        ("import * as Find from './Find.js';\n",
         "import * as Devices from './Devices.js';\n"
         "import * as Find from './Find.js';\n"),
        ('    const rootView = new UI.RootView.RootView(this.#universe);'
         '\n',
         '    const rootView = new UI.RootView.RootView(this.#universe);'
         '\n'
         '    Devices.know(this.#universe);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/SearchSourcesView.ts': [
        ("    await viewManager.showView('sources.search-sources-tab', t"
         'rue, omitFocus);\n',
         '      searchSourcesView.toggle(query);\n'
         '    }\n',
         '    void omitFocus;\n'
         '    void viewManager;\n'
         '    await UI.ActionRegistry.ActionRegistry.instance().getActio'
         "n('sources.search').execute({query});\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/emulation/BUILD.gn': [
        ('    "mediaQueryInspector.css",\n',
         '    "mediaQueryInspector.css",\n'
         '    "stage.css",\n'),
        ('    "AdvancedApp.ts",\n'
         '    "DeviceModeToolbar.ts",\n',
         '    "AdvancedApp.ts",\n'
         '    "DeviceBar.ts",\n'
         '    "DeviceModeToolbar.ts",\n'),
        ('    "MediaQueryInspector.ts",\n'
         '  ]\n',
         '    "MediaQueryInspector.ts",\n'
         '    "Stage.ts",\n'
         '  ]\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/emulation/emulation.ts': [
        ("import './DeviceModeView.js';\n",
         "import './DeviceModeView.js';\n"
         "import './DeviceBar.js';\n"
         "import './Stage.js';\n"),
        ("import * as MediaQueryInspector from './MediaQueryInspector.js"
         "';\n",
         "import * as MediaQueryInspector from './MediaQueryInspector.js"
         "';\n"
         "import * as Stage from './Stage.js';\n"),
        ('  MediaQueryInspector,\n',
         '  MediaQueryInspector,\n'
         '  Stage,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/emulation/DeviceModeView.ts': [
        ("import deviceModeViewStyles from './deviceModeView.css.js';\n",
         "import deviceModeViewStyles from './deviceModeView.css.js';\n"
         "import stageStyles from './stage.css.js';\n"),
        ('    <style>${deviceModeViewStyles}</style>\n',
         '    <style>${deviceModeViewStyles}</style>\n'
         '    <style>${stageStyles}</style>\n'),
        ('    this.model.addEventListener(EmulationModel.DeviceModeModel'
         '.Events.SCREENSHOT_COPY_FAILED, this.screenshotCopyFailed,\n'
         '                                this);\n',
         ''),
        ('  private screenshotCopyFailed(): void {\n'
         '    Snackbars.Snackbar.Snackbar.show({message: i18nString(UISt'
         'rings.screenshotCopyFailed)});\n'
         '  }\n'
         '\n',
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/panels/emulation/DeviceModeToolbar.ts': [
        ("import * as MobileThrottling from '../mobile_throttling/mobile"
         "_throttling.js';\n",
         "import * as MobileThrottling from '../mobile_throttling/mobile"
         "_throttling.js';\n"
         '\n'
         "import {draw} from './DeviceBar.js';\n"),
        ('  constructor(element?: HTMLElement, view: View = DEFAULT_VIEW'
         ') {\n',
         '  constructor(element?: HTMLElement, view: View = draw) {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/models/emulation/BUILD.gn': [
        ('    "EmulatedDevices.ts",\n',
         '    "EmulatedDevices.ts",\n'
         '    "NewDevices.ts",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/models/emulation/EmulatedDevices.ts': [
        ("import {Insets, MaxDeviceSize, MinDeviceSize} from './DeviceMo"
         "deModel.js';\n",
         "import {Insets, MaxDeviceSize, MinDeviceSize} from './DeviceMo"
         "deModel.js';\n"
         "import {current} from './NewDevices.js';\n"),
        ('    for (const emulatedDevice of emulatedDevices) {\n',
         '    for (const emulatedDevice of current(emulatedDevices)) {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/emulation/mediaQueryInspector.css': [
        ('.media-inspector-marker-label-container {\n'
         '  position: absolute;\n',
         '.media-inspector-marker-container {\n'
         '  height: 14px;\n'
         '}\n'
         '\n'
         '.media-inspector-marker-min-width,\n'
         '.media-inspector-marker-min-max-width,\n'
         '.media-inspector-marker-max-width {\n'
         '  --own-mark: var(--own-ochre);\n'
         '\n'
         '  border: 0;\n'
         '  border-radius: 4px;\n'
         '  background: color-mix(in srgb, var(--own-mark) 42%, var(--ow'
         'n-ground));\n'
         '}\n'
         '\n'
         '.media-inspector-marker-min-max-width {\n'
         '  --own-mark: var(--own-violet);\n'
         '}\n'
         '\n'
         '.media-inspector-marker-max-width {\n'
         '  --own-mark: var(--own-blue);\n'
         '}\n'
         '\n'
         '.media-inspector-marker-inactive :is(.media-inspector-marker-m'
         'in-width, .media-inspector-marker-min-max-width, .media-inspec'
         'tor-marker-max-width):not(:hover) {\n'
         '  background: color-mix(in srgb, var(--own-mark) 18%, var(--ow'
         'n-ground));\n'
         '}\n'
         '\n'
         '.media-inspector-marker:hover > * {\n'
         '  background: color-mix(in srgb, var(--own-mark) 60%, var(--ow'
         'n-ground));\n'
         '}\n'
         '\n'
         '.media-inspector-marker-label-container {\n'
         '  position: absolute;\n'),
        ('  font-size: var(--sys-typescale-body4-size);\n',
         '  font: 500 11px/14px var(--default-font-family);\n'),
    ],
    'third_party/devtools-frontend/src/front_end/entrypoints/inspector_main/RenderingOptions.ts': [
        ('      title=${label}\n',
         '      title=${subtitle}\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/components/settings_ui/SettingsUI.ts': [
        ('          aria-label=${name}\n'
         '          .disabled=',
         '          aria-label=${name}\n'
         '          title=${subtitle ?? nothing}\n'
         '          .disabled='),
    ],
    'third_party/devtools-frontend/src/front_end/panels/coverage/CoverageListView.ts': [
        ("'JS (per function)'",
         "'JS'"),
        ("'JS (per block)'",
         "'JS'"),
        ('<th id="unused-size" width="100px"',
         '<th id="unused-size" width="124px"'),
        ('<th id="size" width="60px"',
         '<th id="size" width="84px"'),
        ("usageVisualization: 'Usage visualization'",
         "usageVisualization: 'Usage'"),
        ('<th id="bars" width="250px"',
         '<th id="bars" width="90px"'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/coverage/CoverageView.ts': [
        ('          text: i18nString(UIStrings.clickTheReloadButtonSToRe'
         'loadAnd, {PH1: i18nString(UIStrings.reloadPage)}),\n',
         ''),
        ('        text: i18nString(UIStrings.clickTheRecordButtonSToStar'
         't, {PH1: i18nString(UIStrings.startRecording)}),\n',
         ''),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/CoveragePlugin.ts': [
        ('  override rightToolbarItems(): LitTemplate[] {\n'
         '    const title',
         '  override rightToolbarItems(): LitTemplate[] {\n'
         '    if (!this.coverage) {\n'
         '      return [];\n'
         '    }\n'
         '    const title'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/ViewRegistration.ts': [
        ("  STATUS_BAR = 'status-bar',\n",
         "  STATUS_BAR = 'status-bar',\n"
         "  LIVE_PAGE = 'live-page',\n"),
    ],
    'third_party/devtools-frontend/src/front_end/ui/settings/SourcesSettings.ts': [
        ('export const textEditorBracketClosingSettingDescriptor:',
         'export const codeTabSettingDescriptor: Common.Settings.Setting'
         'Descriptor<boolean> = {\n'
         "  name: 'code-tab',\n"
         '  type: Common.Settings.SettingType.BOOLEAN,\n'
         '  defaultValue: false,\n'
         '  storageType: Common.Settings.SettingStorageType.SYNCED,\n'
         '};\n'
         '\n'
         'export const textEditorBracketClosingSettingDescriptor:'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/sources-meta.ts': [
        ('SettingsUI.SettingUIRegistration.register(SettingsUI.SourcesSe'
         'ttings.textEditorBracketClosingSettingDescriptor, {\n',
         'SettingsUI.SettingUIRegistration.register(SettingsUI.SourcesSe'
         'ttings.codeTabSettingDescriptor, {\n'
         '  category: Common.Settings.SettingCategory.SOURCES,\n'
         "  title: () => i18n.i18n.lockedString('Elements and Sources in"
         " one tab'),\n"
         '});\n'
         '\n'
         'SettingsUI.SettingUIRegistration.register(SettingsUI.SourcesSe'
         'ttings.textEditorBracketClosingSettingDescriptor, {\n'),
        ('UI.ViewManager.registerLocationResolver({\n'
         '  name: UI.ViewManager.ViewLocationValues.NAVIGATOR_VIEW,\n',
         'UI.ViewManager.registerLocationResolver({\n'
         '  name: UI.ViewManager.ViewLocationValues.LIVE_PAGE,\n'
         '  category: UI.ViewManager.ViewLocationCategory.SOURCES,\n'
         '  async loadResolver() {\n'
         '    const Sources = await loadSourcesModule();\n'
         '    return Sources.SourcesPanel.SourcesPanel.instance();\n'
         '  },\n'
         '});\n'
         '\n'
         'UI.ViewManager.registerLocationResolver({\n'
         '  name: UI.ViewManager.ViewLocationValues.NAVIGATOR_VIEW,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/third_party/third-party-web/BUILD.gn': [
        ('    "../../models/trace/*",\n',
         '    "../../models/trace/*",\n'
         '    "../../panels/sources/*",\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/TabbedEditorContainer.ts': [
        ('export interface EditorSelectedEvent {\n'
         '  currentFile: Workspace.UISourceCode.UISourceCode;\n',
         'export interface EditorSelectedEvent {\n'
         '  currentFile: Workspace.UISourceCode.UISourceCode|null;\n'),
        ('import {UISourceCodeFrame',
         "import {Page, TAB} from './Page.js';\n"
         'import {UISourceCodeFrame'),
        ('  shortcuts: Array<{\n'
         '    description',
         '  page: {title: string, tooltip: string, widget: UI.Widget.Wid'
         'get, switcher: HTMLElement, front: boolean}|null;\n'
         '  shortcuts: Array<{\n'
         '    description'),
        ('slot="right">\n'
         '        ${input.rightToolbarItems}\n'
         '      </devtools-toolbar>\n',
         'slot="right">\n'
         '        ${input.page?.front ? input.page.switcher : input.righ'
         'tToolbarItems}\n'
         '      </devtools-toolbar>\n'
         '      ${input.page ? html`\n'
         '        <div id=${TAB}\n'
         '             class="vbox flex-auto"\n'
         '             label=${input.page.title}\n'
         '             tab-tooltip=${input.page.tooltip}\n'
         '             uncloseable\n'
         '             ?selected=${input.page.front}>\n'
         '             ${html`${widget(UI.Widget.WrapperWidget, {widget:'
         ' input.page.widget})}`}\n'
         '        </div>` : nothing}\n'),
        ('      openTabs: [...this.#files.entries()].map(([tabId, uiSour'
         'ceCode]) => {\n',
         '      page: this.#page && {\n'
         '        title: this.#page.name,\n'
         '        tooltip: this.#page.url,\n'
         '        widget: this.#pageWidget(this.#page),\n'
         '        switcher: this.#page.switcher,\n'
         '        front: this.pageInFront(),\n'
         '      },\n'
         '      openTabs: [...this.#files.entries()].filter(([, file]) ='
         '> !this.#page?.owns(file)).map(([tabId, uiSourceCode]) => {\n'),
        ('      activeTabId: this.#currentFile ? this.#tabIdForUISourceC'
         'ode(this.#currentFile) : undefined,\n',
         '      activeTabId: this.pageInFront() ? TAB :\n'
         '          this.#currentFile           ? this.#tabIdForUISource'
         'Code(this.#currentFile) :\n'
         '                                        undefined,\n'),
        ('  readonly #view: View;\n'
         '  readonly #tabDelegate: EditorContainerTabDelegate;\n',
         '  readonly #page: Page|null = Page.on ? Page.instance() : null'
         ';\n'
         "  #awaited = '';\n"
         '  readonly #view: View;\n'
         '  readonly #tabDelegate: EditorContainerTabDelegate;\n'),
        ('    this.#reentrantShow = false;\n'
         '\n'
         '    this.performUpdate();\n',
         '    this.#reentrantShow = false;\n'
         '    this.#page?.hold(this);\n'
         "    this.#page?.addEventListener('changed', () => this.#schedu"
         'leUpdate());\n'
         '\n'
         '    this.performUpdate();\n'),
        ('  showFile(uiSourceCode: Workspace.UISourceCode.UISourceCode):'
         ' void {\n',
         '  pageInFront(): boolean {\n'
         '    return this.#page !== null && (!this.#currentFile || this.'
         '#page.owns(this.#currentFile));\n'
         '  }\n'
         '\n'
         '  #pageWidget(page: Page): UI.Widget.Widget {\n'
         "    return (page.mode === 'sent' && this.#currentFile && this."
         'visibleView) || page.widget;\n'
         '  }\n'
         '\n'
         '  showPage(file: Workspace.UISourceCode.UISourceCode|null): vo'
         'id {\n'
         "    this.#awaited = '';\n"
         '    if (file) {\n'
         '      this.#showFile(file, false);\n'
         '      return;\n'
         '    }\n'
         '    const previousView = this.#currentView;\n'
         '    this.#removeViewListeners();\n'
         '    this.#currentFile = null;\n'
         '    this.#currentView = null;\n'
         '    this.#scheduleUpdate();\n'
         '    this.onEditorSelected?.({currentFile: null, currentView: n'
         'ull, previousView, userGesture: true});\n'
         '    this.#page?.moved();\n'
         '  }\n'
         '\n'
         '  showFile(uiSourceCode: Workspace.UISourceCode.UISourceCode):'
         ' void {\n'),
        ('    this.#removeViewListeners();\n'
         '    this.#currentFile = uiSourceCode;\n'
         '\n'
         '    let tabId: string;\n',
         '    this.#removeViewListeners();\n'
         '    this.#currentFile = uiSourceCode;\n'
         "    this.#awaited = '';\n"
         '    if (this.#page?.owns(uiSourceCode)) {\n'
         '      this.#page.sent();\n'
         '    }\n'
         '\n'
         '    let tabId: string;\n'),
        ('    if (!index) {\n'
         '      this.#showFile(uiSourceCode, false);\n'
         '      return;\n'
         '    }\n',
         '    if (this.#page ? this.#awaited === uiSourceCode.canonicalS'
         'criptId() : !index) {\n'
         '      this.#showFile(uiSourceCode, false);\n'
         '      return;\n'
         '    }\n'),
        ('    if (!this.#currentFile) {\n'
         '      this.#showFile(uiSourceCode, false);\n'
         '    }\n'
         '    return tabId;\n',
         '    if (!this.#currentFile && !this.#page) {\n'
         '      this.#showFile(uiSourceCode, false);\n'
         '    }\n'
         '    return tabId;\n'),
        ('  #removeUISourceCodes(uiSourceCodes: Workspace.UISourceCode.U'
         'ISourceCode[]): void {\n',
         '  #removeUISourceCodes(uiSourceCodes: Workspace.UISourceCode.U'
         'ISourceCode[]): void {\n'
         '    if (this.#currentFile && uiSourceCodes.includes(this.#curr'
         'entFile) && !this.#page?.owns(this.#currentFile)) {\n'
         '      this.#awaited = this.#currentFile.canonicalScriptId();\n'
         '    }\n'),
        ('      this.#currentView = null;\n'
         '      this.#currentFile = null;\n'
         '    }\n'
         '    const viewSourceCode',
         '      this.#currentView = null;\n'
         '      this.#currentFile = null;\n'
         '      if (this.#page && isUserGesture) {\n'
         '        this.#page.moved();\n'
         '        const before = this.#tabsHistory.filter(id => id !== t'
         'abId).map(id => this.#files.get(id)).find(Boolean);\n'
         '        if (before) {\n'
         '          window.queueMicrotask(() => {\n'
         '            if (!this.#currentFile && this.#tabIds.has(before)'
         ') {\n'
         '              this.#showFile(before, false);\n'
         '            }\n'
         '          });\n'
         '        }\n'
         '      }\n'
         '    }\n'
         '    const viewSourceCode'),
        ('                          (e as CustomEvent<{isUserGesture?: b'
         'oolean}>).detail.isUserGesture);\n'
         '        this.#scheduleUpdate();\n'
         '      },\n'
         '    };\n',
         '                          (e as CustomEvent<{isUserGesture?: b'
         'oolean}>).detail.isUserGesture);\n'
         '        if (!this.pageInFront()) {\n'
         '          this.#scheduleUpdate();\n'
         '        }\n'
         '      },\n'
         '    };\n'),
        ('  #tabSelected(tabId: string, isUserGesture?: boolean): void {'
         '\n',
         '  #tabSelected(tabId: string, isUserGesture?: boolean): void {'
         '\n'
         '    if (tabId === TAB && this.#page) {\n'
         '      if (!this.pageInFront()) {\n'
         '        void this.#page.show(this.#page.mode);\n'
         '      }\n'
         '      return;\n'
         '    }\n'),
        ('    tabIds.forEach(id => this.#tabClosed(id, false));\n'
         '    this.#scheduleUpdate();\n'
         '  }\n'
         '\n'
         '  #editorClosedByUserAction',
         '    tabIds.forEach(id => this.#tabClosed(id, false));\n'
         "    if (!this.#currentFile && this.#page?.mode === 'sent') {\n"
         '      const sent = this.#page.file();\n'
         '      if (sent && !uiSourceCodes.includes(sent)) {\n'
         '        this.#showFile(sent, false);\n'
         '      }\n'
         '    }\n'
         '    this.#scheduleUpdate();\n'
         '  }\n'
         '\n'
         '  #editorClosedByUserAction'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/ViewManager.ts': [
        ('export {\n'
         '  getLocalizedViewLocationCategory,\n'
         '  getRegisteredLocationResolvers,\n',
         'export {\n'
         '  getLocalizedViewLocationCategory,\n'
         '  getRegisteredLocationResolvers,\n'
         '  getRegisteredViewExtensions,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/legacy/components/source_frame/SourceFrame.ts': [
        ('    } else if (this.prettyInternal) {\n'
         '      formatNumber = (lineNumber: number, state: CodeMirror.Ed'
         'itorState) => {\n',
         "        return '-';\n"
         '      };\n'
         '    }\n',
         '    }\n'),
        ('      } else {\n'
         '        this.#sourcePositionText = i18nString(UIStrings.lineSC'
         'olumnS, {PH1: location[0] + 1, PH2: location[1] + 1});\n',
         '      } else {\n'
         '        this.#sourcePositionText = i18nString(UIStrings.lineSC'
         'olumnS, {PH1: lineNumber + 1, PH2: columnNumber + 1}) +\n'
         '            (this.prettyInternal ? `, in the original ${locati'
         "on[0] + 1}:${location[1] + 1}` : '');\n"),
    ],
    'third_party/devtools-frontend/src/front_end/panels/sources/GoToLineQuickOpen.ts': [
        ('    sourceFrame.revealPosition({lineNumber: position.line - 1,'
         ' columnNumber: position.column - 1});\n',
         '    sourceFrame.revealPosition(\n'
         '        sourceFrame.pretty && position.column < 1 ?\n'
         '            sourceFrame.editorLocationToUILocation(\n'
         '                Math.min(position.line, sourceFrame.textEditor'
         '.state.doc.lines) - 1, 0) :\n'
         '            {lineNumber: position.line - 1, columnNumber: posi'
         'tion.column - 1});\n'),
        ('sourceFrame.editorLocationToUILocation(editorState.doc.lines -'
         ' 1).lineNumber + 1;',
         'editorState.doc.lines;'),
    ],
    'third_party/devtools-frontend/src/front_end/ui/components/adorners/adorner.css': [
        ('  height: var(--sys-size-7);\n'
         '  line-height: 13px;\n'
         '  padding: 0 var(--sys-size-4);\n'
         '  font-size: var(--override-adorner-font-size, 8.5px);\n'
         '  color: var(--override-adorner-text-color, var(--sys-color-pr'
         'imary));\n'
         '  background-color: var(--override-adorner-background-color, v'
         'ar(--sys-color-cdt-base-container));\n'
         '  border: var(--sys-size-1) solid var(--override-adorner-borde'
         'r-color, var(--sys-color-tonal-outline));\n'
         '  border-radius: 10px;\n',
         '  height: 16px;\n'
         '  padding: 0 5px;\n'
         '  font: 500 11px/16px var(--default-font-family);\n'
         '  color: var(--override-adorner-text-color, var(--own-second))'
         ';\n'
         '  background-color: var(--override-adorner-background-color, v'
         'ar(--own-soft));\n'
         '  border-radius: 5px;\n'),
        ('  border: var(--sys-size-1) solid var(--override-adorner-activ'
         'e-background-color, var(--sys-color-primary));\n'
         '\n',
         ''),
        ('::slotted(*) {\n'
         '  height: 10px;\n'
         '}',
         '::slotted(*) {\n'
         '  height: 16px;\n'
         '}'),
    ],
    'third_party/devtools-frontend/src/v8/include/js_protocol.pdl': [
        ('  command pause\n',
         '  command pause\n'
         '\n'
         '  experimental command setCourseRecording\n'
         '    parameters\n'
         '      boolean enabled\n'),
        ('      experimental optional StackTraceId parentId\n',
         '      experimental optional StackTraceId parentId\n'
         '      experimental optional string course\n'),
    ],
    'third_party/devtools-frontend/src/front_end/models/har/Log.ts': [
        ('        exportedInitiator.stack = initiator.stack;\n',
         '        exportedInitiator.stack =\n'
         '            JSON.parse(JSON.stringify(initiator.stack, (name, '
         "value) => name === 'course' ? undefined : value));\n"),
    ],
    'third_party/devtools-frontend/src/front_end/models/logs/NetworkLog.ts': [
        ('        if (initiator.stack?.callFrames?.length) {\n',
         '        if (type === SDK.NetworkRequest.InitiatorType.SCRIPT &'
         '& initiator.stack) {\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/elements-meta.ts': [
        ('    return Elements.EventListenersWidget.EventListenersWidget.'
         'instance();\n',
         '    return Elements.EventListenersWidget.EventListenersWidget.'
         'instance();\n'
         '  },\n'
         '});\n'
         '\n'
         'UI.ViewManager.registerViewExtension({\n'
         '  location: UI.ViewManager.ViewLocationValues.ELEMENTS_SIDEBAR'
         ',\n'
         "  id: 'elements.mutations',\n"
         "  commandPrompt: () => i18n.i18n.lockedString('Show Mutations'"
         '),\n'
         "  title: () => i18n.i18n.lockedString('Mutations'),\n"
         '  order: 6,\n'
         '  persistence: UI.ViewManager.ViewPersistence.PERMANENT,\n'
         '  async loadView() {\n'
         '    const Elements = await loadElementsModule();\n'
         '    return new Elements.Mutations.Mutations();\n'),
    ],
    'third_party/devtools-frontend/src/front_end/panels/elements/elements.ts': [
        ("import * as ComputedStyleWidget from './ComputedStyleWidget.js"
         "';\n",
         "import * as Mutations from './Mutations.js';\n"
         "import * as ComputedStyleWidget from './ComputedStyleWidget.js"
         "';\n"),
        ('  AccessibilityTreeUtils,\n',
         '  Mutations,\n'
         '  AccessibilityTreeUtils,\n'),
    ],
    'third_party/devtools-frontend/src/front_end/core/sdk/DebuggerModel.ts': [
        ('  static async modelForDebuggerId(debuggerId: string): Promise'
         '<DebuggerModel|null> {\n',
         '  static secret = false;\n'
         '\n'
         '  static async modelForDebuggerId(debuggerId: string): Promise'
         '<DebuggerModel|null> {\n'),
        ('    return this.agent.invoke_setAsyncCallStackDepth({maxDepth}'
         ');\n',
         '    void this.agent.invoke_setCourseRecording({enabled}).then('
         'answer => {\n'
         '      DebuggerModel.secret ||= /private/.test(String(answer.ge'
         'tError()));\n'
         '    });\n'
         '    return this.agent.invoke_setAsyncCallStackDepth({maxDepth}'
         ');\n'),
    ],
    'third_party/devtools-frontend/src/third_party/blink/public/devtools_protocol/domains/DOM.pdl': [
        ('      optional Runtime.StackTrace creation\n'
         '\n',
         '      optional Runtime.StackTrace creation\n'
         '\n'
         '  experimental type NodeChange extends object\n'
         '    properties\n'
         '      string kind\n'
         '      string name\n'
         '      optional string before\n'
         '      optional string after\n'
         '      optional boolean partial\n'
         '      number age\n'
         '      optional string stack\n'
         '\n'
         '  experimental command getLastChanges\n'
         '    parameters\n'
         '      NodeId nodeId\n'
         '    returns\n'
         '      array of NodeChange changes\n'
         '\n'),
    ],
}

GLASS = {
    'third_party/blink/renderer/core/paint/build.gni': [
        ('  "highlight_overlay.cc",\n',
         (
             '  "ground.cc",\n'
             '  "ground.h",\n'
             '  "highlight_overlay.cc",\n')),
    ],
    'third_party/blink/renderer/core/paint/view_painter.cc': [
        ((
             '#include "third_party/blink/renderer/core/paint/object_painter.h"\n'),
         (
             '#include "third_party/blink/renderer/core/paint/ground.h"\n'
             '#include "third_party/blink/renderer/core/paint/object_painter.h"\n')),
        ((
             '          : base_background_color.Blend(root_element_background_color);\n'),
         (
             '          : base_background_color.Blend(root_element_background_color);\n'
             '  if (const auto ground = GroundOf(document)) {\n'
             '    combined_background_color = *ground;\n'
             '  }\n')),
    ],
    'third_party/blink/renderer/core/paint/box_fragment_painter.cc': [
        ((
             '#include "third_party/blink/renderer/core/paint/box_decoration_data.h"\n'),
         (
             '#include "third_party/blink/renderer/core/paint/box_decoration_data.h"\n'
             '#include "third_party/blink/renderer/core/paint/ground.h"\n')),
        ((
             '  if (layout_box.BackgroundIsKnownToBeObscured())\n'
             '    return;\n'),
         (
             '  if (layout_box.BackgroundIsKnownToBeObscured() || IsGround(layout_box)) {\n'
             '    return;\n'
             '  }\n')),
        ((
             '    DisplayItem::Type display_item_type,\n'
             '    const BoxDecorationData& box_decoration_data) {\n'),
         (
             '    DisplayItem::Type display_item_type,\n'
             '    const BoxDecorationData& box_decoration_data) {\n'
             '  PaintBar(paint_info, To<LayoutBox>(*box_fragment_.GetLayoutObject()),\n'
             '           paint_rect, background_client);\n')),
    ],
    'third_party/blink/renderer/core/frame/local_frame_view.cc': [
        ((
             '#include "third_party/blink/renderer/core/paint/paint_layer.h"\n'),
         (
             '#include "third_party/blink/renderer/core/paint/ground.h"\n'
             '#include "third_party/blink/renderer/core/paint/paint_layer.h"\n')),
        ('    GetPage()->GetLinkHighlight().UpdateBeforePrePaint();\n',
         (
             '    GetPage()->GetLinkHighlight().UpdateBeforePrePaint();\n'
             '    UpdateGround(*this);\n')),
        ((
             '  Color result = BaseBackgroundColor();\n'
             '\n'
             '  bool blend_with_base = true;\n'),
         (
             '  if (const auto ground = GroundOf(*frame_->GetDocument())) {\n'
             '    return *ground;\n'
             '  }\n'
             '  Color result = BaseBackgroundColor();\n'
             '\n'
             '  bool blend_with_base = true;\n')),
    ],
    'third_party/blink/renderer/core/exported/web_view_impl.cc': [
        ((
             '#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"\n'),
         (
             '#include "third_party/blink/renderer/core/paint/ground.h"\n'
             '#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"\n')),
        ('namespace blink {\n',
         (
             'namespace blink {\n'
             'namespace {\n'
             '\n'
             'int ShareOf(SkColor color) {\n'
             '  const int alpha = SkColorGetA(color);\n'
             '  return alpha ? alpha : 255;\n'
             '}\n'
             '\n'
             '}\n')),
        ((
             '  page_->SetRendererPreferences(renderer_preferences_);\n'
             '  CoreInitializer'),
         (
             '  page_->SetRendererPreferences(renderer_preferences_);\n'
             '  SetGroundShare(*page_, ShareOf(page_base_background_color_));\n'
             '  CoreInitializer')),
        ('    return Color::FromSkColor(page_base_background_color_);\n',
         (
             '    return Color::FromSkColor(\n'
             '        ShareOf(page_base_background_color_) < 255\n'
             '            ? SkColorSetA(page_base_background_color_, 255)\n'
             '            : page_base_background_color_);\n')),
        ('  page_base_background_color_ = new_color;\n',
         (
             '  page_base_background_color_ = new_color;\n'
             '  SetGroundShare(*page_, ShareOf(new_color));\n')),
    ],
    'content/browser/renderer_host/render_widget_host_view_base.cc': [
        ((
             '  return bg_color ? SkColorGetA(*bg_color) == SK_AlphaOPAQUE : true;\n'),
         (
             '  return !bg_color || SkColorGetA(*bg_color) == SK_AlphaOPAQUE ||\n'
             '         (clear_ && SkColorGetA(*bg_color) != SK_AlphaTRANSPARENT);\n')),
        ((
             '  default_background_color_ = other_base.default_background_color_;\n'),
         (
             '  default_background_color_ = other_base.default_background_color_;\n'
             '  clear_ = other_base.clear_;\n')),
        ('void RenderWidgetHostViewBase::CopyFromSurface(\n',
         (
             'namespace {\n'
             '\n'
             'base::OnceCallback<void(const content::CopyFromSurfaceResult&)> Solid(\n'
             '    std::optional<SkColor> color,\n'
             '    bool glass,\n'
             '    base::OnceCallback<void(const content::CopyFromSurfaceResult&)> callback) {\n'
             '  const int alpha = color ? SkColorGetA(*color) : SK_AlphaOPAQUE;\n'
             '  if (!glass || g_copies_raw || alpha == SK_AlphaOPAQUE || alpha == SK_AlphaTRANSPARENT) {\n'
             '    return callback;\n'
             '  }\n'
             '  return base::BindOnce(\n'
             '      [](SkColor color,\n'
             '         base::OnceCallback<void(const content::CopyFromSurfaceResult&)>\n'
             '             callback,\n'
             '         const content::CopyFromSurfaceResult& copied) {\n'
             '        SkBitmap solid;\n'
             '        if (!copied.has_value() || copied->bitmap.drawsNothing() ||\n'
             '            !solid.tryAllocPixels(copied->bitmap.info().makeAlphaType(\n'
             '                kOpaque_SkAlphaType))) {\n'
             '          std::move(callback).Run(copied);\n'
             '          return;\n'
             '        }\n'
             '        solid.eraseColor(color);\n'
             '        SkCanvas(solid).drawImage(copied->bitmap.asImage(), 0, 0);\n'
             '        std::move(callback).Run(viz::CopyOutputBitmapWithMetadata(\n'
             '            solid, copied->tracked_element_rects));\n'
             '      },\n'
             '      SkColorSetA(*color, SK_AlphaOPAQUE), std::move(callback));\n'
             '}\n'
             '\n'
             '}\n'
             '\n'
             'void RenderWidgetHostViewBase::SetClear(bool clear) {\n'
             '  if (std::exchange(clear_, std::optional<bool>(clear)) != clear &&\n'
             '      RenderWidgetHostViewBase::GetBackgroundColor()) {\n'
             '    UpdateBackgroundColor();\n'
             '  }\n'
             '}\n'
             '\n'
             'void RenderWidgetHostViewBase::CopyFromSurface(\n')),
        ((
             '  CopyFromSurfaceImpl(src_rect, output_size, /*is_copy_request_secure=*/false,\n'
             '                      timeout, std::move(callback));\n'),
         (
             '  CopyFromSurfaceImpl(src_rect, output_size, false, timeout,\n'
             '                      Solid(content_background_color_, clear_.has_value(),\n'
             '                            std::move(callback)));\n')),
        ((
             '  CopyFromSurfaceImpl(src_rect, output_size, /*is_copy_request_secure=*/true,\n'
             '                      timeout, std::move(callback));\n'),
         (
             '  CopyFromSurfaceImpl(src_rect, output_size, true, timeout,\n'
             '                      Solid(content_background_color_, clear_.has_value(),\n'
             '                            std::move(callback)));\n')),
        ((
             '#include "content/browser/renderer_host/render_widget_host_view_base.h"\n'),
         (
             '#include "content/browser/renderer_host/render_widget_host_view_base.h"\n'
             '\n'
             '#include "third_party/skia/include/core/SkCanvas.h"\n'
             '#include "third_party/skia/include/core/SkImage.h"\n')),
    ],
    'content/browser/renderer_host/render_widget_host_view_base.h': [
        ('  void SetContentBackgroundColor(SkColor color);\n',
         (
             '  void SetContentBackgroundColor(SkColor color);\n'
             '  void SetClear(bool clear) override;\n'
             '  std::optional<bool> clear() const { return clear_; }\n')),
        ('  std::optional<SkColor> content_background_color_;\n',
         (
             '  std::optional<SkColor> content_background_color_;\n'
             '  std::optional<bool> clear_;\n')),
    ],
    'content/public/browser/render_widget_host_view.h': [
        ('class CONTENT_EXPORT RenderWidgetHostView {\n',
         (
             'inline bool g_copies_raw = false;\n'
             '\n'
             'class CONTENT_EXPORT RenderWidgetHostView {\n')),
        ('  virtual void SetBackgroundColor(SkColor color) = 0;\n',
         (
             '  virtual void SetBackgroundColor(SkColor color) = 0;\n'
             '  virtual void SetClear(bool clear) {}\n')),
    ],
    'content/browser/renderer_host/render_widget_host_view_mac.mm': [
        ((
             '  SkColor color = *RenderWidgetHostViewBase::GetBackgroundColor();\n'
             '  SetBackgroundLayerColor(color);\n'),
         (
             '  SkColor color = *RenderWidgetHostViewBase::GetBackgroundColor();\n'
             '  if (clear() && SkColorGetA(color) != SK_AlphaTRANSPARENT) {\n'
             '    color = *clear() && SkColorGetA(color) != SK_AlphaOPAQUE\n'
             '                ? SK_ColorTRANSPARENT\n'
             '                : SkColorSetA(color, SK_AlphaOPAQUE);\n'
             '  }\n'
             '  SetBackgroundLayerColor(color);\n')),
    ],
}

CALLS = {
    'third_party/blink/renderer/bindings/core/v8/script_function.cc': [
        ('    ScriptState* script_state = ScriptState::ForCurrentRealm(isolate);\n'
         '    holder->function_->CallRaw(script_state, args);\n',
         '    if (!holder || !holder->function_) {\n      return;\n    }\n'
         '    ScriptState* script_state = ScriptState::ForCurrentRealm(isolate);\n'
         '    holder->function_->CallRaw(script_state, args);\n'),
    ],
}

COURSE = {
    'v8/BUILD.gn': [
        ('    "src/debug/debug-coverage.h",\n',
         '    "src/debug/course.h",\n'
         '    "src/debug/debug-coverage.h",\n'),
        ('    "src/debug/debug-coverage.cc",\n',
         '    "src/debug/course.cc",\n'
         '    "src/debug/debug-coverage.cc",\n'),
        ('        "--abort-on-bad-builtin-profile-data",\n',
         '        "--warn-about-builtin-profile-data",\n'),
    ],
    'v8/include/js_protocol.pdl': [
        ('  command pause\n',
         '  command pause\n'
         '\n'
         '  experimental command setCourseRecording\n'
         '    parameters\n'
         '      boolean enabled\n'),
        ('      experimental optional StackTraceId parentId\n',
         '      experimental optional StackTraceId parentId\n'
         '      experimental optional string course\n'),
    ],
    'v8/include/v8-inspector.h': [
        ('  virtual void allAsyncTasksCanceled() = 0;\n',
         '  virtual void allAsyncTasksCanceled() = 0;\n'
         '  virtual bool courseRecorded() = 0;\n'
         '  virtual void courseNote(const char* text, bool begin) = 0;\n'),
    ],
    'v8/src/execution/isolate.cc': [
        ('  initialized_from_snapshot_ = !create_heap_objects;\n',
         '  initialized_from_snapshot_ = !create_heap_objects;\n'
         '  if (v8_flags.course) Course::Turn(this, true);\n'),
    ],
    'v8/src/execution/isolate.h': [
        ('#include "src/common/ptr-compr.h"\n',
         '#include "src/debug/course.h"\n'
         '#include "src/common/ptr-compr.h"\n'),
        ('  bool allow_atomics_wait() { return allow_atomics_wait_; }\n',
         '  bool allow_atomics_wait() { return allow_atomics_wait_; }\n'
         '  CourseState* course_state() { return &course_state_; }\n'),
        ('  bool allow_atomics_wait_ = true;\n',
         '  bool allow_atomics_wait_ = true;\n'
         '  CourseState course_state_;\n'),
    ],
    'v8/src/flags/flag-definitions.h': [
        ('DEFINE_BOOL(trace, false, "trace javascript function calls")\n',
         'DEFINE_BOOL(trace, false, "trace javascript function calls")\n'
         'DEFINE_BOOL(course, false, "write down what runs from the star'
         't")\n'),
    ],
    'v8/src/roots/roots.h': [
        ('  V(WeakArrayList, detached_contexts, DetachedContexts)       '
         '               \\\n',
         '  V(WeakArrayList, detached_contexts, DetachedContexts)       '
         '               \\\n'
         '  V(FixedArray, course_values, CourseValues)                  '
         '               \\\n'
         '  V(FixedArray, course_objects, CourseObjects)                '
         '               \\\n'),
    ],
    'v8/src/codegen/compiler.cc': [
        ('        !isolate->requires_bytecode_for_code_coverage();\n',
         '        !isolate->requires_bytecode_for_code_coverage() &&\n'
         '        !isolate->course_state()->on;\n'),
        ('      !isolate->requires_bytecode_for_code_coverage();\n',
         '      !isolate->requires_bytecode_for_code_coverage() &&\n'
         '        !isolate->course_state()->on;\n'),
    ],
    'v8/src/codegen/external-reference.cc': [
        ('#include "src/codegen/external-reference.h"\n',
         '#include "src/codegen/external-reference.h"\n'
         '\n'
         '#include "src/debug/course.h"\n'),
        ('ExternalReference ExternalReference::address_of_log_or_trace_o'
         'sr() {\n',
         'ExternalReference ExternalReference::address_of_course_state(\n'
         '    Isolate* isolate) {\n'
         '  return ExternalReference(\n'
         '      reinterpret_cast<Address>(isolate->course_state()));\n'
         '}\n'
         '\n'
         'FUNCTION_REFERENCE(course_slow_function, Course::Slow)\n'
         '\n'
         'ExternalReference ExternalReference::address_of_log_or_trace_o'
         'sr() {\n'),
    ],
    'v8/src/codegen/external-reference.h': [
        ('  V(address_of_jslimit, "StackGuard::address_of_jslimit()")   '
         '                 \\\n',
         '  V(address_of_course_state, "course state")                  '
         '                 \\\n'
         '  V(address_of_jslimit, "StackGuard::address_of_jslimit()")   '
         '                 \\\n'),
        ('  V(address_of_builtin_subclassing_flag, "v8_flags.builtin_sub'
         'classing")       \\\n',
         '  V(course_slow_function, "course slow")                      '
         '                 \\\n'
         '  V(address_of_builtin_subclassing_flag, "v8_flags.builtin_sub'
         'classing")       \\\n'),
    ],
    'v8/src/maglev/maglev-graph-builder.cc': [
        ('ReduceResult MaglevGraphBuilder::VisitIntrinsicAsyncFunctionEn'
         'ter(\n',
         'ReduceResult MaglevGraphBuilder::VisitIntrinsicCourseMark(\n'
         '    interpreter::RegisterList args) {\n'
         '  ValueNode* a0;\n'
         '  GET_VALUE_OR_ABORT(a0, GetTaggedValue(args[0]));\n'
         '  SetAccumulator(BuildCallBuiltin<Builtin::kCourseMark>({a0}))'
         ';\n'
         '  return ReduceResult::Done();\n'
         '}\n'
         '\n'
         'ReduceResult MaglevGraphBuilder::VisitIntrinsicCourseEnter(\n'
         '    interpreter::RegisterList args) {\n'
         '  ValueNode* a0;\n'
         '  GET_VALUE_OR_ABORT(a0, GetTaggedValue(args[0]));\n'
         '  ValueNode* a1;\n'
         '  GET_VALUE_OR_ABORT(a1, GetTaggedValue(args[1]));\n'
         '  ValueNode* a2;\n'
         '  GET_VALUE_OR_ABORT(a2, GetTaggedValue(args[2]));\n'
         '  ValueNode* a3;\n'
         '  GET_VALUE_OR_ABORT(a3, GetTaggedValue(args[3]));\n'
         '  SetAccumulator(BuildCallBuiltin<Builtin::kCourseEnter>({a0, '
         'a1, a2, a3}));\n'
         '  return ReduceResult::Done();\n'
         '}\n'
         '\n'
         'ReduceResult MaglevGraphBuilder::VisitIntrinsicAsyncFunctionEn'
         'ter(\n'),
    ],
    'v8/src/debug/debug-evaluate.cc': [
        ('  V(AsyncFunctionEnter)               \\\n',
         '  V(CourseMark)                       \\\n'
         '  V(CourseEnter)                      \\\n'
         '  V(AsyncFunctionEnter)               \\\n'),
    ],
    'v8/src/debug/debug-interface.cc': [
        ('#include "src/debug/debug-coverage.h"\n',
         '#include "src/debug/course.h"\n'
         '#include "src/debug/debug-coverage.h"\n'),
        ('  return (IsSmi(value)) ? i::Smi::ToInt(value) : 0;\n',
         '  return (IsSmi(value)) ? i::Smi::ToInt(value) : 0;\n'
         '}\n'
         '\n'
         'void CourseTurn(Isolate* isolate, bool on) {\n'
         '  i::Course::Turn(reinterpret_cast<i::Isolate*>(isolate), on);'
         '\n'
         '}\n'
         '\n'
         'bool CourseOn(Isolate* isolate) {\n'
         '  return reinterpret_cast<i::Isolate*>(isolate)->course_state('
         ')->on;\n'
         '}\n'
         '\n'
         'uint32_t CourseAt(Isolate* isolate) {\n'
         '  return reinterpret_cast<i::Isolate*>(isolate)->course_state('
         ')->at;\n'
         '}\n'
         '\n'
         'uint32_t CourseSize(Isolate* isolate) {\n'
         '  return reinterpret_cast<i::Isolate*>(isolate)->course_state('
         ')->mask + 1;\n'
         '}\n'
         '\n'
         'void CourseFresh(Isolate* isolate) {\n'
         '  i::Course::Fresh(reinterpret_cast<i::Isolate*>(isolate));\n'
         '}\n'
         '\n'
         'void CourseNote(Isolate* isolate, const char* text, bool begin'
         ') {\n'
         '  i::Course::Note(reinterpret_cast<i::Isolate*>(isolate), text'
         ', begin);\n'
         '}\n'
         '\n'
         'int CourseStart(Local<StackFrame> frame) {\n'
         '  auto info = Utils::OpenDirectHandle(*frame);\n'
         '  i::Tagged<i::Object> shared = info->shared_or_script();\n'
         '  if (!i::IsSharedFunctionInfo(shared)) return -1;\n'
         '  return i::Cast<i::SharedFunctionInfo>(shared)->StartPosition'
         '();\n'
         '}\n'
         '\n'
         'std::string CourseOf(Isolate* isolate, uint32_t at,\n'
         '                     const std::vector<std::pair<int, int>>& f'
         'rames) {\n'
         '  return i::Course::Of(reinterpret_cast<i::Isolate*>(isolate),'
         ' at, frames);\n'),
    ],
    'v8/src/debug/debug-interface.h': [
        ('#include <span>\n',
         '#include <string>\n'
         '#include <utility>\n'
         '#include <vector>\n'
         '#include <span>\n'),
        ('namespace debug {\n',
         'namespace debug {\n'
         '\n'
         'V8_EXPORT_PRIVATE void CourseTurn(Isolate* isolate, bool on);\n'
         'V8_EXPORT_PRIVATE bool CourseOn(Isolate* isolate);\n'
         'V8_EXPORT_PRIVATE uint32_t CourseAt(Isolate* isolate);\n'
         'V8_EXPORT_PRIVATE uint32_t CourseSize(Isolate* isolate);\n'
         'V8_EXPORT_PRIVATE void CourseFresh(Isolate* isolate);\n'
         'V8_EXPORT_PRIVATE void CourseNote(Isolate* isolate, const char'
         '* text,\n'
         '                                  bool begin);\n'
         'V8_EXPORT_PRIVATE int CourseStart(Local<StackFrame> frame);\n'
         'V8_EXPORT_PRIVATE std::string CourseOf(\n'
         '    Isolate* isolate, uint32_t at,\n'
         '    const std::vector<std::pair<int, int>>& frames);\n'),
    ],
    'v8/src/builtins/builtins-definitions.h': [
        ('  TFS(AsyncFunctionReject, NeedsContext{true}, kAsyncFunctionO'
         'bject, kReason)  \\\n',
         '  TFS(CourseMark, NeedsContext{true}, kEvent) \\\n'
         '  TFS(CourseEnter, NeedsContext{true}, kEvent, kFirst, kSecond'
         ', kThird) \\\n'
         '  TFS(AsyncFunctionReject, NeedsContext{true}, kAsyncFunctionO'
         'bject, kReason)  \\\n'),
    ],
    'v8/src/builtins/builtins-internal-gen.cc': [
        ('#include "src/execution/frame-constants.h"\n',
         '#include "src/debug/course.h"\n'
         '#include "src/execution/frame-constants.h"\n'),
        ('TF_BUILTIN(CopyDataProperties, SetOrCopyDataPropertiesAssemble'
         'r) {\n',
         'class CourseAssembler : public CodeStubAssembler {\n'
         ' public:\n'
         '  explicit CourseAssembler(compiler::CodeAssemblerState* state'
         ')\n'
         '      : CodeStubAssembler(state) {}\n'
         '\n'
         '  TNode<RawPtrT> State() {\n'
         '    return ReinterpretCast<RawPtrT>(ExternalConstant(\n'
         '        ExternalReference::address_of_course_state(isolate()))'
         ');\n'
         '  }\n'
         '\n'
         '  TNode<Uint32T> Get(TNode<RawPtrT> state, int offset) {\n'
         '    return Load<Uint32T>(state, IntPtrConstant(offset));\n'
         '  }\n'
         '\n'
         '  void Set(TNode<RawPtrT> state, int offset, TNode<Word32T> va'
         'lue) {\n'
         '    StoreNoWriteBarrier(MachineRepresentation::kWord32, state,'
         '\n'
         '                        IntPtrConstant(offset), value);\n'
         '  }\n'
         '\n'
         '  void Slow() {\n'
         '    CallCFunction(\n'
         '        ExternalConstant(ExternalReference::course_slow_functi'
         'on()), {},\n'
         '        std::make_pair(MachineType::Pointer(),\n'
         '                       ExternalConstant(\n'
         '                           ExternalReference::isolate_address('
         '))));\n'
         '  }\n'
         '\n'
         '  TNode<IntPtrT> Next(TNode<RawPtrT> state, TNode<HeapNumber> '
         'event,\n'
         '                      Label* none) {\n'
         '    Label counting(this, Label::kDeferred), writing(this);\n'
         '    Branch(Word32Equal(Get(state, offsetof(CourseState, level)'
         '),\n'
         '                       Int32Constant(0)),\n'
         '           &counting, &writing);\n'
         '    BIND(&counting);\n'
         '    {\n'
         '      TNode<Word32T> next = Int32Add(\n'
         '          Signed(Get(state, offsetof(CourseState, skipped))), '
         'Int32Constant(1));\n'
         '      Set(state, offsetof(CourseState, skipped), next);\n'
         '      GotoIf(Word32NotEqual(\n'
         '                 Word32And(next, Get(state, offsetof(CourseSta'
         'te, mask))),\n'
         '                 Int32Constant(0)),\n'
         '             none);\n'
         '      Slow();\n'
         '      Goto(none);\n'
         '    }\n'
         '    BIND(&writing);\n'
         '    TNode<Uint32T> at = Get(state, offsetof(CourseState, at));'
         '\n'
         '    TNode<IntPtrT> place = Signed(ChangeUint32ToWord(\n'
         '        Word32And(at, Get(state, offsetof(CourseState, mask)))'
         '));\n'
         '    TNode<RawPtrT> ring =\n'
         '        Load<RawPtrT>(state, IntPtrConstant(offsetof(CourseSta'
         'te, ring)));\n'
         '    TNode<IntPtrT> offset = WordShl(place, IntPtrConstant(4));'
         '\n'
         '    StoreNoWriteBarrier(MachineRepresentation::kFloat64, ring,'
         ' offset,\n'
         '                        LoadHeapNumberValue(event));\n'
         '    return place;\n'
         '  }\n'
         '\n'
         '  void Word(TNode<RawPtrT> state, TNode<IntPtrT> place, int wh'
         'ich,\n'
         '            TNode<Word32T> value) {\n'
         '    TNode<RawPtrT> ring =\n'
         '        Load<RawPtrT>(state, IntPtrConstant(offsetof(CourseSta'
         'te, ring)));\n'
         '    StoreNoWriteBarrier(\n'
         '        MachineRepresentation::kWord32, ring,\n'
         '        IntPtrAdd(WordShl(place, IntPtrConstant(4)), IntPtrCon'
         'stant(4 * which)),\n'
         '        value);\n'
         '  }\n'
         '\n'
         '  void Done(TNode<RawPtrT> state) {\n'
         '    Label turn(this, Label::kDeferred), end(this);\n'
         '    TNode<Word32T> next =\n'
         '        Int32Add(Signed(Get(state, offsetof(CourseState, at)))'
         ', Int32Constant(1));\n'
         '    Set(state, offsetof(CourseState, at), next);\n'
         '    Branch(Word32Equal(\n'
         '               Word32And(next, Get(state, offsetof(CourseState'
         ', mask))),\n'
         '               Int32Constant(0)),\n'
         '           &turn, &end);\n'
         '    BIND(&turn);\n'
         '    Slow();\n'
         '    Goto(&end);\n'
         '    BIND(&end);\n'
         '  }\n'
         '\n'
         '  void Weigh(TNode<RawPtrT> state, TNode<Uint32T> length, Labe'
         'l* fits,\n'
         '             Label* tall) {\n'
         '    Label heavy(this, Label::kDeferred), full(this, Label::kDe'
         'ferred),\n'
         '        room(this);\n'
         '    Branch(Uint32GreaterThan(length, Uint32Constant(Course::kS'
         'omeText)), &heavy,\n'
         '           fits);\n'
         '    BIND(&heavy);\n'
         '    GotoIf(Uint32GreaterThan(length, Uint32Constant(Course::kL'
         'ongText)), tall);\n'
         '    TNode<Word32T> sum = Int32Add(\n'
         '        Signed(Get(state, offsetof(CourseState, text))), Signe'
         'd(length));\n'
         '    Set(state, offsetof(CourseState, text), sum);\n'
         '    Branch(Uint32GreaterThan(UncheckedCast<Uint32T>(sum), Uint'
         '32Constant(Course::kTextLimit)),\n'
         '           &full, &room);\n'
         '    BIND(&full);\n'
         '    Slow();\n'
         '    Goto(&room);\n'
         '    BIND(&room);\n'
         '    Goto(fits);\n'
         '  }\n'
         '\n'
         '  TNode<Object> Inner(TNode<RawPtrT> state, TNode<Object> valu'
         'e) {\n'
         '    TVARIABLE(Object, one, value);\n'
         '    Label put(this, &one), heap(this);\n'
         '    Branch(TaggedIsSmi(value), &put, &heap);\n'
         '    BIND(&heap);\n'
         '    {\n'
         '      TNode<Map> its = LoadMap(CAST(value));\n'
         '      Label number(this), other(this), text(this), tall(this),'
         ' shape(this);\n'
         '      Branch(IsHeapNumberMap(its), &number, &other);\n'
         '      BIND(&number);\n'
         '      one = AllocateHeapNumberWithValue(LoadHeapNumberValue(CA'
         'ST(value)));\n'
         '      Goto(&put);\n'
         '      BIND(&other);\n'
         '      TNode<Uint16T> type = LoadMapInstanceType(its);\n'
         '      GotoIf(IsStringInstanceType(type), &text);\n'
         '      Branch(IsJSReceiverInstanceType(type), &shape, &put);\n'
         '      BIND(&text);\n'
         '      Weigh(state, LoadStringLengthAsWord32(CAST(value)), &put'
         ', &tall);\n'
         '      BIND(&tall);\n'
         '      one = its;\n'
         '      Goto(&put);\n'
         '      BIND(&shape);\n'
         '      one = its;\n'
         '      GotoIfNot(IsJSFunctionInstanceType(type), &put);\n'
         '      one = LoadJSFunctionSharedFunctionInfo(CAST(value));\n'
         '      Goto(&put);\n'
         '    }\n'
         '    BIND(&put);\n'
         '    return one.value();\n'
         '  }\n'
         '\n'
         '  TNode<IntPtrT> Block(TNode<RawPtrT> state, TNode<FixedArray>'
         ' copies,\n'
         '                       TNode<Map> map, TVariable<Object>* resu'
         'lt) {\n'
         '    TNode<Uint32T> at = Get(state, offsetof(CourseState, copie'
         's));\n'
         '    Set(state, offsetof(CourseState, copies),\n'
         '        Int32Add(Signed(at), Int32Constant(1)));\n'
         '    TNode<IntPtrT> index = WordShl(\n'
         '        Signed(ChangeUint32ToWord(Word32And(\n'
         '            at, Uint32Constant((1 << Course::kCopyBits) - 1)))'
         '),\n'
         '        IntPtrConstant(3));\n'
         '    StoreFixedArrayElement(copies, index, map, UPDATE_WRITE_BA'
         'RRIER, 0,\n'
         '                           CheckBounds::kDebugOnly);\n'
         '    *result = SmiFromInt32(Signed(Word32And(at, Int32Constant('
         '0x3fffffff))));\n'
         '    return index;\n'
         '  }\n'
         '\n'
         '  TNode<Uint32T> Keep(TNode<RawPtrT> state, TNode<IntPtrT> slo'
         't, int which,\n'
         '                      TNode<Object> value) {\n'
         '    TVARIABLE(Object, result, value);\n'
         '    TVARIABLE(Uint32T, tag, Uint32Constant(0));\n'
         '    Label done(this, {&result, &tag}), list(this), heap(this),'
         ' receiver(this),\n'
         '        text(this), tall(this), function(this);\n'
         '    GotoIf(TaggedIsSmi(value), &done);\n'
         '    TNode<Map> map = LoadMap(CAST(value));\n'
         '    TNode<Uint16T> type = LoadMapInstanceType(map);\n'
         '    GotoIf(IsStringInstanceType(type), &text);\n'
         '    Branch(IsJSReceiverInstanceType(type), &receiver, &done);\n'
         '    BIND(&text);\n'
         '    Weigh(state, LoadStringLengthAsWord32(CAST(value)), &done,'
         ' &tall);\n'
         '    BIND(&tall);\n'
         '    result = SmiFromUint32(LoadStringLengthAsWord32(CAST(value'
         ')));\n'
         '    tag = Uint32Constant(3);\n'
         '    Goto(&done);\n'
         '    BIND(&receiver);\n'
         '    TNode<FixedArray> copies =\n'
         '        CAST(compiler::CodeAssembler::LoadRoot(RootIndex::kCou'
         'rseObjects));\n'
         '    GotoIf(InstanceTypeEqual(type, JS_ARRAY_TYPE), &list);\n'
         '    GotoIf(IsJSFunctionInstanceType(type), &function);\n'
         '    result = map;\n'
         '    GotoIfNot(InstanceTypeEqual(type, JS_OBJECT_TYPE), &done);'
         '\n'
         '    GotoIf(IsDictionaryMap(map), &done);\n'
         '    {\n'
         '      TNode<JSObject> object = CAST(value);\n'
         '      tag = Uint32Constant(1);\n'
         '      TNode<IntPtrT> index = Block(state, copies, map, &result'
         ');\n'
         '      TNode<IntPtrT> first = LoadMapInobjectPropertiesStartInW'
         'ords(map);\n'
         '      TNode<IntPtrT> end = LoadMapInstanceSizeInWords(map);\n'
         '      for (int k = 0; k < Course::kCopyFields; ++k) {\n'
         '        TNode<IntPtrT> field = IntPtrAdd(first, IntPtrConstant'
         '(k));\n'
         '        GotoIfNot(IntPtrLessThan(field, end), &done);\n'
         '        StoreFixedArrayElement(\n'
         '            copies, IntPtrAdd(index, IntPtrConstant(1 + k)),\n'
         '            Inner(state, LoadObjectField(object, TimesTaggedSi'
         'ze(field))),\n'
         '            UPDATE_WRITE_BARRIER, 0, CheckBounds::kDebugOnly);'
         '\n'
         '      }\n'
         '      Goto(&done);\n'
         '    }\n'
         '    BIND(&function);\n'
         '    result = LoadJSFunctionSharedFunctionInfo(CAST(value));\n'
         '    Goto(&done);\n'
         '    BIND(&list);\n'
         '    {\n'
         '      TNode<JSArray> array = CAST(value);\n'
         '      tag = Uint32Constant(1);\n'
         '      TNode<IntPtrT> index = Block(state, copies, map, &result'
         ');\n'
         '      StoreFixedArrayElement(\n'
         '          copies, IntPtrAdd(index, IntPtrConstant(Course::kCop'
         'ySlots - 1)),\n'
         '          LoadJSArrayLength(array), UPDATE_WRITE_BARRIER, 0,\n'
         '          CheckBounds::kDebugOnly);\n'
         '      TNode<Int32T> kind = LoadMapElementsKind(map);\n'
         '      TNode<FixedArrayBase> elements = LoadElements(array);\n'
         '      Label plain(this);\n'
         '      TNode<BoolT> fast = Int32LessThanOrEqual(\n'
         '          kind, Int32Constant(LAST_FAST_ELEMENTS_KIND));\n'
         '      for (int k = 0; k < Course::kCopyFields; ++k) {\n'
         '        StoreFixedArrayElement(copies, IntPtrAdd(index, IntPtr'
         'Constant(1 + k)),\n'
         '                               TheHoleConstant(), SKIP_WRITE_B'
         'ARRIER, 0,\n'
         '                               CheckBounds::kDebugOnly);\n'
         '      }\n'
         '      GotoIfNot(fast, &done);\n'
         '      GotoIfNot(TaggedIsSmi(LoadJSArrayLength(array)), &done);'
         '\n'
         '      TNode<IntPtrT> length =\n'
         '          SmiUntag(CAST(LoadJSArrayLength(array)));\n'
         '      for (int k = 0; k < Course::kCopyFields; ++k) {\n'
         '        GotoIfNot(IntPtrLessThan(IntPtrConstant(k), length), &'
         'done);\n'
         '        Label hole(this), next(this);\n'
         '        TNode<Object> element = LoadFixedArrayBaseElementAsTag'
         'ged(\n'
         '            elements, IntPtrConstant(k), kind, &done, &hole);\n'
         '        StoreFixedArrayElement(copies,\n'
         '                               IntPtrAdd(index, IntPtrConstant'
         '(1 + k)),\n'
         '                               Inner(state, element), UPDATE_W'
         'RITE_BARRIER, 0,\n'
         '                               CheckBounds::kDebugOnly);\n'
         '        Goto(&next);\n'
         '        BIND(&hole);\n'
         '        Goto(&next);\n'
         '        BIND(&next);\n'
         '      }\n'
         '      Goto(&done);\n'
         '    }\n'
         '    BIND(&done);\n'
         '    TNode<FixedArray> values =\n'
         '        CAST(compiler::CodeAssembler::LoadRoot(RootIndex::kCou'
         'rseValues));\n'
         '    StoreFixedArrayElement(\n'
         '        values,\n'
         '        IntPtrAdd(slot, IntPtrConstant(which)),\n'
         '        result.value(), UPDATE_WRITE_BARRIER, 0, CheckBounds::'
         'kDebugOnly);\n'
         '    return UncheckedCast<Uint32T>(\n'
         '        Word32Shl(tag.value(), Uint32Constant(2 * which)));\n'
         '  }\n'
         '};\n'
         '\n'
         'TF_BUILTIN(CourseMark, CourseAssembler) {\n'
         '  TNode<RawPtrT> state = State();\n'
         '  Label none(this);\n'
         '  Next(state, Parameter<HeapNumber>(Descriptor::kEvent), &none'
         ');\n'
         '  Done(state);\n'
         '  Goto(&none);\n'
         '  BIND(&none);\n'
         '  Return(UndefinedConstant());\n'
         '}\n'
         '\n'
         'TF_BUILTIN(CourseEnter, CourseAssembler) {\n'
         '  TNode<RawPtrT> state = State();\n'
         '  Label none(this), names(this), end(this);\n'
         '  TNode<IntPtrT> place =\n'
         '      Next(state, Parameter<HeapNumber>(Descriptor::kEvent), &'
         'none);\n'
         '  GotoIf(Word32Equal(Get(state, offsetof(CourseState, level)),'
         ' Int32Constant(1)),\n'
         '         &names);\n'
         '  TNode<Uint32T> number = Get(state, offsetof(CourseState, val'
         'ues));\n'
         '  Set(state, offsetof(CourseState, values),\n'
         '      Int32Add(Signed(number), Int32Constant(1)));\n'
         '  Word(state, place, 2, number);\n'
         '  TNode<IntPtrT> slot = IntPtrMul(\n'
         '      Signed(ChangeUint32ToWord(Word32And(\n'
         '          number, Uint32Constant((1 << Course::kValueBits) - 1'
         ')))),\n'
         '      IntPtrConstant(Course::kValues));\n'
         '  TNode<Uint32T> first = Keep(state, slot, 0, Parameter<Object'
         '>(Descriptor::kFirst));\n'
         '  TNode<Uint32T> second = Keep(state, slot, 1, Parameter<Objec'
         't>(Descriptor::kSecond));\n'
         '  TNode<Uint32T> third = Keep(state, slot, 2, Parameter<Object'
         '>(Descriptor::kThird));\n'
         '  Word(state, place, 3, Word32Or(first, Word32Or(second, third'
         ')));\n'
         '  Goto(&end);\n'
         '  BIND(&names);\n'
         '  Word(state, place, 3, Int32Constant(-1));\n'
         '  Goto(&end);\n'
         '  BIND(&end);\n'
         '  Done(state);\n'
         '  Goto(&none);\n'
         '  BIND(&none);\n'
         '  Return(UndefinedConstant());\n'
         '}\n'
         '\n'
         'TF_BUILTIN(CopyDataProperties, SetOrCopyDataPropertiesAssemble'
         'r) {\n'),
    ],
    'v8/src/parsing/parse-info.cc': [
        ('  set_allow_natives_syntax(v8_flags.allow_natives_syntax);\n',
         '  set_recorded(isolate->course_state()->on);\n'
         '  set_allow_natives_syntax(v8_flags.allow_natives_syntax);\n'),
        ('  set_block_coverage_enabled(block_coverage_enabled() && is_us'
         'er_javascript);\n',
         '  set_block_coverage_enabled(block_coverage_enabled() && is_us'
         'er_javascript);\n'
         '  set_recorded(recorded() && is_user_javascript);\n'),
        ('  if (is_toplevel() && script->compilation_kind() ==\n',
         '  set_recorded(recorded() && script->IsUserJavaScript());\n'
         '  if (is_toplevel() && script->compilation_kind() ==\n'),
    ],
    'v8/src/parsing/parse-info.h': [
        ('  V(class_scope_has_private_brand, bool, 1, _)                '
         '  \\\n',
         '  V(recorded, bool, 1, _)                                     '
         '  \\\n'
         '  V(class_scope_has_private_brand, bool, 1, _)                '
         '  \\\n'),
    ],
    'v8/src/snapshot/code-serializer.cc': [
        ('  TRACE_EVENT_CALL_STATS_SCOPED(isolate, "v8", "V8.SerializeCo'
         'de");\n',
         '  if (isolate->course_state()->ever) return nullptr;\n'
         '  TRACE_EVENT_CALL_STATS_SCOPED(isolate, "v8", "V8.SerializeCo'
         'de");\n'),
    ],
    'v8/src/inspector/v8-debugger-agent-impl.cc': [
        ('  m_debugger->setAsyncCallStackDepth(this, 0);\n',
         '  m_debugger->setAsyncCallStackDepth(this, 0);\n'
         '  m_debugger->setCourse(this, false);\n'
         '  m_state->remove("courseRecording");\n'),
        ('  m_debugger->setAsyncCallStackDepth(this, asyncCallStackDepth'
         ');\n',
         '  m_debugger->setAsyncCallStackDepth(this, asyncCallStackDepth'
         ');\n'
         '  if (m_state->booleanProperty("courseRecording", false)) {\n'
         '    m_debugger->setCourse(this, true);\n'
         '  }\n'),
        ('Response V8DebuggerAgentImpl::setAsyncCallStackDepth(int depth'
         ') {\n',
         'Response V8DebuggerAgentImpl::setCourseRecording(bool on) {\n'
         '  if (!enabled()) return Response::ServerError(kDebuggerNotEna'
         'bled);\n'
         '  m_state->setBoolean("courseRecording", on);\n'
         '  m_debugger->setCourse(this, on);\n'
         '  return Response::Success();\n'
         '}\n'
         '\n'
         'Response V8DebuggerAgentImpl::setAsyncCallStackDepth(int depth'
         ') {\n'),
    ],
    'v8/src/inspector/v8-debugger-agent-impl.h': [
        ('  Response setBlackboxPatterns(\n',
         '  Response setCourseRecording(bool enabled) override;\n'
         '  Response setBlackboxPatterns(\n'),
    ],
    'v8/src/inspector/v8-debugger.cc': [
        ('void V8Debugger::setAsyncCallStackDepth(V8DebuggerAgentImpl* a'
         'gent, int depth) {\n',
         'void V8Debugger::setCourse(V8DebuggerAgentImpl* agent, bool on'
         ') {\n'
         '  if (on) {\n'
         '    m_coursed.insert(agent);\n'
         '  } else {\n'
         '    m_coursed.erase(agent);\n'
         '  }\n'
         '  v8::debug::CourseTurn(m_isolate, !m_coursed.empty());\n'
         '  if (m_coursed.empty()) {\n'
         '    m_untold.clear();\n'
         '  }\n'
         '  m_keptAt = v8::debug::CourseAt(m_isolate);\n'
         '}\n'
         '\n'
         'void V8Debugger::untold(const std::shared_ptr<AsyncStackTrace>'
         '& stack) {\n'
         '  m_untold.push_back(stack);\n'
         '  keepCourses();\n'
         '}\n'
         '\n'
         'void V8Debugger::told(size_t size) {\n'
         '  constexpr size_t kLimit = 24 << 20;\n'
         '  m_toldSize += size;\n'
         '  if (m_toldSize <= kLimit) return;\n'
         '  size_t left = 0;\n'
         '  for (const auto& stack : m_allAsyncStacks) left += stack->si'
         'ze();\n'
         '  for (const auto& stack : m_allAsyncStacks) {\n'
         '    if (left <= kLimit / 2) break;\n'
         '    left -= stack->size();\n'
         '    stack->forget();\n'
         '  }\n'
         '  m_toldSize = left;\n'
         '}\n'
         '\n'
         'void V8Debugger::keepCourses() {\n'
         '  const uint32_t at = v8::debug::CourseAt(m_isolate);\n'
         '  const uint32_t size = v8::debug::CourseSize(m_isolate);\n'
         '  if (at - m_keptAt < size / 4) return;\n'
         '  const double now =\n'
         '      v8::base::TimeTicks::Now().since_origin().InMilliseconds'
         'F();\n'
         '  const double until =\n'
         '      now + std::max(0.3, std::min(20.0, (now - m_keptTime) * '
         '0.03));\n'
         '  m_keptAt = at;\n'
         '  m_keptTime = now;\n'
         '  std::deque<std::weak_ptr<AsyncStackTrace>> waiting;\n'
         '  waiting.swap(m_untold);\n'
         '  const auto late = [&]() {\n'
         '    return v8::base::TimeTicks::Now().since_origin().InMillise'
         'condsF() > until;\n'
         '  };\n'
         '  for (const auto& weak : waiting) {\n'
         '    std::shared_ptr<AsyncStackTrace> stack = weak.lock();\n'
         '    if (!stack || stack->isTold() || at - stack->at() >= size)'
         ' continue;\n'
         '    if (!stack->isDone() && !late()) {\n'
         '      stack->tell(this);\n'
         '      continue;\n'
         '    }\n'
         '    m_untold.push_back(stack);\n'
         '  }\n'
         '  waiting.swap(m_untold);\n'
         '  m_untold.clear();\n'
         '  for (const auto& weak : waiting) {\n'
         '    std::shared_ptr<AsyncStackTrace> stack = weak.lock();\n'
         '    if (!stack) continue;\n'
         '    if (stack->isUsed() && !late()) {\n'
         '      stack->tell(this);\n'
         '      continue;\n'
         '    }\n'
         '    if (at - stack->at() < size / 2) m_untold.push_back(stack)'
         ';\n'
         '  }\n'
         '}\n'
         '\n'
         'void V8Debugger::setAsyncCallStackDepth(V8DebuggerAgentImpl* a'
         'gent, int depth) {\n'),
        ('  m_asyncTaskStacks.erase(task);\n',
         '  if (!m_coursed.empty()) {\n'
         '    auto it = m_asyncTaskStacks.find(task);\n'
         '    if (it != m_asyncTaskStacks.end()) {\n'
         '      if (auto stack = it->second.lock()) stack->setDone();\n'
         '    }\n'
         '  }\n'
         '  m_asyncTaskStacks.erase(task);\n'),
        ('  m_currentTasks.push_back(task);\n',
         '  if (!m_coursed.empty()) v8::debug::CourseFresh(m_isolate);\n'
         '  m_currentTasks.push_back(task);\n'),
        ('  int scriptId = v8Frame->GetScriptId();\n',
         '  const int start =\n'
         '      m_coursed.empty() ? -1 : v8::debug::CourseStart(v8Frame)'
         ';\n'
         '  int scriptId = v8Frame->GetScriptId();\n'),
        ('      return stackFrame;\n',
         '      if (start >= 0) stackFrame->setStart(start);\n'
         '      return stackFrame;\n'),
        ('  m_cachedStackFrames.emplace(key, stackFrame);\n',
         '  stackFrame->setStart(start);\n'
         '  m_cachedStackFrames.emplace(key, stackFrame);\n'),
    ],
    'v8/src/inspector/v8-debugger.h': [
        ('  void setAsyncCallStackDepth(V8DebuggerAgentImpl*, int);\n',
         '  void setAsyncCallStackDepth(V8DebuggerAgentImpl*, int);\n'
         '  void setCourse(V8DebuggerAgentImpl*, bool);\n'
         '  void untold(const std::shared_ptr<AsyncStackTrace>&);\n'
         '  void told(size_t);\n'),
        ('  void asyncTaskScheduledForStack(const StringView& taskName, '
         'void* task,\n',
         '  void keepCourses();\n'
         '  void asyncTaskScheduledForStack(const StringView& taskName, '
         'void* task,\n'),
        ('  std::unordered_map<V8RuntimeAgentImpl*, int> m_maxCallStackS'
         'izeToCaptureMap;\n',
         '  std::unordered_set<V8DebuggerAgentImpl*> m_coursed;\n'
         '  std::deque<std::weak_ptr<AsyncStackTrace>> m_untold;\n'
         '  uint32_t m_keptAt = 0;\n'
         '  double m_keptTime = 0;\n'
         '  size_t m_toldSize = 0;\n'
         '  std::unordered_map<V8RuntimeAgentImpl*, int> m_maxCallStackS'
         'izeToCaptureMap;\n'),
    ],
    'v8/src/inspector/v8-inspector-impl.cc': [
        ('void V8InspectorImpl::allAsyncTasksCanceled() {\n',
         'bool V8InspectorImpl::courseRecorded() {\n'
         '  return v8::debug::CourseOn(m_isolate);\n'
         '}\n'
         '\n'
         'void V8InspectorImpl::courseNote(const char* text, bool begin)'
         ' {\n'
         '  v8::debug::CourseNote(m_isolate, text, begin);\n'
         '}\n'
         '\n'
         'void V8InspectorImpl::allAsyncTasksCanceled() {\n'),
    ],
    'v8/src/inspector/v8-inspector-impl.h': [
        ('  void allAsyncTasksCanceled() override;\n',
         '  void allAsyncTasksCanceled() override;\n'
         '  bool courseRecorded() override;\n'
         '  void courseNote(const char* text, bool begin) override;\n'),
    ],
    'v8/src/inspector/v8-stack-trace-impl.cc': [
        ('#include <vector>\n',
         '#include <string>\n'
         '#include <vector>\n'),
        ('#include "src/debug/debug-interface.h"\n',
         '#include "src/base/platform/time.h"\n'
         '#include "src/debug/debug-interface.h"\n'),
        ('std::unique_ptr<protocol::Runtime::StackTrace> buildInspectorO'
         'bjectCommon(\n',
         'V8Debugger* currentDebugger() {\n'
         '  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();\n'
         '  if (!isolate || !v8::debug::CourseOn(isolate)) return nullpt'
         'r;\n'
         '  auto* inspector =\n'
         '      static_cast<V8InspectorImpl*>(v8::debug::GetInspector(is'
         'olate));\n'
         '  return inspector ? inspector->debugger() : nullptr;\n'
         '}\n'
         '\n'
         'double courseTime() {\n'
         '  return v8::base::TimeTicks::Now().since_origin().InMilliseco'
         'ndsF();\n'
         '}\n'
         '\n'
         'std::string courseOf(V8Debugger* debugger, uint32_t at, double'
         ' time,\n'
         '                     const std::vector<std::shared_ptr<StackFr'
         'ame>>& frames,\n'
         '                     size_t self = 0) {\n'
         '  if (!debugger || !time) return {};\n'
         '  std::vector<std::pair<int, int>> places;\n'
         '  for (const auto& frame : frames) {\n'
         '    places.emplace_back(frame->scriptId(), frame->start());\n'
         '  }\n'
         '  const std::string told =\n'
         '      v8::debug::CourseOf(debugger->isolate(), at, places);\n'
         '  return "{\\"time\\":" + std::to_string(time) +\n'
         '         (self ? ",\\"self\\":" + std::to_string(self) : std::st'
         'ring()) +\n'
         '         (told.empty() ? std::string() : ",\\"way\\":" + told) +'
         ' "}";\n'
         '}\n'
         '\n'
         'std::unique_ptr<protocol::Runtime::StackTrace> buildInspectorO'
         'bjectCommon(\n'),
        ('    const V8StackTraceId& externalParent, int maxAsyncDepth) {'
         '\n'
         '  if (asyncParent && frames.empty() &&\n',
         '    const V8StackTraceId& externalParent, int maxAsyncDepth,\n'
         '    const std::string& course = std::string()) {\n'
         '  if (asyncParent && course.empty() && frames.empty() &&\n'),
        ('  if (asyncParent) {\n',
         '  if (!course.empty()) {\n'
         '    stackTrace->setCourse(String16::fromUTF8(course.data(), co'
         'urse.size()));\n'
         '  }\n'
         '  if (asyncParent) {\n'),
        ('  return V8StackTraceImpl::create(debugger, v8StackTrace, maxS'
         'tackSize);\n',
         '  std::unique_ptr<V8StackTraceImpl> stack =\n'
         '      V8StackTraceImpl::create(debugger, v8StackTrace, maxStac'
         'kSize);\n'
         '  if (stack && v8::debug::CourseOn(isolate)) {\n'
         '    stack->m_at = v8::debug::CourseAt(isolate);\n'
         '    stack->m_time = courseTime();\n'
         '  }\n'
         '  return stack;\n'),
        ('  return buildInspectorObjectImpl(nullptr,\n'
         '                                  std::min(maxAsyncDepth, m_ma'
         'xAsyncDepth));\n',
         '  return buildInspectorObjectCommon(\n'
         '      nullptr, m_frames, String16(), m_asyncParent.lock(), m_e'
         'xternalParent,\n'
         '      std::min(maxAsyncDepth, m_maxAsyncDepth),\n'
         '      courseOf(currentDebugger(), m_at, m_time, m_frames));\n'),
        ('  std::vector<std::shared_ptr<StackFrame>> frames;\n'
         '  std::shared_ptr<AsyncStackTrace> asyncParent;\n',
         '  std::vector<std::shared_ptr<StackFrame>> frames;\n'
         '  std::vector<std::shared_ptr<StackFrame>> self;\n'
         '  std::shared_ptr<AsyncStackTrace> asyncParent;\n'),
        ('      frames.erase(frames.begin(), frames.begin() + to_skip);\n',
         '      if (v8::debug::CourseOn(isolate)) {\n'
         '        self.assign(frames.begin(), frames.begin() + to_skip);'
         '\n'
         '      }\n'
         '      frames.erase(frames.begin(), frames.begin() + to_skip);\n'),
        ('      (asyncParent->m_description == description || descriptio'
         'n.isEmpty())) {\n',
         '      (asyncParent->m_description == description || descriptio'
         'n.isEmpty()) &&\n'
         '      (self.empty() || asyncParent->m_deep >= 32)) {\n'
         '    asyncParent->setUsed();\n'),
        ('  return std::shared_ptr<AsyncStackTrace>(new AsyncStackTrace('
         '\n'
         '      description, std::move(frames), asyncParent, externalPar'
         'ent));\n',
         '  if (asyncParent) asyncParent->setUsed();\n'
         '  std::shared_ptr<AsyncStackTrace> stack(new AsyncStackTrace(\n'
         '      description, std::move(frames), asyncParent, externalPar'
         'ent));\n'
         '  if (v8::debug::CourseOn(isolate)) {\n'
         '    stack->m_at = v8::debug::CourseAt(isolate);\n'
         '    stack->m_time = courseTime();\n'
         '    stack->m_self = std::move(self);\n'
         '    if (asyncParent) stack->m_deep = asyncParent->m_deep + 1;\n'
         '    debugger->untold(stack);\n'
         '  }\n'
         '  return stack;\n'),
        ('                                      int maxAsyncDepth) const'
         ' {\n'
         '  return buildInspectorObjectCommon(debugger, m_frames, m_desc'
         'ription,\n'
         '                                    m_asyncParent.lock(), m_ex'
         'ternalParent,\n'
         '                                    maxAsyncDepth);\n',
         '                                      int maxAsyncDepth,\n'
         '                                      const std::string& befor'
         'e) const {\n'
         '  if (!isTold()) const_cast<AsyncStackTrace*>(this)->tell(curr'
         'entDebugger());\n'
         '  std::shared_ptr<AsyncStackTrace> parent = m_asyncParent.lock'
         '();\n'
         '  if (parent && m_frames.empty() && !m_course.empty() &&\n'
         '      m_description == parent->description()) {\n'
         '    return parent->buildInspectorObject(\n'
         '        debugger, maxAsyncDepth,\n'
         '        before.empty() ? m_course : before + "," + m_course);\n'
         '  }\n'
         '  std::string course = m_course;\n'
         '  if (!course.empty() && !before.empty()) {\n'
         "    course.back() = ',';\n"
         '    course += "\\"before\\":[" + before + "]}";\n'
         '  }\n'
         '  return buildInspectorObjectCommon(debugger, m_frames, m_desc'
         'ription,\n'
         '                                    parent, m_externalParent, '
         'maxAsyncDepth,\n'
         '                                    course);\n'),
        ('const String16& AsyncStackTrace::description() const { return '
         'm_description; }\n',
         'void AsyncStackTrace::tell(V8Debugger* debugger) {\n'
         '  if (!debugger || isTold()) return;\n'
         '  m_told = true;\n'
         '  std::vector<std::shared_ptr<StackFrame>> all = m_self;\n'
         '  all.insert(all.end(), m_frames.begin(), m_frames.end());\n'
         '  m_course = courseOf(debugger, m_at, m_time, all, m_self.size'
         '());\n'
         '  m_course.shrink_to_fit();\n'
         '  debugger->told(m_course.capacity());\n'
         '}\n'
         '\n'
         'const String16& AsyncStackTrace::description() const { return '
         'm_description; }\n'),
        ('bool AsyncStackTrace::isEmpty() const { return m_frames.empty('
         '); }\n',
         'bool AsyncStackTrace::isEmpty() const {\n'
         '  return m_frames.empty() && m_self.empty();\n'
         '}\n'),
    ],
    'v8/src/inspector/v8-stack-trace-impl.h': [
        ('\n'
         ' private:\n'
         '  String16 m_functionName;\n',
         '  int start() const { return m_start; }\n'
         '  void setStart(int start) { m_start = start; }\n'
         '\n'
         ' private:\n'
         '  int m_start = -1;\n'
         '  String16 m_functionName;\n'),
        ('  int m_maxAsyncDepth;\n',
         '  uint32_t m_at = 0;\n'
         '  double m_time = 0;\n'
         '  int m_maxAsyncDepth;\n'),
        ('  std::unique_ptr<protocol::Runtime::StackTrace> buildInspecto'
         'rObject(\n'
         '      V8Debugger* debugger, int maxAsyncDepth) const;\n',
         '  std::unique_ptr<protocol::Runtime::StackTrace> buildInspecto'
         'rObject(\n'
         '      V8Debugger* debugger, int maxAsyncDepth,\n'
         '      const std::string& before = std::string()) const;\n'),
        (' private:\n'
         '  AsyncStackTrace(const String16& description,\n',
         ' public:\n'
         '  void tell(V8Debugger* debugger);\n'
         '  void setDone() { m_done = true; }\n'
         '  void setUsed() { m_used = true; }\n'
         '  bool isDone() const { return m_done; }\n'
         '  bool isUsed() const { return m_used; }\n'
         '  bool isTold() const { return m_told || !m_time; }\n'
         '  uint32_t at() const { return m_at; }\n'
         '  size_t size() const { return m_course.capacity(); }\n'
         '  void forget() { std::string().swap(m_course); }\n'
         '\n'
         ' private:\n'
         '  uint32_t m_at = 0;\n'
         '  double m_time = 0;\n'
         '  bool m_told = false;\n'
         '  bool m_done = false;\n'
         '  bool m_used = false;\n'
         '  int m_deep = 0;\n'
         '  std::vector<std::shared_ptr<StackFrame>> m_self;\n'
         '  std::string m_course;\n'
         '\n'
         '  AsyncStackTrace(const String16& description,\n'),
    ],
    'v8/src/heap/heap.cc': [
        ('void Heap::SetDetachedContexts(Tagged<WeakArrayList> detached_'
         'contexts) {\n',
         'void Heap::SetCourseValues(Tagged<FixedArray> values) {\n'
         '  set_course_values(values);\n'
         '}\n'
         '\n'
         'void Heap::SetCourseObjects(Tagged<FixedArray> objects) {\n'
         '  set_course_objects(objects);\n'
         '}\n'
         '\n'
         'void Heap::SetDetachedContexts(Tagged<WeakArrayList> detached_'
         'contexts) {\n'),
    ],
    'v8/src/heap/heap.h': [
        ('  void SetDetachedContexts(Tagged<WeakArrayList> detached_cont'
         'exts);\n',
         '  void SetDetachedContexts(Tagged<WeakArrayList> detached_cont'
         'exts);\n'
         '  void SetCourseValues(Tagged<FixedArray> values);\n'
         '  void SetCourseObjects(Tagged<FixedArray> objects);\n'),
    ],
    'v8/src/heap/setup-heap-internal.cc': [
        ('  set_detached_contexts(roots.empty_weak_array_list());\n',
         '  set_detached_contexts(roots.empty_weak_array_list());\n'
         '  set_course_values(roots.empty_fixed_array());\n'
         '  set_course_objects(roots.empty_fixed_array());\n'),
    ],
    'v8/src/baseline/baseline-compiler.cc': [
        ('void BaselineCompiler::VisitIntrinsicAsyncFunctionEnter(\n',
         'void BaselineCompiler::VisitIntrinsicCourseMark(interpreter::R'
         'egisterList args) {\n'
         '  CallBuiltin<Builtin::kCourseMark>(args);\n'
         '}\n'
         '\n'
         'void BaselineCompiler::VisitIntrinsicCourseEnter(interpreter::'
         'RegisterList args) {\n'
         '  CallBuiltin<Builtin::kCourseEnter>(args);\n'
         '}\n'
         '\n'
         'void BaselineCompiler::VisitIntrinsicAsyncFunctionEnter(\n'),
    ],
    'v8/src/interpreter/bytecode-generator.cc': [
        ('#include "src/interpreter/bytecode-generator.h"\n',
         '#include "src/interpreter/bytecode-generator.h"\n'
         '\n'
         '#include "src/debug/course.h"\n'),
        ('      ast_string_constants_(ast_string_constants),\n',
         '      recorded_(info->flags().recorded()),\n'
         '      ast_string_constants_(ast_string_constants),\n'),
        ('  if (v8_flags.trace) builder()->CallRuntime(Runtime::kTraceEn'
         'ter);\n',
         '  if (v8_flags.trace) builder()->CallRuntime(Runtime::kTraceEn'
         'ter);\n'
         '  RecordEnter();\n'),
        ('      Visit(stmt->then_statement());\n',
         '      RecordMark(Course::Code(stmt->position(), Course::kYes))'
         ';\n'
         '      Visit(stmt->then_statement());\n'),
        ('      if (stmt->HasElseStatement()) {\n'
         '        conditional_builder.JumpToEnd();\n'
         '        conditional_builder.Else();\n'
         '        Visit(stmt->else_statement());\n',
         '      if (stmt->HasElseStatement() || recorded_) {\n'
         '        conditional_builder.JumpToEnd();\n'
         '        conditional_builder.Else();\n'
         '        RecordMark(Course::Code(stmt->position(), Course::kNo)'
         ');\n'
         '        if (stmt->HasElseStatement()) Visit(stmt->else_stateme'
         'nt());\n'),
        ('    VisitStatements(clause->statements());\n',
         '    if (clause->statements()->length()) {\n'
         '      RecordMark(Course::Code(clause->is_default() ? stmt->pos'
         'ition()\n'
         '                                                   : clause->l'
         'abel()->position(),\n'
         '                              Course::kCase));\n'
         '    }\n'
         '    VisitStatements(clause->statements());\n'),
        ('    catch_body_func(context);\n',
         '    RecordMark(Course::Code(info()->literal()->start_position('
         '), Course::kCatch), true);\n'
         '    catch_body_func(context);\n'),
        ('void BytecodeGenerator::VisitConditional(Conditional* expr) {\n',
         'namespace {\n'
         '\n'
         'bool DoesSomething(Expression* expr) {\n'
         '  return expr->IsCall() || expr->IsCallNew() || expr->IsAssign'
         'ment() ||\n'
         '         expr->IsCompoundAssignment() || expr->IsAwait() || ex'
         'pr->IsYield() ||\n'
         '         expr->IsConditional() || expr->IsNaryOperation() ||\n'
         '         expr->IsBinaryOperation() || expr->IsThrow() ||\n'
         '         expr->IsOptionalChain() || expr->IsUnaryOperation();\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::WriteBranch(Conditional* expr, int kin'
         'd) {\n'
         '  if (!DoesSomething(expr->then_expression()) &&\n'
         '      !DoesSomething(expr->else_expression())) {\n'
         '    return;\n'
         '  }\n'
         '  RecordMark(Course::Code(expr->position(), static_cast<Course'
         '::Kind>(kind)));\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::VisitConditional(Conditional* expr) {\n'),
        ('      VisitForTest(expr->then_expression(), test_result->then_'
         'labels(),\n',
         '      RecordBranch(expr, Course::kYes);\n'
         '      VisitForTest(expr->then_expression(), test_result->then_'
         'labels(),\n'),
        ('      VisitForTest(expr->else_expression(), test_result->then_'
         'labels(),\n',
         '      RecordBranch(expr, Course::kNo);\n'
         '      VisitForTest(expr->else_expression(), test_result->then_'
         'labels(),\n'),
        ('      HoleCheckElisionMergeScope::Branch branch_elider(merge_e'
         'lider);\n'
         '      VisitForAccumulatorValue(expr->then_expression());\n',
         '      HoleCheckElisionMergeScope::Branch branch_elider(merge_e'
         'lider);\n'
         '      RecordBranch(expr, Course::kYes);\n'
         '      VisitForAccumulatorValue(expr->then_expression());\n'),
        ('      HoleCheckElisionMergeScope::Branch branch_elider(merge_e'
         'lider);\n'
         '      VisitForAccumulatorValue(expr->else_expression());\n',
         '      HoleCheckElisionMergeScope::Branch branch_elider(merge_e'
         'lider);\n'
         '      RecordBranch(expr, Course::kNo);\n'
         '      VisitForAccumulatorValue(expr->else_expression());\n'),
        ('void BytecodeGenerator::BuildReturn(int source_position) {\n',
         'void BytecodeGenerator::WriteMark(int code, bool keep) {\n'
         '  if (builder()->RemainderOfBlockIsDead()) return;\n'
         '  RegisterAllocationScope register_scope(this);\n'
         '  Register kept;\n'
         '  if (keep) {\n'
         '    kept = register_allocator()->NewRegister();\n'
         '    builder()->StoreAccumulatorInRegister(kept);\n'
         '  }\n'
         '  RegisterList args = register_allocator()->NewRegisterList(1)'
         ';\n'
         '  builder()\n'
         '      ->LoadLiteral(Course::Event(info()->flags().script_id(),'
         ' code))\n'
         '      .StoreAccumulatorInRegister(args[0])\n'
         '      .CallRuntime(Runtime::kInlineCourseMark, args);\n'
         '  if (keep) builder()->LoadAccumulatorWithRegister(kept);\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::WriteEnter() {\n'
         '  const int start = info()->literal()->start_position();\n'
         '  const int count = info()->scope()->is_function_scope()\n'
         '                        ? std::min(info()->literal()->paramete'
         'r_count(), 9)\n'
         '                        : 0;\n'
         '  if (count == 0) return RecordMark(Course::Code(start, Course'
         '::kEnter));\n'
         '  for (int from = 0; from < count; from += 3) {\n'
         '    const int now = std::min(3, count - from);\n'
         '    RegisterAllocationScope register_scope(this);\n'
         '    RegisterList args = register_allocator()->NewRegisterList('
         '4);\n'
         '    const int code = from ? Course::Code(now, Course::kMore)\n'
         '                          : Course::Code(start, Course::kEnter'
         ', now);\n'
         '    builder()\n'
         '        ->LoadLiteral(Course::Event(info()->flags().script_id('
         '), code))\n'
         '        .StoreAccumulatorInRegister(args[0]);\n'
         '    if (now < 3) builder()->LoadUndefined();\n'
         '    for (int k = 0; k < 3; ++k) {\n'
         '      if (k < now) {\n'
         '        builder()->MoveRegister(builder()->Parameter(from + k)'
         ', args[k + 1]);\n'
         '      } else {\n'
         '        builder()->StoreAccumulatorInRegister(args[k + 1]);\n'
         '      }\n'
         '    }\n'
         '    builder()->CallRuntime(Runtime::kInlineCourseEnter, args);'
         '\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::WriteRight(int position, Expression* r'
         'ight) {\n'
         '  if (!DoesSomething(right)) return;\n'
         '  RecordMark(Course::Code(position, Course::kRight));\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::BuildReturn(int source_position) {\n'
         '  RecordMark(Course::Code(info()->literal()->start_position(),'
         ' Course::kReturn), true);\n'),
        ('  RegisterList registers = register_allocator()->AllLiveRegist'
         'ers();\n',
         '  RecordMark(Course::Code(info()->literal()->start_position(),'
         ' Course::kPause), true);\n'
         '  RegisterList registers = register_allocator()->AllLiveRegist'
         'ers();\n'),
        ('  builder()->ResumeGenerator(generator_object(), registers);\n',
         '  builder()->ResumeGenerator(generator_object(), registers);\n'
         '  RecordMark(Course::Code(info()->literal()->start_position(),'
         ' Course::kResume), true);\n'),
        ('    if (VisitLogicalOrSubExpression(left, &end_labels, right_c'
         'overage_slot)) {\n'
         '      return;\n'
         '    }\n',
         '    if (VisitLogicalOrSubExpression(left, &end_labels, right_c'
         'overage_slot)) {\n'
         '      return;\n'
         '    }\n'
         '    RecordRight(binop->position(), right);\n'),
        ('      if (VisitLogicalOrSubExpression(expr->subsequent(i), &en'
         'd_labels,\n',
         '      RecordRight(expr->subsequent_op_position(i), expr->subse'
         'quent(i));\n'
         '      if (VisitLogicalOrSubExpression(expr->subsequent(i), &en'
         'd_labels,\n'),
        ('    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::VisitLogicalAndExpression(BinaryOperat'
         'ion* binop) {\n',
         '    RecordRight(expr->subsequent_op_position(expr->subsequent_'
         'length() - 1),\n'
         '                expr->subsequent(expr->subsequent_length() - 1'
         '));\n'
         '    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::VisitLogicalAndExpression(BinaryOperat'
         'ion* binop) {\n'),
        ('    if (VisitLogicalAndSubExpression(left, &end_labels, right_'
         'coverage_slot)) {\n'
         '      return;\n'
         '    }\n',
         '    if (VisitLogicalAndSubExpression(left, &end_labels, right_'
         'coverage_slot)) {\n'
         '      return;\n'
         '    }\n'
         '    RecordRight(binop->position(), right);\n'),
        ('      if (VisitLogicalAndSubExpression(expr->subsequent(i), &e'
         'nd_labels,\n',
         '      RecordRight(expr->subsequent_op_position(i), expr->subse'
         'quent(i));\n'
         '      if (VisitLogicalAndSubExpression(expr->subsequent(i), &e'
         'nd_labels,\n'),
        ('    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::VisitNullishExpression(BinaryOperation'
         '* binop) {\n',
         '    RecordRight(expr->subsequent_op_position(expr->subsequent_'
         'length() - 1),\n'
         '                expr->subsequent(expr->subsequent_length() - 1'
         '));\n'
         '    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::VisitNullishExpression(BinaryOperation'
         '* binop) {\n'),
        ('    }\n'
         '    VisitInHoleCheckElisionScopeForAccumulatorValue(right);\n',
         '    }\n'
         '    RecordRight(binop->position(), right);\n'
         '    VisitInHoleCheckElisionScopeForAccumulatorValue(right);\n'),
        ('      if (VisitNullishSubExpression(expr->subsequent(i), &end_'
         'labels,\n',
         '      RecordRight(expr->subsequent_op_position(i), expr->subse'
         'quent(i));\n'
         '      if (VisitNullishSubExpression(expr->subsequent(i), &end_'
         'labels,\n'),
        ('    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::BuildNewLocalActivationContext() {\n',
         '    RecordRight(expr->subsequent_op_position(expr->subsequent_'
         'length() - 1),\n'
         '                expr->subsequent(expr->subsequent_length() - 1'
         '));\n'
         '    VisitForAccumulatorValue(expr->subsequent(expr->subsequent'
         '_length() - 1));\n'
         '    end_labels.Bind(builder());\n'
         '  }\n'
         '}\n'
         '\n'
         'void BytecodeGenerator::BuildNewLocalActivationContext() {\n'),
    ],
    'v8/src/interpreter/bytecode-generator.h': [
        ('  void BuildAsyncReturn(int source_position);\n',
         '  void RecordMark(int code, bool keep = false) {\n'
         '    if (recorded_) [[unlikely]] WriteMark(code, keep);\n'
         '  }\n'
         '  void RecordEnter() {\n'
         '    if (recorded_) [[unlikely]] WriteEnter();\n'
         '  }\n'
         '  void RecordRight(int position, Expression* right) {\n'
         '    if (recorded_) [[unlikely]] WriteRight(position, right);\n'
         '  }\n'
         '  void RecordBranch(Conditional* expr, int kind) {\n'
         '    if (recorded_) [[unlikely]] WriteBranch(expr, kind);\n'
         '  }\n'
         '  void WriteMark(int code, bool keep);\n'
         '  void WriteEnter();\n'
         '  void WriteRight(int position, Expression* right);\n'
         '  void WriteBranch(Conditional* expr, int kind);\n'
         '  void BuildAsyncReturn(int source_position);\n'),
        ('  const AstStringConstants* ast_string_constants_;\n',
         '  const bool recorded_;\n'
         '  const AstStringConstants* ast_string_constants_;\n'),
    ],
    'v8/src/interpreter/interpreter-intrinsics-generator.cc': [
        ('    default:\n',
         '    case 4:\n'
         '      return __ CallBuiltin(builtin, context,\n'
         '                            __ LoadRegisterFromRegisterList(ar'
         'gs, 0),\n'
         '                            __ LoadRegisterFromRegisterList(ar'
         'gs, 1),\n'
         '                            __ LoadRegisterFromRegisterList(ar'
         'gs, 2),\n'
         '                            __ LoadRegisterFromRegisterList(ar'
         'gs, 3));\n'
         '    default:\n'),
        ('  return IntrinsicAsBuiltinCall(args, context, Builtin::kCreat'
         'eIterResultObject,\n'
         '                                arg_count);\n',
         '  return IntrinsicAsBuiltinCall(args, context, Builtin::kCreat'
         'eIterResultObject,\n'
         '                                arg_count);\n'
         '}\n'
         '\n'
         'TNode<Object> IntrinsicsGenerator::CourseMark(\n'
         '    const InterpreterAssembler::RegListNodePair& args, TNode<C'
         'ontext> context,\n'
         '    int arg_count) {\n'
         '  return IntrinsicAsBuiltinCall(args, context, Builtin::kCours'
         'eMark, arg_count);\n'
         '}\n'
         '\n'
         'TNode<Object> IntrinsicsGenerator::CourseEnter(\n'
         '    const InterpreterAssembler::RegListNodePair& args, TNode<C'
         'ontext> context,\n'
         '    int arg_count) {\n'
         '  return IntrinsicAsBuiltinCall(args, context, Builtin::kCours'
         'eEnter, arg_count);\n'),
    ],
    'v8/src/interpreter/interpreter-intrinsics.h': [
        ('  V(CreateAsyncFromSyncIterator, create_async_from_sync_iterat'
         'or, 1)\n',
         '  V(CreateAsyncFromSyncIterator, create_async_from_sync_iterat'
         'or, 1)   \\\n'
         '  V(CourseMark, course_mark, 1) \\\n'
         '  V(CourseEnter, course_enter, 4)\n'),
    ],
    'v8/src/compiler/js-intrinsic-lowering.cc': [
        ('    case Runtime::kInlineAsyncFunctionEnter:\n',
         '    case Runtime::kInlineCourseMark:\n'
         '      return ReduceCourse(node, Builtin::kCourseMark);\n'
         '    case Runtime::kInlineCourseEnter:\n'
         '      return ReduceCourse(node, Builtin::kCourseEnter);\n'
         '    case Runtime::kInlineAsyncFunctionEnter:\n'),
        ('  NodeProperties::ChangeOp(node, javascript()->AsyncFunctionAw'
         'ait());\n'
         '  return Changed(node);\n',
         '  NodeProperties::ChangeOp(node, javascript()->AsyncFunctionAw'
         'ait());\n'
         '  return Changed(node);\n'
         '}\n'
         '\n'
         'Reduction JSIntrinsicLowering::ReduceCourse(Node* node, Builti'
         'n builtin) {\n'
         '  return Change(node, Builtins::CallableFor(isolate(), builtin'
         '), 0);\n'),
    ],
    'v8/src/compiler/js-intrinsic-lowering.h': [
        ('  Reduction ReduceAsyncFunctionEnter(Node* node);\n',
         '  Reduction ReduceCourse(Node* node, Builtin builtin);\n'
         '  Reduction ReduceAsyncFunctionEnter(Node* node);\n'),
    ],
    'v8/src/runtime/runtime-internal.cc': [
        ('RUNTIME_FUNCTION(Runtime_CreateAsyncFromSyncIterator) {\n',
         'RUNTIME_FUNCTION(Runtime_CourseMark) {\n'
         '  return ReadOnlyRoots(isolate).undefined_value();\n'
         '}\n'
         '\n'
         'RUNTIME_FUNCTION(Runtime_CourseEnter) {\n'
         '  return ReadOnlyRoots(isolate).undefined_value();\n'
         '}\n'
         '\n'
         'RUNTIME_FUNCTION(Runtime_CreateAsyncFromSyncIterator) {\n'),
    ],
    'v8/src/runtime/runtime.h': [
        ('  F(CreateListFromArrayLike, 1, 1)                         \\\n',
         '  I(CourseMark, 1, 1)  \\\n'
         '  I(CourseEnter, 4, 1)  \\\n'
         '  F(CreateListFromArrayLike, 1, 1)                         \\\n'),
    ],
    'third_party/blink/public/devtools_protocol/domains/DOM.pdl': [
        ('      optional Runtime.StackTrace creation\n'
         '\n',
         '      optional Runtime.StackTrace creation\n'
         '\n'
         '  experimental type NodeChange extends object\n'
         '    properties\n'
         '      string kind\n'
         '      string name\n'
         '      optional string before\n'
         '      optional string after\n'
         '      optional boolean partial\n'
         '      number age\n'
         '      optional string stack\n'
         '\n'
         '  experimental command getLastChanges\n'
         '    parameters\n'
         '      NodeId nodeId\n'
         '    returns\n'
         '      array of NodeChange changes\n'
         '\n'),
    ],
    'third_party/blink/renderer/core/css/style_attribute_mutation_scope.cc': [
        ('#include "third_party/blink/renderer/core/probe/core_probes.h"'
         '\n',
         '#include "third_party/blink/renderer/core/inspector/node_chang'
         'es.h"\n'
         '#include "third_party/blink/renderer/core/probe/core_probes.h"'
         '\n'),
        ('  if (mutation_recipients_) {\n',
         '  if (CoreProbeSink::HasAgentsGlobal(CoreProbeSink::kInspector'
         'DOMAgent)) {\n'
         '    reported_value_ = should_read_old_value\n'
         '                          ? old_value_.GetString()\n'
         '                          : NodeChanges::StyleOf(*current_elem'
         'ent_);\n'
         '  }\n'
         '\n'
         '  if (mutation_recipients_) {\n'),
        ('    probe::DidInvalidateStyleAttr(element);\n',
         '    if (reported_value_) {\n'
         '      probe::WillReportChange(element, *reported_value_);\n'
         '    }\n'
         '    probe::DidInvalidateStyleAttr(element);\n'),
    ],
    'third_party/blink/renderer/core/css/style_attribute_mutation_scope.h': [
        ('#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_STYLE_ATTRIBUTE_MU'
         'TATION_SCOPE_H_\n',
         '#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_STYLE_ATTRIBUTE_MU'
         'TATION_SCOPE_H_\n'
         '\n'
         '#include <optional>\n'),
        ('};\n',
         '  std::optional<String> reported_value_;\n'
         '};\n'),
    ],
    'third_party/blink/renderer/core/dom/character_data.cc': [
        ('  probe::CharacterDataModified(this);\n',
         '  probe::WillReportChange(this, old_data);\n'
         '  probe::CharacterDataModified(this);\n'),
    ],
    'third_party/blink/renderer/core/dom/events/event_target.cc': [
        ('#include "third_party/blink/renderer/core/probe/core_probes.h"'
         '\n',
         '#include "third_party/blink/renderer/core/inspector/course_not'
         'e.h"\n'
         '#include "third_party/blink/renderer/core/probe/core_probes.h"'
         '\n'),
        ('    probe::UserCallback probe(context, nullptr, event.type(), '
         'false, this);\n',
         '    probe::UserCallback probe(context, nullptr, event.type(), '
         'false, this);\n'
         '    CourseNote note(context, event, *this);\n'),
    ],
    'third_party/blink/renderer/core/frame/universal_global_scope.cc': [
        ('#include "third_party/blink/renderer/core/frame/universal_glob'
         'al_scope.h"\n',
         '#include "third_party/blink/renderer/core/frame/universal_glob'
         'al_scope.h"\n'
         '\n'
         '#include "third_party/blink/renderer/core/probe/async_task_con'
         'text.h"\n'
         '#include "third_party/blink/renderer/core/probe/core_probes.h"'
         '\n'),
        ('  GetExecutionContext()->GetAgent()->event_loop()->EnqueueMicr'
         'otask(\n'
         '      BindOnce(&V8VoidFunction::InvokeAndReportException,\n'
         '               WrapPersistent(callback), nullptr));\n',
         '  ExecutionContext* context = GetExecutionContext();\n'
         '  if (!CoreProbeSink::HasAgentsGlobal(CoreProbeSink::kDevTools'
         'Session)) {\n'
         '    context->GetAgent()->event_loop()->EnqueueMicrotask(\n'
         '        BindOnce(&V8VoidFunction::InvokeAndReportException,\n'
         '                 WrapPersistent(callback), nullptr));\n'
         '    return;\n'
         '  }\n'
         '  auto async_context = std::make_unique<probe::AsyncTaskContex'
         't>();\n'
         '  async_context->Schedule(context, "queueMicrotask");\n'
         '  context->GetAgent()->event_loop()->EnqueueMicrotask(BindOnce'
         '(\n'
         '      [](V8VoidFunction* callback, ExecutionContext* context,\n'
         '         std::unique_ptr<probe::AsyncTaskContext> async_contex'
         't) {\n'
         '        probe::AsyncTask async_task(context, async_context.get'
         '());\n'
         '        callback->InvokeAndReportException(nullptr);\n'
         '      },\n'
         '      WrapPersistent(callback), WrapPersistent(context),\n'
         '      std::move(async_context)));\n'),
    ],
    'third_party/blink/renderer/core/inspector/build.gni': [
        ('  "ad_tagging_utils.cc",\n',
         '  "course_note.cc",\n'
         '  "course_note.h",\n'
         '  "node_changes.cc",\n'
         '  "node_changes.h",\n'
         '  "ad_tagging_utils.cc",\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_dom_agent.cc': [
        ('protocol::Response InspectorDOMAgent::setNodeStackTracesEnable'
         'd(bool enable) {\n',
         'namespace {\n'
         '\n'
         'std::optional<String> Nothing() {\n'
         '  return String();\n'
         '}\n'
         '\n'
         '}\n'
         '\n'
         'protocol::Response InspectorDOMAgent::getLastChanges(\n'
         '    int node_id,\n'
         '    std::unique_ptr<protocol::Array<protocol::DOM::NodeChange>'
         '>* changes) {\n'
         '  Node* node = nullptr;\n'
         '  protocol::Response response = AssertNode(node_id, node);\n'
         '  if (!response.IsSuccess()) {\n'
         '    return response;\n'
         '  }\n'
         '  *changes = std::make_unique<protocol::Array<protocol::DOM::N'
         'odeChange>>();\n'
         '  if (const auto* list = changes_->Of(node)) {\n'
         '    const base::TimeTicks now = base::TimeTicks::Now();\n'
         '    for (const NodeChanges::Change& one : *list) {\n'
         '      auto item =\n'
         '          protocol::DOM::NodeChange::create()\n'
         '              .setKind(one.kind == NodeChanges::Kind::kAttribu'
         'te ? "attribute"\n'
         '                       : one.kind == NodeChanges::Kind::kChild'
         'List\n'
         '                           ? "childList"\n'
         '                           : "characterData")\n'
         '              .setName(one.name)\n'
         '              .setAge((now - one.time).InMillisecondsF())\n'
         '              .build();\n'
         '      if (!one.before.IsNull()) {\n'
         '        item->setBefore(one.before);\n'
         '      }\n'
         '      if (!one.after.IsNull()) {\n'
         '        item->setAfter(one.after);\n'
         '      }\n'
         '      if (one.partial) {\n'
         '        item->setPartial(true);\n'
         '      }\n'
         '      if (!one.stack.IsNull()) {\n'
         '        item->setStack(one.stack);\n'
         '      }\n'
         '      (*changes)->push_back(std::move(item));\n'
         '    }\n'
         '  }\n'
         '  return protocol::Response::Success();\n'
         '}\n'
         '\n'
         'void InspectorDOMAgent::WillReportChange(Node* node, const Str'
         'ing& before) {\n'
         '  before_ = before;\n'
         '}\n'
         '\n'
         'protocol::Response InspectorDOMAgent::setNodeStackTracesEnable'
         'd(bool enable) {\n'),
        ('void InspectorDOMAgent::DidInsertDOMNode(Node* node) {\n',
         'void InspectorDOMAgent::DidInsertDOMNode(Node* node) {\n'
         '  const auto own = [&] {\n'
         '    return std::optional<String>(NodeChanges::NameOf(*node));\n'
         '  };\n'
         '  changes_->Add(node, NodeChanges::Kind::kChildList, "parentNo'
         'de", Nothing, [&] {\n'
         '    return std::optional<String>(\n'
         '        node->parentNode() ? NodeChanges::NameOf(*node->parent'
         'Node())\n'
         '                           : String());\n'
         '  });\n'
         '  changes_->Add(node->parentNode(), NodeChanges::Kind::kChildL'
         'ist, "", Nothing,\n'
         '                own);\n'),
        ('void InspectorDOMAgent::WillRemoveDOMNode(Node* node) {\n',
         'void InspectorDOMAgent::WillRemoveDOMNode(Node* node) {\n'
         '  changes_->Add(node->parentNode(), NodeChanges::Kind::kChildL'
         'ist, "",\n'
         '                [&] { return std::optional<String>(NodeChanges'
         '::NameOf(*node)); },\n'
         '                Nothing);\n'),
        ('  suppress_attribute_modified_event_ = (old_value == new_value'
         ');\n',
         '  suppress_attribute_modified_event_ = (old_value == new_value'
         ');\n'
         '  attribute_before_ = old_value.GetString();\n'),
        ('  bool should_suppress_event = suppress_attribute_modified_eve'
         'nt_;\n',
         '  changes_->Add(element, NodeChanges::Kind::kAttribute, name.T'
         'oString(),\n'
         '                [&] { return attribute_before_; },\n'
         '                [&] { return std::optional<String>(value.GetSt'
         'ring()); });\n'
         '  attribute_before_.reset();\n'
         '  bool should_suppress_event = suppress_attribute_modified_eve'
         'nt_;\n'),
        ('                                         const QualifiedName& '
         'name) {\n',
         '                                         const QualifiedName& '
         'name) {\n'
         '  changes_->Add(element, NodeChanges::Kind::kAttribute, name.T'
         'oString(),\n'
         '                [&] { return attribute_before_; }, Nothing);\n'
         '  attribute_before_.reset();\n'),
        ('  int id = BoundNodeId(character_data);\n',
         '  const auto before = [&] { return before_; };\n'
         '  const auto after = [&] {\n'
         '    return std::optional<String>(character_data->data());\n'
         '  };\n'
         '  changes_->Add(character_data, NodeChanges::Kind::kCharacterD'
         'ata, "", before,\n'
         '                after);\n'
         '  changes_->Add(character_data->parentNode(),\n'
         '                NodeChanges::Kind::kCharacterData, "", before,'
         ' after);\n'
         '  before_.reset();\n'
         '  int id = BoundNodeId(character_data);\n'),
        ('void InspectorDOMAgent::DidInvalidateStyleAttr(Element* elemen'
         't) {\n',
         'void InspectorDOMAgent::DidInvalidateStyleAttr(Element* elemen'
         't) {\n'
         '  changes_->Add(\n'
         '      element, NodeChanges::Kind::kAttribute, "style",\n'
         '      [&] { return before_ ? before_ : attribute_before_; },\n'
         '      [&] {\n'
         '        return std::optional<String>(element->InlineStyle()\n'
         '                                         ? element->InlineStyl'
         'e()->AsText()\n'
         '                                         : String());\n'
         '      });\n'
         '  before_.reset();\n'),
        ('  visitor->Trace(forced_popovers_);\n',
         '  visitor->Trace(changes_);\n'
         '  visitor->Trace(forced_popovers_);\n'),
    ],
    'third_party/blink/renderer/core/inspector/inspector_dom_agent.h': [
        ('#include "third_party/blink/renderer/core/inspector/protocol/d'
         'om.h"\n',
         '#include "third_party/blink/renderer/core/inspector/node_chang'
         'es.h"\n'
         '#include "third_party/blink/renderer/core/inspector/protocol/d'
         'om.h"\n'),
        ('  protocol::Response getNodeStackTraces(\n',
         '  protocol::Response getLastChanges(\n'
         '      int node_id,\n'
         '      std::unique_ptr<protocol::Array<protocol::DOM::NodeChang'
         'e>>* changes) override;\n'
         '  protocol::Response getNodeStackTraces(\n'),
        ('  void DidPushShadowRoot(Element* host, ShadowRoot*);\n',
         '  void WillReportChange(Node*, const String& before);\n'
         '  void DidPushShadowRoot(Element* host, ShadowRoot*);\n'),
        ('  InspectorAgentState::Boolean capture_node_stack_traces_;\n',
         '  InspectorAgentState::Boolean capture_node_stack_traces_;\n'
         '  Member<NodeChanges> changes_ = MakeGarbageCollected<NodeChan'
         'ges>();\n'
         '  std::optional<String> attribute_before_;\n'
         '  std::optional<String> before_;\n'),
    ],
    'third_party/blink/renderer/core/probe/core_probes.json5': [
        ('        "CharacterDataModified",\n'
         '        "DidCommitLoad",\n',
         '        "WillReportChange",\n'
         '        "CharacterDataModified",\n'
         '        "DidCommitLoad",\n'),
    ],
    'third_party/blink/renderer/core/probe/core_probes.pidl': [
        ('  void DidPerformSlotDistribution([Keep] HTMLSlotElement*);\n',
         '  void WillReportChange([Keep] Node*, const String& before);\n'
         '  void DidPerformSlotDistribution([Keep] HTMLSlotElement*);\n'),
    ],
}

for files in (MORE, TOOLS, GLASS, CALLS, COURSE):
    for name, edits in files.items():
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
