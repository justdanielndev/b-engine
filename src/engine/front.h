#ifndef ENGINE_FRONT_H_
#define ENGINE_FRONT_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/process/process.h"
#include "build/build_config.h"
#include "base/functional/callback.h"
#include "engine/engine.h"
#include "engine/words.h"

#if BUILDFLAG(IS_MAC)
#include <IOSurface/IOSurfaceRef.h>

#include "base/apple/scoped_cftyperef.h"
#include "components/remote_cocoa/common/application.mojom.h"
#include "mojo/public/cpp/bindings/pending_associated_remote.h"
#include "mojo/public/cpp/platform/platform_handle.h"
#endif

class SkBitmap;

namespace engine {

inline constexpr char kBack[] = "back";
inline constexpr char kLink[] = "link";
inline constexpr uint32_t kRaw = 1u << 30;
inline constexpr uint32_t kFacts = kRaw + 1;
inline constexpr uint32_t kAttach = kRaw + 2;
inline constexpr uint32_t kPlace = kRaw + 3;
inline constexpr uint32_t kKey = kRaw + 4;
inline constexpr uint32_t kFloat = kRaw + 5;
inline constexpr uint32_t kFloatSize = kRaw + 6;
inline constexpr uint32_t kVoice = kRaw + 7;
inline constexpr uint32_t kPane = kRaw + 8;
inline constexpr uint32_t kPaneHere = kRaw + 9;
inline constexpr uint32_t kEars = kRaw + 10;
inline constexpr uint32_t kEarsHere = kRaw + 11;

bool InFront();
void Warm();
void Cool();
void StartEarly();
int RunFront(int argc, const char** argv);
void QuitFront();
void Send(uint32_t what, Words words);
void SendSurely(uint32_t what, Words words);
void Closed(EngineTab tab);
bool WasClosed(EngineTab tab);
Reader AskBack(uint32_t what, Words words);
void SendLater(uint32_t what, Words words, base::OnceCallback<void(Reader)> done);
std::string AskText(uint32_t what, Words words, bool keep);
bool KnownState(EngineTab tab, uint32_t& state);
bool FillsScreen(EngineTab tab);
bool KnownText(EngineTab tab, uint32_t what, std::string& text);
bool Deliver(uint32_t what, Reader& in);
void GiveShot(EngineTab tab, void* context, EngineShotDone done);
void Keep(uint32_t what,
          const Words& key,
          const Words& words,
          bool first,
          int32_t seconds = 0);

std::string LinkName();
std::vector<uint8_t> Proof(std::string_view who,
                              base::span<const uint8_t> one,
                              base::span<const uint8_t> other);
uint32_t LinkVersion();
#if BUILDFLAG(IS_MAC)
base::apple::ScopedCFTypeRef<IOSurfaceRef> SurfaceFrom(
    mojo::PlatformHandle handle);
mojo::PlatformHandle SurfacePort(const SkBitmap& bitmap);
#endif

base::FilePath BackProgram();
base::FilePath ProgramIn(const base::FilePath& folder);
EngineRenewal RenewFront(const base::FilePath& folder, bool now);
bool Trusted(int pid);
base::Process SpawnHalted(const base::CommandLine& line, int in);
bool LetGo(int pid);
bool TrustedAt(const base::FilePath& program);
bool RenewedFront();
void PrepareFront();
void BeginFront();
void DeliverRaw(const std::string& text);
void* Floating(EngineTab tab);
void* FrontView(EngineTab tab);
void DropPlace(EngineTab tab);
std::vector<EngineTab> DropPlaces();
#if BUILDFLAG(IS_MAC)
void SayEars();
#endif
void TakeNative(uint32_t what, Reader& in);
bool FocusHere(EngineTab tab);
#if BUILDFLAG(IS_MAC)
void HoldFocus(EngineTab tab);
bool MakeFrontApplication();
bool FindBundles(int up);
mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application> GiveCocoa();
void TakeCocoa(
    mojo::PendingAssociatedRemote<remote_cocoa::mojom::Application> remote);
#endif

}

#endif
