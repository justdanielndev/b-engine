#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "components/value_store/quota_enforcer.h"
#include "components/value_store/value_store.h"
#include "components/value_store/value_store_factory.h"
#include "engine/addons_inside.h"
#include "extensions/browser/api/storage/backend_task_runner.h"
#include "extensions/browser/api/storage/value_store_cache.h"
#include "extensions/browser/api/storage/value_store_util.h"
#include "extensions/common/api/storage.h"
#include "extensions/common/extension.h"

namespace engine {
namespace {

using extensions::Extension;
using extensions::ExtensionId;
using extensions::value_store_util::ModelType;
using value_store::ValueStore;

constexpr auto kSync = extensions::settings_namespace::SYNC;

class SyncStores : public extensions::ValueStoreCache {
 public:
  explicit SyncStores(scoped_refptr<value_store::ValueStoreFactory> factory)
      : factory_(std::move(factory)) {}

  void RunWithValueStoreForExtension(
      StorageCallback done,
      scoped_refptr<const Extension> addon) override {
    DCHECK(extensions::IsOnBackendSequence());
    std::unique_ptr<value_store::QuotaEnforcer>& store = open_[addon->id()];
    if (!store) {
      store = extensions::value_store_util::CreateSettingsStore(
          kSync, ModelType::EXTENSION, addon->id(), factory_);
      store->SetQuotaLimits(
          {static_cast<size_t>(extensions::api::storage::sync::QUOTA_BYTES),
           static_cast<size_t>(
               extensions::api::storage::sync::QUOTA_BYTES_PER_ITEM),
           static_cast<size_t>(extensions::api::storage::sync::MAX_ITEMS)});
    }
    std::move(done).Run(store.get());
  }
  void DeleteStorageSoon(const ExtensionId& id) override {
    DCHECK(extensions::IsOnBackendSequence());
    open_.erase(id);
    extensions::value_store_util::DeleteValueStore(kSync, ModelType::EXTENSION,
                                                   id, factory_);
  }

 private:
  const scoped_refptr<value_store::ValueStoreFactory> factory_;
  std::map<ExtensionId, std::unique_ptr<value_store::QuotaEnforcer>> open_;
};

class Empty : public ValueStore {
 public:
  size_t GetBytesInUse(const std::string& key) override { return 0; }
  size_t GetBytesInUse(const std::vector<std::string>& keys) override {
    return 0;
  }
  size_t GetBytesInUse() override { return 0; }
  ReadResult GetKeys() override { return Nothing(); }
  ReadResult Get(const std::string& key) override { return Nothing(); }
  ReadResult Get(const std::vector<std::string>& keys) override {
    return Nothing();
  }
  ReadResult Get() override { return Nothing(); }
  WriteResult Set(WriteOptions options,
                  const std::string& key,
                  const base::Value& value) override {
    return Closed();
  }
  WriteResult Set(WriteOptions options,
                  const base::DictValue& values) override {
    return Closed();
  }
  WriteResult Remove(const std::string& key) override { return Closed(); }
  WriteResult Remove(const std::vector<std::string>& keys) override {
    return Closed();
  }
  WriteResult Clear() override { return Closed(); }

 private:
  static ReadResult Nothing() { return {base::DictValue(), Status()}; }
  static WriteResult Closed() {
    return WriteResult(Status(READ_ONLY, "This is a read-only store."));
  }
};

class ManagedStores : public extensions::ValueStoreCache {
 public:
  void RunWithValueStoreForExtension(
      StorageCallback done,
      scoped_refptr<const Extension> addon) override {
    std::move(done).Run(&empty_);
  }
  void DeleteStorageSoon(const ExtensionId& id) override {}

 private:
  Empty empty_;
};

}

std::unique_ptr<extensions::ValueStoreCache> MakeSyncStores(
    scoped_refptr<value_store::ValueStoreFactory> factory) {
  return std::make_unique<SyncStores>(std::move(factory));
}

std::unique_ptr<extensions::ValueStoreCache> MakeManagedStores() {
  return std::make_unique<ManagedStores>();
}

}
