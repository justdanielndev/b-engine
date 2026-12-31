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
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "crypto/hash.h"
#include "crypto/kdf.h"
#include "crypto/random.h"
#include "third_party/boringssl/src/include/openssl/aead.h"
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
constexpr int64_t kLongest = int64_t{1} << 30;

using Salt = std::array<uint8_t, 32>;

class Lock {
 public:
  Lock(const std::array<uint8_t, 32>& key, const Salt& salt) {
    const std::array<uint8_t, 32> own =
        crypto::kdf::Hkdf<32>(crypto::hash::kSha256, key, salt,
                              base::byte_span_from_cstring("file"));
    CHECK(EVP_AEAD_CTX_init(ctx_.get(), EVP_aead_aes_256_gcm_siv(), own.data(),
                            own.size(), kTag, nullptr));
  }

  void Close(uint64_t n,
             base::span<const uint8_t> text,
             base::span<uint8_t> out) const {
    size_t size = 0;
    const std::array<uint8_t, 12> nonce = Nonce(n);
    CHECK(EVP_AEAD_CTX_seal(ctx_.get(), out.data(), &size, out.size(),
                            nonce.data(), nonce.size(), text.data(),
                            text.size(), nullptr, 0));
    CHECK_EQ(size, text.size() + kTag);
  }

  bool Open(uint64_t n,
            base::span<const uint8_t> closed,
            base::span<uint8_t> out) const {
    size_t size = 0;
    const std::array<uint8_t, 12> nonce = Nonce(n);
    return closed.size() >= kTag && out.size() >= closed.size() - kTag &&
           EVP_AEAD_CTX_open(ctx_.get(), out.data(), &size, out.size(),
                             nonce.data(), nonce.size(), closed.data(),
                             closed.size(), nullptr, 0);
  }

 private:
  static std::array<uint8_t, 12> Nonce(uint64_t n) {
    std::array<uint8_t, 12> nonce = {};
    base::span(nonce).first<8>().copy_from(base::U64ToLittleEndian(n));
    return nonce;
  }

