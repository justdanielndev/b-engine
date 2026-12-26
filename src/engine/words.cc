#include "engine/words.h"

#include <map>
#include <utility>

#include "base/compiler_specific.h"
#include "base/no_destructor.h"
#include "engine/host.h"

namespace engine {

Words::Words() = default;
Words::Words(Words&&) = default;
Words& Words::operator=(Words&&) = default;
Words::~Words() = default;

void Words::Int(int64_t value) {
  pickle_.WriteInt64(value);
}

void Words::Real(double value) {
  pickle_.WriteDouble(value);
}

void Words::Text(EngineText text) {
  Text(text.bytes ? std::string_view(text.bytes, text.length)
                  : std::string_view());
}

void Words::Text(std::string_view text) {
  pickle_.WriteString(text);
}

void Words::Image(void* image) {
  Text(PackImage(image));
}

void Words::Tabs(const EngineTab* tabs, size_t count) {
  Int(static_cast<int64_t>(count));
  for (const EngineTab tab : UNSAFE_BUFFERS(base::span(tabs, count))) {
    Int(static_cast<int64_t>(tab));
  }
}

mojo_base::BigBuffer Words::Take() const {
  return mojo_base::BigBuffer(base::span<const uint8_t>(pickle_));
}

Reader::Reader() : at_(pickle_), good_(false) {}

Reader::Reader(base::span<const uint8_t> bytes)
    : pickle_(base::Pickle::WithData(bytes)), at_(pickle_) {}

Reader::Reader(Reader&& other)
    : pickle_(std::move(other.pickle_)), at_(pickle_), good_(other.good_) {}

Reader::~Reader() = default;

int64_t Reader::Int() {
  int64_t value = 0;
  good_ = good_ && at_.ReadInt64(&value);
  return good_ ? value : 0;
}

double Reader::Real() {
  double value = 0;
  good_ = good_ && at_.ReadDouble(&value);
  return good_ ? value : 0;
}

std::string Reader::Text() {
  std::string value;
  good_ = good_ && at_.ReadString(&value);
  return good_ ? value : std::string();
}

std::vector<EngineTab> Reader::Tabs() {
  std::vector<EngineTab> all;
  const int64_t count = Int();
  for (int64_t i = 0; good_ && i < count && i < 100000; ++i) {
    all.push_back(static_cast<EngineTab>(Int()));
  }
  return all;
}

Picture::Picture(Reader& read) : image_(UnpackImage(read.Text())) {}

Picture::~Picture() {
  DropImage(image_);
}

namespace {

std::map<uintptr_t, Later>& Tickets() {
  static base::NoDestructor<std::map<uintptr_t, Later>> all;
  return *all;
}

}

void* Ticket(Later later) {
  static uintptr_t last = 0;
  Tickets()[++last] = std::move(later);
  return reinterpret_cast<void*>(last);
}

void Finish(void* ticket, Words words) {
  auto found = Tickets().extract(reinterpret_cast<uintptr_t>(ticket));
  if (!found.empty() && found.mapped()) {
    std::move(found.mapped()).Run(std::move(words));
  }
}

}
