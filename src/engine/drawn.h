#ifndef ENGINE_DRAWN_H_
#define ENGINE_DRAWN_H_

#include <stdint.h>

#include <atomic>

namespace engine {

enum class Kind { kDrawing, kWorker, kLoad, kLine };

template <Kind kind>
class Counted {
 public:
  Counted() { all_.fetch_add(1, std::memory_order_relaxed); }
  Counted(const Counted&) = delete;
  Counted& operator=(const Counted&) = delete;
  ~Counted() { all_.fetch_sub(1, std::memory_order_relaxed); }

  static uint32_t All() { return all_.load(std::memory_order_relaxed); }

 private:
  static inline std::atomic<uint32_t> all_ = 0;
};

using LetGo = void (*)();

inline std::atomic<LetGo> g_canvases_let_go = nullptr;
inline std::atomic<LetGo> g_films_let_go = nullptr;

using Drawing = Counted<Kind::kDrawing>;
using Worker = Counted<Kind::kWorker>;
using Load = Counted<Kind::kLoad>;
using Line = Counted<Kind::kLine>;

}

#endif
