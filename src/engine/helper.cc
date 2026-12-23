#include <dlfcn.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdlib.h>

#include <string>

#include "base/allocator/early_zone_registration_apple.h"
#include "sandbox/mac/seatbelt_exec.h"

int main(int argc, char* argv[]) {
  partition_alloc::EarlyMallocZoneRegistration();
  char raw[PATH_MAX];
  char path[PATH_MAX];
  uint32_t size = sizeof(raw);
  if (_NSGetExecutablePath(raw, &size) != 0 || !realpath(raw, path)) {
    abort();
  }
  auto seatbelt =
      sandbox::SeatbeltExecServer::CreateFromArguments(path, argc, argv);
  if (seatbelt.sandbox_required &&
      (!seatbelt.server || !seatbelt.server->InitializeSandbox())) {
    abort();
  }
  std::string framework(path);
  for (int i = 0; i < 5; ++i) {
    framework.resize(framework.rfind('/'));
  }
  framework += "/Engine";
  void* library =
      dlopen(framework.c_str(), RTLD_LAZY | RTLD_LOCAL | RTLD_FIRST);
  if (!library) {
    abort();
  }
  auto child =
      reinterpret_cast<int (*)(int, char**)>(dlsym(library, "EngineChild"));
  if (!child) {
    abort();
  }
  exit(child(argc, argv));
}
