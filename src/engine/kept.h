#ifndef ENGINE_KEPT_H_
#define ENGINE_KEPT_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace base {
class FilePath;
}

namespace engine {

std::optional<std::vector<uint8_t>> ReadPlain(const base::FilePath& file,
                                              int64_t most);
std::string ReadKept(const base::FilePath& file,
                     const std::vector<uint8_t>& key);
void WriteKept(const base::FilePath& file,
               const std::vector<uint8_t>& key,
               const std::string& text);
bool IsWithin(std::string_view host, std::string_view domain);

}

#endif
