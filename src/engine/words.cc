#include "engine/words.h"

#include <map>
#include <utility>

#include "base/compiler_specific.h"
#include "base/containers/to_vector.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/string_view_util.h"
#include "engine/host.h"

namespace engine {

Words::Words() = default;
Words::Words(Words&&) = default;
Words& Words::operator=(Words&&) = default;
Words::~Words() = default;

void Words::Int(int64_t value) {
  bytes_.append_range(base::I64ToLittleEndian(value));
}

void Words::Real(double value) {
  bytes_.append_range(base::DoubleToLittleEndian(value));
}

void Words::Text(EngineText text) {
  Text(text.bytes ? std::string_view(text.bytes, text.length)
                  : std::string_view());
}

void Words::Text(std::string_view text) {
  Int(static_cast<int64_t>(text.size()));
  bytes_.append_range(base::as_byte_span(text));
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

Words Words::Copy() const {
  Words copy;
  copy.bytes_ = bytes_;
  return copy;
}

mojo_base::BigBuffer Words::Take() const {
  return mojo_base::BigBuffer(base::span<const uint8_t>(bytes_));
}

Reader::Reader() : good_(false) {}

Reader::Reader(base::span<const uint8_t> bytes)
    : bytes_(base::ToVector(bytes)) {}

Reader::Reader(Reader&&) = default;
Reader& Reader::operator=(Reader&&) = default;
Reader::~Reader() = default;

base::span<const uint8_t> Reader::Next(size_t size) {
  if (!good_ || size > bytes_.size() - at_) {
    good_ = false;
    return {};
  }
  const base::span<const uint8_t> part = base::span(bytes_).subspan(at_, size);
  at_ += size;
  return part;
}

int64_t Reader::Int() {
  const base::span<const uint8_t> part = Next(8);
  return part.size() == 8 ? base::I64FromLittleEndian(part.first<8>()) : 0;
}

double Reader::Real() {
  const base::span<const uint8_t> part = Next(8);
  return part.size() == 8 ? base::DoubleFromLittleEndian(part.first<8>()) : 0;
}

std::string Reader::Text() {
  const int64_t size = Int();
  if (size < 0) {
    good_ = false;
    return std::string();
  }
  return std::string(base::as_string_view(Next(static_cast<size_t>(size))));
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
