#ifndef ENGINE_CURVES_H_
#define ENGINE_CURVES_H_

#include <cstdint>
#include <span>
#include <vector>

namespace engine {

using Raws = std::span<const uint8_t>;

std::vector<uint8_t> SignPublic(Raws seed);
std::vector<uint8_t> Sign(Raws seed, Raws data);
bool Signed(Raws key, Raws mark, Raws data);
std::vector<uint8_t> BoxPublic(Raws seed);
std::vector<uint8_t> Wrap(Raws key);
std::vector<uint8_t> Unwrap(Raws seed, Raws start);

}

#endif
