#include "engine/sealed.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/value_store/leveldb_value_store.h"
#include "components/value_store/quota_enforcer.h"
#include "components/value_store/value_store_change.h"
#include "components/value_store/value_store_factory.h"
#include "components/value_store/value_store_factory_impl.h"
#include "content/public/browser/generated_code_cache_settings.h"
#include "crypto/aead.h"
#include "crypto/hash.h"
#include "crypto/hmac.h"
#include "crypto/kdf.h"
#include "crypto/process_bound_string.h"
#include "crypto/random.h"
#include "engine/client.h"
#include "engine/host.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/net_errors.h"
#include "net/disk_cache/cache_encryption_delegate.h"
#include "net/disk_cache/disk_cache.h"
#include "services/network/enterprise/encryption/encrypted_backend_file_operations_factory.h"
#include "services/network/enterprise/encryption/encrypted_cache_entry_hasher.h"
#include "services/network/public/mojom/cache_encryption_provider.mojom.h"

namespace engine {
namespace {

using value_store::ValueStore;
using value_store::ValueStoreChangeList;

constexpr size_t kNonce = 12;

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

class CodeSeal : public net::CacheEncryptionDelegate {
 public:
  void Init(base::OnceCallback<void(net::Error)> callback) override {
    std::move(callback).Run(net::OK);
  }

  disk_cache::BackendFileOperationsFactory* GetEncryptionFileOperationsFactory(
      scoped_refptr<disk_cache::BackendFileOperationsFactory> plain) override {
    if (!plain) {
      plain = base::MakeRefCounted<disk_cache::TrivialFileOperationsFactory>();
    }
    auto made = base::MakeRefCounted<
        network::enterprise_encryption::EncryptedBackendFileOperationsFactory>(
        std::move(plain), crypto::ProcessBoundString(TextOf(KeyFor("code"))));
    base::AutoLock locked(lock_);
    made_.push_back(made);
    return made.get();
  }

  std::unique_ptr<disk_cache::CacheEntryHasher> GetCacheEntryHasher()
      override {
    return std::make_unique<
        network::enterprise_encryption::EncryptedCacheEntryHasher>(
        crypto::ProcessBoundString(TextOf(KeyFor("code"))));
  }

 private:
  base::Lock lock_;
  std::vector<scoped_refptr<disk_cache::BackendFileOperationsFactory>> made_
      GUARDED_BY(lock_);
};

class SealedStore : public value_store::QuotaEnforcer {
 public:
  SealedStore(std::unique_ptr<ValueStore> store,
              const std::array<uint8_t, 32>& key,
              const std::array<uint8_t, 32>& names)
      : store_(std::move(store)),
        aead_(crypto::Aead::AES_256_GCM_SIV, key),
        names_(names) {}

  ReadResult GetKeys() override {
    ReadResult all = Get();
    base::DictValue keys;
    for (const auto [key, value] : all.settings()) {
      keys.Set(key, base::Value());
    }
    return ReadResult(std::move(keys), all.PassStatus());
  }

  ReadResult Get(const std::string& key) override {
    return Get(std::vector<std::string>{key});
  }

  ReadResult Get(const std::vector<std::string>& keys) override {
    std::vector<std::string> places;
    for (const std::string& key : keys) {
      places.push_back(PlaceOf(key));
    }
    return Opened(store_->Get(places));
  }

  ReadResult Get() override { return Opened(store_->Get()); }

  WriteResult Set(WriteOptions options,
                  const std::string& key,
                  const base::Value& value) override {
    base::DictValue one;
    one.Set(key, value.Clone());
    return Set(options, one);
  }

  WriteResult Set(WriteOptions options,
                  const base::DictValue& values) override {
    ScopedQuotaTransaction quota(this);
    if (Status status = quota.Stage(options, values); !status.ok()) {
      return WriteResult(std::move(status));
    }
    std::vector<std::string> keys;
    for (const auto [key, value] : values) {
      keys.push_back(key);
    }
    base::DictValue before;
    if (!(options & NO_GENERATE_CHANGES)) {
      ReadResult read = Get(keys);
      if (!read.status().ok()) {
        return WriteResult(read.PassStatus());
      }
      before = read.PassSettings();
    }
    ValueStoreChangeList changes;
    base::DictValue sealed;
    for (const auto [key, value] : values) {
      const base::Value* old = before.Find(key);
      if (!(options & NO_GENERATE_CHANGES)) {
        if (old && *old == value) {
          continue;
        }
        changes.emplace_back(
            key, old ? std::optional<base::Value>(old->Clone()) : std::nullopt,
            value.Clone());
      }
      std::optional<std::string> text = Seal(key, value);
      if (!text) {
        return WriteResult(Status(OTHER_ERROR, "seal"));
      }
      sealed.Set(PlaceOf(key), std::move(*text));
    }
    if (!sealed.empty()) {
      WriteResult written =
          store_->Set(IGNORE_QUOTA | NO_GENERATE_CHANGES, sealed);
      if (!written.status().ok()) {
        return written;
      }
    }
    quota.Commit();
    return WriteResult(std::move(changes), Status());
  }

  WriteResult Remove(const std::string& key) override {
    return Remove(std::vector<std::string>{key});
  }

