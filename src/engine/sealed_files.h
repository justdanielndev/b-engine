#ifndef ENGINE_SEALED_FILES_H_
#define ENGINE_SEALED_FILES_H_

#include <stdint.h>

#include "base/containers/span.h"

namespace engine {

void SealFiles(base::span<const uint8_t, 32> key);
void OfferSeal();

}

#endif
