#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#include "base/allocator/early_zone_registration_apple.h"
#include "sandbox/mac/seatbelt_exec.h"

namespace {

bool g_closed = false;

__attribute__((constructor)) void Close(int argc, char** argv) {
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
    _exit(1);
  }
  g_closed = true;
}

}

extern "C" __attribute__((visibility("default"))) bool BoxClosed() {
  return g_closed;
}
