#include "engine/sent.h"

#include <utility>

namespace engine {

Sent::Sent() = default;
Sent::~Sent() = default;

uint64_t Sent::Add(uint32_t what, const Words& words) {
  all_.push_back(mojom::Call::New(++last_, what, words.Take()));
  return last_;
}

void Sent::Seen(uint64_t number) {
  while (!all_.empty() && all_.front()->number <= number) {
    all_.pop_front();
  }
}

std::vector<mojom::CallPtr> Sent::TakeAll() {
  std::vector<mojom::CallPtr> calls;
  for (mojom::CallPtr& one : all_) {
    calls.push_back(std::move(one));
  }
  all_.clear();
  return calls;
}

std::vector<mojom::CallPtr> Sent::Copies() const {
  std::vector<mojom::CallPtr> calls;
  for (const mojom::CallPtr& one : all_) {
    calls.push_back(mojom::Call::New(
        one->number, one->what,
        mojo_base::BigBuffer(base::span<const uint8_t>(one->words))));
  }
  return calls;
}

void Sent::Clear() {
  all_.clear();
  last_ = 0;
}

}
