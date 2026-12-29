#ifndef ENGINE_BACK_H_
#define ENGINE_BACK_H_

#include <cstdint>

#include "base/files/file_path.h"
#include "engine/engine.h"
#include "engine/words.h"
#include "third_party/skia/include/core/SkBitmap.h"

namespace engine {

bool Told(int milliseconds);
bool ReadStart(EngineHost& host);
bool InBack();

struct Holder {
  int engine = 0;
  int app = 0;
};
Holder HolderOf(const base::FilePath& folder);

void OpenBack();
void Tell(uint32_t what, Words words);
bool Hook(uint32_t what, Words words);
void TellFacts(EngineTab tab, uint32_t changes);
void TellShot(EngineTab tab, const SkBitmap& bitmap);
void Dispatch(uint32_t what, Reader& in, Words& out, Later later);
EngineHost MakeBackHost();
void RunRaw(const std::string& text);
void AttachView(EngineTab tab, uint64_t place, int width, int height);
void PlaceView(EngineTab tab, int width, int height);
void DetachViews();

}

#endif
