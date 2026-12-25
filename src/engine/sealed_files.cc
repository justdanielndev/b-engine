#include "engine/sealed_files.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/string_view_util.h"
#include "crypto/aead.h"
#include "crypto/hash.h"
#include "crypto/kdf.h"
#include "crypto/random.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"
#include "third_party/leveldatabase/src/include/leveldb/slice.h"
#include "third_party/leveldatabase/src/include/leveldb/status.h"

namespace engine {
namespace {

using leveldb::Slice;
using leveldb::Status;
using leveldb_env::Sealed;

constexpr std::array<uint8_t, 8> kMark = {0x89, 's', 'e',  'a',
                                          'l',  '1', '\r', '\n'};
constexpr size_t kHead = 40;
constexpr size_t kBlock = 4096;
constexpr size_t kTag = 16;
constexpr size_t kPlace = 4 + kBlock + kTag;
constexpr size_t kMost = 1 << 20;
constexpr size_t kTooMuch = 16 << 20;

using Salt = std::array<uint8_t, 32>;

class Lock {
 public:
  Lock(const std::array<uint8_t, 32>& key, const Salt& salt)
      : aead_(crypto::Aead::AES_256_GCM_SIV,
              crypto::kdf::Hkdf<32>(crypto::hash::kSha256,
                                    key,
                                    salt,
                                    base::byte_span_from_cstring("file"))) {}

  std::vector<uint8_t> Close(uint64_t n, base::span<const uint8_t> text) const {
    return aead_.Seal(text, Nonce(n), {});
  }

  std::optional<std::vector<uint8_t>> Open(
      uint64_t n,
      base::span<const uint8_t> closed) const {
    return aead_.Open(closed, Nonce(n), {});
  }

 private:
  static std::array<uint8_t, 12> Nonce(uint64_t n) {
    std::array<uint8_t, 12> nonce = {};
    base::span(nonce).first<8>().copy_from(base::U64ToLittleEndian(n));
    return nonce;
  }

  const crypto::Aead aead_;
};

bool ReadHead(base::span<const uint8_t> head, Salt& salt) {
  if (head.size() < kHead || head.first<8>() != base::span(kMark)) {
    return false;
  }
  base::span(salt).copy_from(head.subspan<8, 32>());
  return true;
}

struct Content {
  Sealed past;
  std::string text;
  bool damaged = false;
};

Content ReadAll(base::File& file, bool keep) {
  Content all;
  std::vector<uint8_t> raw(std::max<int64_t>(file.GetLength(), 0));
  const std::optional<size_t> got = file.Read(0, raw);
  if (!got) {
    all.damaged = true;
    return all;
  }
  base::span<const uint8_t> rest = base::span(raw).first(*got);
  if (rest.size() < kHead) {
    return all;
  }
  if (!ReadHead(rest, all.past.salt)) {
    all.damaged = true;
    return all;
  }
  const Lock lock(leveldb_env::g_seal_key, all.past.salt);
  all.past.begun = true;
  all.past.end = kHead;
  rest = rest.subspan(kHead);
  while (rest.size() > 4 + kTag) {
    const size_t size = base::U32FromLittleEndian(rest.first<4>());
    if (size <= kTag || size > rest.size() - 4) {
      break;
    }
    const std::optional<std::vector<uint8_t>> text =
        lock.Open(all.past.blocks, rest.subspan(4u, size));
    if (!text) {
      all.damaged = rest.size() > 4 + size;
      break;
    }
    if (keep) {
      all.text.append(base::as_string_view(*text));
    }
    all.past.size += text->size();
    all.past.blocks++;
    all.past.end += 4 + size;
    rest = rest.subspan(4 + size);
  }
  return all;
}

class Reader : public leveldb::SequentialFile {
 public:
  explicit Reader(Content all) : all_(std::move(all)) {}

  Status Read(size_t n, Slice* result, char* scratch) override {
    const size_t some = std::min(n, all_.text.size() - at_);
    if (!some && n && all_.damaged) {
      return Status::Corruption("sealed file");
    }
    const std::string_view part = std::string_view(all_.text).substr(at_, some);
    if (some < n && all_.damaged) {
      base::span<char> out = UNSAFE_BUFFERS(base::span(scratch, n));
      out.first(some).copy_from(base::span(part));
      std::ranges::fill(out.subspan(some), 0);
      *result = Slice(scratch, n);
    } else {
      *result = Slice(part.data(), part.size());
    }
    at_ += some;
    return Status::OK();
  }

  Status Skip(uint64_t n) override {
    at_ += std::min<uint64_t>(n, all_.text.size() - at_);
    return Status::OK();
  }

 private:
  const Content all_;
  size_t at_ = 0;
};

class Table : public leveldb::RandomAccessFile {
 public:
  explicit Table(std::unique_ptr<leveldb::RandomAccessFile> file)
      : file_(std::move(file)) {
    std::array<char, kHead> room;
    Slice head;
    Salt salt;
    if (file_->Read(0, kHead, &head, room.data()).ok() &&
        ReadHead(base::as_byte_span(head), salt)) {
      lock_.emplace(leveldb_env::g_seal_key, salt);
    }
  }

