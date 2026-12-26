#include "engine/squeeze.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/numerics/byte_conversions.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "engine/host.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "third_party/zstd/src/lib/zstd.h"

namespace content {
extern void (*g_squeeze)(mojo_base::BigBuffer,
                         bool,
                         base::OnceCallback<void(mojo_base::BigBuffer)>);
}

namespace engine {
namespace {

using mojo_base::BigBuffer;

constexpr std::array<uint8_t, 4> kMark = {0x89, 's', 'q', '1'};
constexpr size_t kHead = 8;
constexpr size_t kMost = 256u << 20;

BigBuffer Squeeze(BigBuffer data) {
  const std::vector<uint8_t> own = base::ToVector(base::span(data));
  std::vector<uint8_t> out(kHead + ZSTD_compressBound(own.size()));
  const size_t size = ZSTD_compress(out.data() + kHead, out.size() - kHead,
                                    own.data(), own.size(), 1);
  if (ZSTD_isError(size) || own.size() > kMost) {
    return BigBuffer();
  }
  base::span(out).first<4>().copy_from(kMark);
  base::span(out).subspan<4, 4>().copy_from(
      base::U32ToLittleEndian(static_cast<uint32_t>(own.size())));
  return BigBuffer(base::span(out).first(kHead + size));
}

BigBuffer Loosen(BigBuffer data) {
  const base::span<const uint8_t> in(data);
  if (in.size() < kHead || in.first<4>() != base::span(kMark)) {
    return data;
  }
  const size_t size = base::U32FromLittleEndian(in.subspan<4, 4>());
  if (size > kMost) {
    return BigBuffer();
  }
  BigBuffer out(size);
  const base::span<const uint8_t> rest = in.subspan(kHead);
  return ZSTD_decompress(out.data(), out.size(), rest.data(), rest.size()) ==
                 size
             ? std::move(out)
             : BigBuffer();
}

void Work(BigBuffer data, bool open, base::OnceCallback<void(BigBuffer)> done) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {open ? base::TaskPriority::USER_BLOCKING
            : base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(open ? &Loosen : &Squeeze, std::move(data)),
      std::move(done));
}

int64_t Room(int64_t most, int64_t part) {
  const std::optional<int64_t> free =
      base::SysInfo::AmountOfFreeDiskSpace(Folder());
  return free ? std::clamp<int64_t>(*free / part, 8 << 20, most)
              : most;
}

}

void SqueezeCode() {
  content::g_squeeze = &Work;
}

int64_t RoomForCode() {
  return Room(64 << 20, 200);
}

int64_t RoomForWeb() {
  return Room(256 << 20, 50);
}

}
