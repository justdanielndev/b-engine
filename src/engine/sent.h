#ifndef ENGINE_SENT_H_
#define ENGINE_SENT_H_

#include <cstdint>
#include <deque>
#include <vector>

#include "engine/link.mojom.h"
#include "engine/words.h"

namespace engine {

class Sent {
 public:
  Sent();
  ~Sent();

  uint64_t Add(uint32_t what, const Words& words);
  void Seen(uint64_t number);
  std::vector<mojom::CallPtr> TakeAll();
  std::vector<mojom::CallPtr> Copies() const;
  void Clear();

 private:
  std::deque<mojom::CallPtr> all_;
  uint64_t last_ = 0;
};

}

#endif