  Status Read(uint64_t offset,
              size_t n,
              Slice* result,
              char* scratch) const override {
    if (!lock_) {
      return Status::Corruption("sealed file");
    }
    *result = Slice(scratch, 0);
    if (!n) {
      return Status::OK();
    }
    const uint64_t first = offset / kBlock;
    const uint64_t last = (offset + n - 1) / kBlock;
    std::vector<char> room((last - first + 1) * kPlace);
    Slice raw;
    if (Status status = file_->Read(kHead + first * kPlace, room.size(), &raw,
                                    room.data());
        !status.ok()) {
      return status;
    }
    base::span<const uint8_t> rest = base::as_byte_span(raw);
    base::span<char> out = UNSAFE_BUFFERS(base::span(scratch, n));
    size_t skip = offset % kBlock;
    size_t done = 0;
    for (uint64_t i = first; i <= last && rest.size() > 4 + kTag; ++i) {
      const base::span<const uint8_t> one =
          rest.first(std::min(rest.size(), kPlace));
      const size_t size = base::U32FromLittleEndian(one.first<4>());
      const std::optional<std::vector<uint8_t>> text =
          size == one.size() - 4 ? lock_->Open(i, one.subspan(4u))
                                 : std::nullopt;
      if (!text) {
        return Status::Corruption("sealed file");
      }
      if (text->size() > skip) {
        const auto part = base::as_chars(base::span(*text)).subspan(skip);
        const size_t some = std::min(part.size(), n - done);
        out.subspan(done, some).copy_from(part.first(some));
        done += some;
      }
      skip = 0;
      rest = rest.subspan(one.size());
    }
    *result = Slice(scratch, done);
    return Status::OK();
  }

 private:
  const std::unique_ptr<leveldb::RandomAccessFile> file_;
  std::optional<Lock> lock_;
};

class Writer : public leveldb::WritableFile {
 public:
  Writer(std::unique_ptr<leveldb::WritableFile> file,
         const Sealed& past,
         bool table)
      : file_(std::move(file)), past_(past), table_(table) {
    if (!past_.begun) {
      crypto::RandBytes(past_.salt);
    }
    lock_.emplace(leveldb_env::g_seal_key, past_.salt);
  }

  ~Writer() override {
    if (!failed_) {
      Put(true);
    }
  }

  Status Append(const Slice& data) override {
    if (ended_) {
      return Status::IOError("sealed file");
    }
    waiting_.append(data.data(), data.size());
    if (table_) {
      return Put(false);
    }
    if (waiting_.size() > kTooMuch) {
      ended_ = true;
      waiting_.clear();
      return Status::IOError("sealed file");
    }
    if (waiting_.size() > kMost) {
      Put(false);
    }
    return Status::OK();
  }

  Status Flush() override {
    return table_ ? Status::OK() : Put(true);
  }

  Status Sync() override {
    const Status status = Put(true);
    return status.ok() ? file_->Sync() : status;
  }

  Status Close() override {
    const Status status = Put(true);
    const Status closed = file_->Close();
    return status.ok() ? closed : status;
  }

 private:
  Status Put(bool all) {
    if (ended_ && !table_) {
      return Status::IOError("sealed file");
    }
    const size_t most = table_ ? kBlock : kMost;
    base::span<const uint8_t> rest = base::as_byte_span(waiting_);
    Status status;
    while (status.ok() && !rest.empty() && (all || rest.size() >= most)) {
      const base::span<const uint8_t> one =
          rest.first(std::min(rest.size(), most));
      std::string whole;
      if (!past_.begun) {
        whole.append(base::as_string_view(kMark));
        whole.append(base::as_string_view(past_.salt));
      }
      const std::vector<uint8_t> closed = lock_->Close(past_.blocks, one);
      whole.append(base::as_string_view(
          base::U32ToLittleEndian(static_cast<uint32_t>(closed.size()))));
      whole.append(base::as_string_view(closed));
      status = file_->Append(whole);
      if (status.ok()) {
        ended_ = table_ && one.size() < kBlock;
        past_.begun = true;
        past_.blocks++;
        rest = rest.subspan(one.size());
      }
    }
    failed_ = !status.ok();
    waiting_.erase(0, waiting_.size() - rest.size());
    return status;
  }

  const std::unique_ptr<leveldb::WritableFile> file_;
  Sealed past_;
  const bool table_;
  std::optional<Lock> lock_;
  std::string waiting_;
  bool ended_ = false;
  bool failed_ = false;
};

class Files : public leveldb_env::Seal {
 public:
  Sealed Look(base::File& file) override { return ReadAll(file, false).past; }

  leveldb::SequentialFile* Read(base::File file) override {
    return new Reader(ReadAll(file, true));
  }

  leveldb::RandomAccessFile* Read(leveldb::RandomAccessFile* file) override {
    return new Table(std::unique_ptr<leveldb::RandomAccessFile>(file));
  }

  leveldb::WritableFile* Write(leveldb::WritableFile* file,
                               const Sealed& past,
                               bool table) override {
    return new Writer(std::unique_ptr<leveldb::WritableFile>(file), past,
                      table);
  }
};

}

void SealFiles(base::span<const uint8_t, 32> key) {
  static base::NoDestructor<Files> files;
  base::span(leveldb_env::g_seal_key).copy_from(key);
  leveldb_env::g_seal = files.get();
}

void OfferSeal() {
  leveldb_env::g_start_seal = &SealFiles;
}

}
