#ifndef V8_DEBUG_COURSE_H_
#define V8_DEBUG_COURSE_H_

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/common/globals.h"

namespace v8::internal {

class Isolate;
class String;

struct CourseState {
  uint32_t at = 0;
  uint32_t mask = 0xffffffff;
  uint32_t level = 0;
  uint32_t copies = 0;
  uint32_t skipped = 0;
  uint32_t text = 0;
  uint32_t values = 0;
  uint32_t* ring = nullptr;
  double turned = 0;
  double dropped = 0;
  bool on = false;
  bool ever = false;

  ~CourseState() { delete[] ring; }
};

class Course final {
 public:
  enum Kind : int {
    kEnter = 0,
    kMore = 4,
    kRight = 5,
    kCase = 6,
    kReturn = 7,
    kYes = 8,
    kNo = 9,
    kResume = 10,
    kPause = 11,
    kCatch = 12,
    kNote = 13,
    kNoteEnd = 14,
    kGap = 15,
  };

  static constexpr int kWords = 4;
  static constexpr int kValues = 3;
  static constexpr int kValueBits = 15;
  static constexpr int kCopyBits = 14;
  static constexpr int kCopySlots = 8;
  static constexpr int kCopyFields = 6;
  static constexpr uint32_t kNotKept = 0xffffffff;
  static constexpr int kLongText = 1 << 16;
  static constexpr int kSomeText = 1 << 8;
  static constexpr uint32_t kTextLimit = 1 << 24;

  static int Code(int position, Kind kind, int add = 0) {
    return (position & 0x3ffffff) << 4 | (kind + add);
  }

  static double Event(int script, int code) {
    return static_cast<double>(
        uint64_t{1} << 52 |
        uint64_t{static_cast<uint32_t>(script) & 0x3fffff} << 30 |
        static_cast<uint32_t>(code));
  }

  static void Turn(Isolate* isolate, bool on);
  static void Slow(Isolate* isolate);
  static void Fresh(Isolate* isolate);
  static void Note(Isolate* isolate, const char* text, bool begin);
  static std::string Of(Isolate* isolate,
                        uint32_t at,
                        const std::vector<std::pair<int, int>>& frames);

 private:
  static void Discard(Isolate* isolate);
};

}

#endif
