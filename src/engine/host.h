#ifndef ENGINE_HOST_H_
#define ENGINE_HOST_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "engine/engine.h"

class SkBitmap;

namespace content {
class EyeDropper;
class EyeDropperListener;
class WebContents;
class WebContentsViewDelegate;
}

namespace input {
struct NativeWebKeyboardEvent;
}

namespace engine {

inline constexpr std::string_view kLater = "later";

using Answer = base::OnceCallback<void(bool yes, const std::string& text)>;
using Trial = base::RepeatingCallback<void(const std::string& text)>;
using Reply = base::OnceCallback<void(std::vector<uint8_t> key,
                                      std::vector<uint8_t> data)>;

bool SetHost(const EngineHost* host);
const EngineHost& Host();
const base::FilePath& Folder();
const std::string& Languages();
const std::vector<uint8_t>& FileKey();

std::string_view View(EngineText text);
std::vector<uint8_t> Bytes(EngineText text);
EngineText Text(std::string_view text);
std::string Joined(const std::vector<std::string>& parts);
bool IsMemory(std::string_view name);

EngineRequest NextRequest();
EngineRequest Ask(EngineTab tab,
                  EngineQuestion question,
                  std::string_view site,
                  std::string_view detail,
                  Answer answer);
EngineRequest Expect(EngineTab tab, Reply reply);
void AskAll();
void Update(EngineRequest request, std::string_view detail);
void Heed(EngineRequest request, Trial trial);
void Forget(EngineRequest request);
void ForgetQuestions(EngineTab tab);
void LeaveQuestions(EngineTab tab);
void LeaveDialogs(EngineTab tab);
void LeaveReplies();

struct Paper {
  double width;
  double height;
  double top;
  double bottom;
  double left;
  double right;
};

void* NativeView(EngineTab tab);
Paper GetPaper();
bool PassKey(EngineTab tab,
             content::WebContents* contents,
             const input::NativeWebKeyboardEvent& event);
bool HoldsKeys(void* view);
bool Reserved(const std::string& keys, bool fullscreen);
void ShowView(content::WebContents* contents);
void DropView(content::WebContents* contents);
void GiveShot(void* context, EngineShotDone done, const SkBitmap& bitmap);
void GiveSnap(void* context,
              EngineSnapDone done,
              const SkBitmap& bitmap,
              const std::string& about);
bool ChipPlaysAv1();
std::unique_ptr<content::EyeDropper> MakeDropper(
    content::EyeDropperListener* listener);
std::unique_ptr<content::WebContentsViewDelegate> MakeViewDelegate(
    content::WebContents* contents);
void QuitLoop();

}

#endif
