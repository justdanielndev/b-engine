#ifndef ENGINE_SPELLER_H_
#define ENGINE_SPELLER_H_

#include <string>
#include <vector>

#include "components/spellcheck/common/spellcheck.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace engine {

void SetSpelling(bool on);
std::vector<std::u16string> Corrections(const std::u16string& word);
void BindSpeller(
    mojo::PendingReceiver<spellcheck::mojom::SpellCheckHost> receiver);

}

#endif
