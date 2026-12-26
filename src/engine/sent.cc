#include "engine/sent.h"

#include <utility>

#include "base/containers/to_vector.h"

namespace engine {

Sent::Sent() = default;
Sent::~Sent() = default;

uint64_t Sent::Add(uint32_t what, const Words& words) {
  const mojo_base::BigBuffer raw = words.Take();
  all_.push_back({++last_, what, base::ToVector(base::span(raw))});
  return last_;
}

void Sent::Seen(uint64_t number) {
  while (!all_.empty() && all_.front().number <= number) {
    all_.pop_front();
  }
}

std::vector<mojom::CallPtr> Sent::TakeAll() {
  std::vector<mojom::CallPtr> calls;
  for (const One& one : std::exchange(all_, {})) {
    calls.push_back(mojom::Call::New(one.number, one.what,
                                     mojo_base::BigBuffer(one.words)));
  }
  return calls;
}

void Sent::Clear() {
  all_.clear();
  last_ = 0;
}

}
