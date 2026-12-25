#ifndef ENGINE_SEALED_H_
#define ENGINE_SEALED_H_

#include <stdint.h>

#include <array>
#include <memory>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "services/network/public/mojom/cache_encryption_provider.mojom-forward.h"

namespace base {
class FilePath;
}

namespace value_store {
class ValueStoreFactory;
}

namespace engine {

bool Seals();
bool KeyFits();
std::array<uint8_t, 32> KeyFor(std::string_view what);
mojo::PendingRemote<network::mojom::CacheEncryptionProvider> SealCache();
void SealCode();
scoped_refptr<value_store::ValueStoreFactory> MakeStores(
    const base::FilePath& folder);

}

#endif
