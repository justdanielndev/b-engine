#include <stdlib.h>

extern "C" bool BoxClosed();
extern "C" int EngineChild(int argc, const char** argv);

int main(int argc, const char** argv) {
  if (!BoxClosed()) {
    abort();
  }
  exit(EngineChild(argc, argv));
}
