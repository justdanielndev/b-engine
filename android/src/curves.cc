#include "engine/curves.h"

#include "third_party/boringssl/src/include/openssl/bytestring.h"
#include "third_party/boringssl/src/include/openssl/curve25519.h"
#include "third_party/boringssl/src/include/openssl/mem.h"
#include "third_party/boringssl/src/include/openssl/xwing.h"

namespace engine {

namespace {

struct Pen {
  explicit Pen(Raws seed) { ED25519_keypair_from_seed(open, key, seed.data()); }
  ~Pen() { OPENSSL_cleanse(key, sizeof(key)); }
  uint8_t open[ED25519_PUBLIC_KEY_LEN];
  uint8_t key[ED25519_PRIVATE_KEY_LEN];
};

struct Lock {
  explicit Lock(Raws seed) {
    CBS in;
    CBS_init(&in, seed.data(), seed.size());
    good = seed.size() == XWING_PRIVATE_KEY_BYTES &&
           XWING_parse_private_key(&key, &in) && CBS_len(&in) == 0;
  }
  ~Lock() { OPENSSL_cleanse(&key, sizeof(key)); }
  XWING_private_key key;
  bool good;
};

constexpr size_t kSeed = 32;

}

std::vector<uint8_t> SignPublic(Raws seed) {
  if (seed.size() != kSeed) {
    return {};
  }
  Pen pen(seed);
  return std::vector<uint8_t>(std::begin(pen.open), std::end(pen.open));
}

std::vector<uint8_t> Sign(Raws seed, Raws data) {
  if (seed.size() != kSeed) {
    return {};
  }
  Pen pen(seed);
  std::vector<uint8_t> mark(ED25519_SIGNATURE_LEN);
  if (!ED25519_sign(mark.data(), data.data(), data.size(), pen.key)) {
    return {};
  }
  return mark;
}

bool Signed(Raws key, Raws mark, Raws data) {
  return key.size() == ED25519_PUBLIC_KEY_LEN &&
         mark.size() == ED25519_SIGNATURE_LEN &&
         ED25519_verify(data.data(), data.size(), mark.data(), key.data());
}

std::vector<uint8_t> BoxPublic(Raws seed) {
  Lock lock(seed);
  std::vector<uint8_t> key(XWING_PUBLIC_KEY_BYTES);
  if (!lock.good || !XWING_public_from_private(key.data(), &lock.key)) {
    return {};
  }
  return key;
}

std::vector<uint8_t> Wrap(Raws key) {
  std::vector<uint8_t> both(XWING_SHARED_SECRET_BYTES + XWING_CIPHERTEXT_BYTES);
  if (key.size() != XWING_PUBLIC_KEY_BYTES ||
      !XWING_encap(both.data() + XWING_SHARED_SECRET_BYTES, both.data(),
                   key.data())) {
    return {};
  }
  return both;
}

std::vector<uint8_t> Unwrap(Raws seed, Raws start) {
  Lock lock(seed);
  std::vector<uint8_t> shared(XWING_SHARED_SECRET_BYTES);
  if (!lock.good || start.size() != XWING_CIPHERTEXT_BYTES ||
      !XWING_decap(shared.data(), start.data(), &lock.key)) {
    return {};
  }
  return shared;
}

}
