#include "engine/kept.h"

#include <sys/stat.h>

#include <optional>

#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/strings/string_view_util.h"
#include "crypto/aead.h"
#include "crypto/random.h"

namespace engine {
namespace {

constexpr int64_t kLargest = 1 << 20;
constexpr size_t kNonce = 12;

}

std::optional<std::vector<uint8_t>> ReadPlain(const base::FilePath& file,
                                              int64_t most) {
  struct stat info;
  if (lstat(file.value().c_str(), &info) || !S_ISREG(info.st_mode) ||
      info.st_size > most) {
    return std::nullopt;
  }
  return base::ReadFileToBytes(file);
}

std::string ReadKept(const base::FilePath& file,
                     const std::vector<uint8_t>& key) {
  const std::optional<std::vector<uint8_t>> all = ReadPlain(file, kLargest);
  if (!all || all->size() < kNonce) {
    return std::string();
  }
  const auto [nonce, rest] = base::span(*all).split_at(kNonce);
  const std::optional<std::vector<uint8_t>> text = crypto::aead::Open(
      crypto::aead::AES_256_GCM_SIV, key, rest, nonce, {});
  return text ? std::string(base::as_string_view(*text)) : std::string();
}

void WriteKept(const base::FilePath& file,
               const std::vector<uint8_t>& key,
               const std::string& text) {
  std::vector<uint8_t> all(kNonce);
  crypto::RandBytes(all);
  const std::vector<uint8_t> sealed =
      crypto::aead::Seal(crypto::aead::AES_256_GCM_SIV, key,
                         base::as_byte_span(text), all, {});
  all.insert(all.end(), sealed.begin(), sealed.end());
  base::ImportantFileWriter::WriteFileAtomically(file,
                                                 base::as_string_view(all));
}

bool IsWithin(std::string_view host, std::string_view domain) {
  return domain.empty() || host == domain ||
         (host.size() > domain.size() && host.ends_with(domain) &&
          host[host.size() - domain.size() - 1] == '.');
}

}
