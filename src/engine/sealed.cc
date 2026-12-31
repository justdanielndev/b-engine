#include "engine/sealed.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/task/thread_pool.h"
#include "base/threading/sequence_local_storage_slot.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "crypto/hash.h"
#include "crypto/kdf.h"
#include "crypto/process_bound_string.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "engine/sealed_files.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/net_errors.h"
#include "net/disk_cache/cache_encryption_delegate.h"
#include "net/disk_cache/disk_cache.h"
#include "services/network/enterprise/encryption/encrypted_backend_file_operations_factory.h"
#include "services/network/enterprise/encryption/encrypted_cache_entry_hasher.h"
#include "services/network/public/mojom/cache_encryption_provider.mojom.h"

namespace engine {
namespace {

std::string TextOf(const std::array<uint8_t, 32>& key) {
  return std::string(base::as_string_view(base::span(key)));
}

class CacheKey : public network::mojom::CacheEncryptionProvider {
 private:
  void GetEncryptedCacheEncryptionKey(
      GetEncryptedCacheEncryptionKeyCallback done) override {
    Client::Get()->Unlock(base::BindOnce(
        [](GetEncryptedCacheEncryptionKeyCallback done,
           scoped_refptr<os_crypt_async::Encryptor> encryptor) {
          std::optional<std::vector<uint8_t>> key =
              encryptor ? encryptor->EncryptString(TextOf(KeyFor("cache")))
                        : std::nullopt;
          std::move(done).Run(std::move(key).value_or(std::vector<uint8_t>()),
                              std::move(encryptor));
        },
        std::move(done)));
  }
};

class CacheSeal : public net::CacheEncryptionDelegate {
 public:
  void Init(base::OnceCallback<void(net::Error)> callback) override {
    std::move(callback).Run(net::OK);
  }

  disk_cache::BackendFileOperationsFactory* GetEncryptionFileOperationsFactory(
      scoped_refptr<disk_cache::BackendFileOperationsFactory>) override {
    using Files = scoped_refptr<disk_cache::BackendFileOperationsFactory>;
    static base::SequenceLocalStorageSlot<Files> all;
    Files& files = all.GetOrCreateValue();
    if (!files) {
      files = base::MakeRefCounted<network::enterprise_encryption::
                                       EncryptedBackendFileOperationsFactory>(
          base::MakeRefCounted<disk_cache::TrivialFileOperationsFactory>(),
          crypto::ProcessBoundString(TextOf(KeyFor("code"))));
    }
    return files.get();
  }

  std::unique_ptr<disk_cache::CacheEntryHasher> GetCacheEntryHasher()
      override {
    return std::make_unique<
        network::enterprise_encryption::EncryptedCacheEntryHasher>(
        crypto::ProcessBoundString(TextOf(KeyFor("code"))));
  }
};

}

bool Seals() {
  return !FileKey().empty();
}

bool KeyFits() {
  const base::FilePath file = Folder().Append("Check");
  const std::string mine =
      Seals() ? base::HexEncode(base::span(KeyFor("check")).first<16>())
              : std::string();
  const base::FilePath second = Folder().Append("Check.copy");
  const auto fits = [&mine](const base::FilePath& one) {
    const std::optional<std::vector<uint8_t>> kept = ReadPlain(one, 1024);
    return kept && base::as_string_view(*kept) == mine;
  };
  const bool here = base::PathExists(file) || base::PathExists(second);
  if (here && !fits(file) && !fits(second)) {
    return false;
  }
  if (mine.empty() || !base::CreateDirectory(Folder())) {
    return true;
  }
  for (const base::FilePath& one : {file, second}) {
    const base::FilePath part = Folder().Append(".Check");
    if (!fits(one) && base::WriteFile(part, mine)) {
      base::DeletePathRecursively(one);
      base::ReplaceFile(part, one, nullptr);
    }
  }
  return true;
}

std::array<uint8_t, 32> KeyFor(std::string_view what) {
  return crypto::kdf::Hkdf<32>(crypto::hash::kSha256, FileKey(), {},
                               base::as_byte_span(what));
}

mojo::PendingRemote<network::mojom::CacheEncryptionProvider> SealCache() {
  mojo::PendingRemote<network::mojom::CacheEncryptionProvider> remote;
  mojo::MakeSelfOwnedReceiver(std::make_unique<CacheKey>(),
                              remote.InitWithNewPipeAndPassReceiver());
  return remote;
}

void SealDisk() {
  if (Seals()) {
    for (const char* plain : {"Web/Cache", "Web/Shared Dictionary",
                              "Default/Code Cache"}) {
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
          base::GetDeletePathRecursivelyCallback(Folder().Append(plain)));
    }
    SealFiles(KeyFor("files"));
    SealBlobs();
    net::g_seal_cache = []() -> net::CacheEncryptionDelegate* {
      static base::NoDestructor<CacheSeal> seal;
      return seal.get();
    };
  }
}

}