  bssl::ScopedEVP_AEAD_CTX ctx_;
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
  const int64_t length = std::max<int64_t>(file.GetLength(), 0);
  if (length > kLongest) {
    all.damaged = true;
    return all;
  }
  std::vector<uint8_t> raw(length);
  if (keep) {
    all.text.reserve(raw.size());
  }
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
    const size_t before = keep ? all.text.size() : 0;
    all.text.resize(before + size - kTag);
    if (!lock.Open(all.past.blocks, rest.subspan(4u, size),
                   base::as_writable_byte_span(all.text).subspan(before))) {
      all.text.resize(before);
      all.damaged = rest.size() > 4 + size;
      break;
    }
    all.past.size += size - kTag;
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

struct Last {
  uint64_t n = 0;
  size_t size = 0;
  std::array<uint8_t, kBlock> text;
};

size_t Take(const Last& last, size_t skip, base::span<uint8_t> out) {
  if (skip >= last.size) {
    return 0;
  }
  const size_t some = std::min(last.size - skip, out.size());
  out.first(some).copy_from(base::span(last.text).subspan(skip, some));
  return some;
}

std::optional<size_t> ReadBlocks(const Lock& lock,
                                 uint64_t first,
                                 base::span<const uint8_t> raw,
                                 size_t skip,
                                 base::span<uint8_t> out,
                                 Last& last) {
  size_t done = 0;
  for (uint64_t i = first; done < out.size() && raw.size() > 4 + kTag; ++i) {
    const base::span<const uint8_t> one =
        raw.first(std::min(raw.size(), kPlace));
    const size_t size = base::U32FromLittleEndian(one.first<4>());
    if (size != one.size() - 4) {
      return std::nullopt;
    }
    const size_t length = size - kTag;
    if (!skip && out.size() - done >= length) {
      if (!lock.Open(i, one.subspan(4u), out.subspan(done, length))) {
        return std::nullopt;
      }
      done += length;
    } else {
      last.size = 0;
      if (!lock.Open(i, one.subspan(4u), last.text)) {
        return std::nullopt;
      }
      last.n = i;
      last.size = length;
      done += Take(last, skip, out.subspan(done));
    }
    skip = 0;
    raw = raw.subspan(one.size());
  }
  return done;
}

size_t RoomFor(uint64_t offset, size_t size) {
  return ((offset + size - 1) / kBlock - offset / kBlock + 1) * kPlace;
}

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
    base::span<uint8_t> out =
        base::as_writable_bytes(UNSAFE_BUFFERS(base::span(scratch, n)));
    size_t had = 0;
    Last last;
    {
      base::AutoLock hold(guard_);
      if (last_ && last_->size && last_->n == offset / kBlock) {
        had = Take(*last_, offset % kBlock, out);
        if (had == n || last_->size < kBlock) {
          *result = Slice(scratch, had);
          return Status::OK();
        }
      }
    }
    offset += had;
    out = out.subspan(had);
    const uint64_t first = offset / kBlock;
    std::vector<char> room(RoomFor(offset, out.size()));
    Slice raw;
    if (Status status = file_->Read(kHead + first * kPlace, room.size(), &raw,
                                    room.data());
        !status.ok()) {
      return status;
    }
    const std::optional<size_t> done =
        ReadBlocks(*lock_, first, base::as_byte_span(raw), offset % kBlock, out,
                   last);
    if (!done) {
      return Status::Corruption("sealed file");
    }
    if (last.size) {
      base::AutoLock hold(guard_);
      if (!last_) {
        last_ = std::make_unique<Last>();
      }
      *last_ = last;
    }
    *result = Slice(scratch, had + *done);
    return Status::OK();
  }

 private:
  const std::unique_ptr<leveldb::RandomAccessFile> file_;
  std::optional<Lock> lock_;
  mutable base::Lock guard_;
  mutable std::unique_ptr<Last> last_ GUARDED_BY(guard_);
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
      whole.reserve(kHead + 4 + one.size() + kTag);
      if (!past_.begun) {
        whole.append(base::as_string_view(kMark));
        whole.append(base::as_string_view(past_.salt));
      }
      whole.append(base::as_string_view(base::U32ToLittleEndian(
          static_cast<uint32_t>(one.size() + kTag))));
      const size_t at = whole.size();
      whole.resize(at + one.size() + kTag);
      lock_->Close(past_.blocks, one,
                   base::as_writable_byte_span(whole).subspan(at));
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

  std::optional<size_t> Read(base::File& file,
                             uint64_t offset,
                             base::span<uint8_t> out) override {
    std::array<uint8_t, kHead> head;
    Salt salt;
    if (out.empty() || file.Read(0, head) != kHead || !ReadHead(head, salt)) {
      return out.empty() ? std::optional<size_t>(0) : std::nullopt;
    }
    std::vector<uint8_t> raw(RoomFor(offset, out.size()));
    const std::optional<size_t> got =
        file.Read(kHead + offset / kBlock * kPlace, raw);
    Last last;
    return got ? ReadBlocks(Lock(leveldb_env::g_seal_key, salt),
                            offset / kBlock, base::span(raw).first(*got),
                            offset % kBlock, out, last)
               : std::nullopt;
  }
};

}

struct SealedOutput::Inside {
  Salt salt = {};
  std::optional<Lock> lock;
};

SealedOutput::SealedOutput(base::File file)
    : file_(std::move(file)), inside_(std::make_unique<Inside>()) {
  crypto::RandBytes(inside_->salt);
  inside_->lock.emplace(leveldb_env::g_seal_key, inside_->salt);
  good_ = file_.IsValid() && file_.WriteAtCurrentPosAndCheck(kMark) &&
          file_.WriteAtCurrentPosAndCheck(inside_->salt);
}

SealedOutput::~SealedOutput() = default;

void SealedOutput::Write(base::span<const uint8_t> data) {
  while (good_ && !data.empty()) {
    const size_t some = std::min(data.size(), kBlock - waiting_.size());
    waiting_.insert(waiting_.end(), data.begin(), data.begin() + some);
    data = data.subspan(some);
    if (waiting_.size() == kBlock) {
      Put();
    }
  }
}

bool SealedOutput::End(bool flush) {
  Put();
  good_ = good_ && file_.WriteAtCurrentPosAndCheck(batch_) &&
          (!flush || file_.Flush());
  file_.Close();
  return good_;
}

void SealedOutput::Put() {
  if (!good_ || waiting_.empty()) {
    return;
  }
  const auto size = base::U32ToLittleEndian(
      static_cast<uint32_t>(waiting_.size() + kTag));
  batch_.insert(batch_.end(), size.begin(), size.end());
  const size_t at = batch_.size();
  batch_.resize(at + waiting_.size() + kTag);
  inside_->lock->Close(blocks_++, waiting_, base::span(batch_).subspan(at));
  waiting_.clear();
  if (batch_.size() > (256u << 10)) {
    good_ = file_.WriteAtCurrentPosAndCheck(batch_);
    batch_.clear();
  }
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