  WriteResult Remove(const std::vector<std::string>& keys) override {
    ReadResult read = Get(keys);
    if (!read.status().ok()) {
      return WriteResult(read.PassStatus());
    }
    std::vector<std::string> places;
    ValueStoreChangeList changes;
    for (auto [key, value] : read.settings()) {
      places.push_back(PlaceOf(key));
      changes.emplace_back(key, std::move(value), std::nullopt);
    }
    WriteResult removed = store_->Remove(places);
    if (!removed.status().ok()) {
      return removed;
    }
    for (const auto& change : changes) {
      FreeQuotaUsage(change.key);
    }
    return WriteResult(std::move(changes), Status());
  }

  WriteResult Clear() override {
    ReadResult read = Get();
    ValueStoreChangeList changes;
    for (auto [key, value] : read.settings()) {
      changes.emplace_back(key, std::move(value), std::nullopt);
    }
    WriteResult cleared = store_->Clear();
    if (!cleared.status().ok()) {
      return cleared;
    }
    ResetQuotaUsage();
    return WriteResult(std::move(changes), Status());
  }

 private:
  bool CalculateUsage() override {
    ReadResult all = Get();
    if (!all.status().ok()) {
      return false;
    }
    for (const auto [key, value] : all.settings()) {
      RecordStoredItemSize(
          key, base::WriteJson(value).value_or(std::string()).size());
    }
    return true;
  }

  std::string PlaceOf(const std::string& key) const {
    const auto sign =
        crypto::hmac::SignSha256(names_, base::as_byte_span(key));
    return base::HexEncode(sign);
  }

  std::optional<std::string> Seal(const std::string& key,
                                  const base::Value& value) const {
    std::optional<std::string> text =
        base::WriteJson(base::ListValue().Append(key).Append(value.Clone()));
    if (!text) {
      return std::nullopt;
    }
    std::array<uint8_t, kNonce> nonce;
    crypto::RandBytes(nonce);
    std::vector<uint8_t> whole(nonce.begin(), nonce.end());
    const std::vector<uint8_t> closed =
        aead_.Seal(base::as_byte_span(*text), nonce,
                   base::as_byte_span(PlaceOf(key)));
    whole.insert(whole.end(), closed.begin(), closed.end());
    return base::Base64Encode(whole);
  }

  ReadResult Opened(ReadResult read) const {
    base::DictValue open;
    for (const auto [place, value] : read.settings()) {
      const std::optional<std::vector<uint8_t>> whole =
          value.is_string() ? base::Base64Decode(value.GetString())
                            : std::nullopt;
      if (!whole || whole->size() < kNonce) {
        continue;
      }
      const std::optional<std::vector<uint8_t>> text =
          aead_.Open(base::span(*whole).subspan(kNonce),
                     base::span(*whole).first<kNonce>(),
                     base::as_byte_span(place));
      std::optional<base::Value> pair =
          text ? base::JSONReader::Read(base::as_string_view(*text),
                                        base::JSON_PARSE_CHROMIUM_EXTENSIONS)
               : std::nullopt;
      base::ListValue* list = pair ? pair->GetIfList() : nullptr;
      if (list && list->size() == 2 && (*list)[0].is_string()) {
        const std::string key = (*list)[0].GetString();
        open.Set(key, std::move((*list)[1]));
      }
    }
    return ReadResult(std::move(open), read.PassStatus());
  }

  const std::unique_ptr<ValueStore> store_;
  const crypto::Aead aead_;
  const std::array<uint8_t, 32> names_;
};

class SealedStores : public value_store::ValueStoreFactory {
 public:
  explicit SealedStores(const base::FilePath& folder)
      : folder_(folder),
        plain_(base::MakeRefCounted<value_store::ValueStoreFactoryImpl>(
            folder)) {}

 private:
  ~SealedStores() override = default;

  std::unique_ptr<value_store::QuotaEnforcer> CreateValueStore(
      const base::FilePath& directory,
      const std::string& name) override {
    return std::make_unique<SealedStore>(
        plain_->CreateValueStore(directory, name),
        KeyFor(base::StrCat({"store ", directory.value()})),
        KeyFor(base::StrCat({"names ", directory.value()})));
  }

  void DeleteValueStore(const base::FilePath& directory) override {
    plain_->DeleteValueStore(directory);
  }

  bool HasValueStore(const base::FilePath& directory) override {
    return plain_->HasValueStore(directory);
  }

  const base::FilePath folder_;
  const scoped_refptr<value_store::ValueStoreFactory> plain_;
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
  if (base::PathExists(file)) {
    std::string kept;
    return base::ReadFileToString(file, &kept) && kept == mine;
  }
  if (!mine.empty()) {
    const base::FilePath part = Folder().Append(".Check");
    if (base::CreateDirectory(Folder()) && base::WriteFile(part, mine)) {
      base::ReplaceFile(part, file, nullptr);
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

void SealCode() {
  if (Seals()) {
    for (const char* plain : {"Web/Cache", "Default/Code Cache"}) {
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
          base::GetDeletePathRecursivelyCallback(Folder().Append(plain)));
    }
    content::g_seal_code = []() -> net::CacheEncryptionDelegate* {
      static base::NoDestructor<CodeSeal> seal;
      return seal.get();
    };
  }
}

scoped_refptr<value_store::ValueStoreFactory> MakeStores(
    const base::FilePath& folder) {
  if (Seals()) {
    return base::MakeRefCounted<SealedStores>(folder);
  }
  return base::MakeRefCounted<value_store::ValueStoreFactoryImpl>(folder);
}

}
