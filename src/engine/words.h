#ifndef ENGINE_WORDS_H_
#define ENGINE_WORDS_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "engine/engine.h"
#include "mojo/public/cpp/base/big_buffer.h"

namespace engine {

class Words {
 public:
  Words();
  Words(Words&&);
  Words& operator=(Words&&);
  ~Words();

  void Int(int64_t value);
  void Real(double value);
  void Text(EngineText text);
  void Text(std::string_view text);
  void Image(void* image);
  void Tabs(const EngineTab* tabs, size_t count);
  mojo_base::BigBuffer Take() const;
  Words Copy() const;
  const std::vector<uint8_t>& bytes() const { return bytes_; }

 private:
  std::vector<uint8_t> bytes_;
};

class Reader {
 public:
  Reader();
  explicit Reader(base::span<const uint8_t> bytes);
  Reader(Reader&&);
  Reader& operator=(Reader&&);
  ~Reader();

  int64_t Int();
  double Real();
  std::string Text();
  std::vector<EngineTab> Tabs();
  bool good() const { return good_; }

 private:
  base::span<const uint8_t> Next(size_t size);

  std::vector<uint8_t> bytes_;
  size_t at_ = 0;
  bool good_ = true;
};

class Picture {
 public:
  explicit Picture(Reader& read);
  Picture(const Picture&) = delete;
  Picture& operator=(const Picture&) = delete;
  ~Picture();

  void* get() const { return image_; }

 private:
  void* image_ = nullptr;
};

std::string PackImage(void* image);
void* UnpackImage(const std::string& packed);
void* ImageFrom(int width, int height, base::span<const uint8_t> pixels);
void DropImage(void* image);

using Later = base::OnceCallback<void(Words)>;
void* Ticket(Later later);
void Finish(void* ticket, Words words);

}

#endif
