#ifndef ENGINE_SEALED_FILES_H_
#define ENGINE_SEALED_FILES_H_

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file.h"

namespace engine {

class SealedOutput {
 public:
  explicit SealedOutput(base::File file);
  ~SealedOutput();

  void Write(base::span<const uint8_t> data);
  bool End(bool flush);

 private:
  struct Inside;

  void Put();

  base::File file_;
  std::unique_ptr<Inside> inside_;
  std::vector<uint8_t> waiting_;
  std::vector<uint8_t> batch_;
  uint64_t blocks_ = 0;
  bool good_ = false;
};

void SealFiles(base::span<const uint8_t, 32> key);
void SealBlobs();
void OfferSeal();

}

#endif
