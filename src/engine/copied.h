#ifndef ENGINE_COPIED_H_
#define ENGINE_COPIED_H_

namespace content {
class ClipboardEndpoint;
struct ClipboardPasteData;
}

namespace engine {

void LookAtCopy(const content::ClipboardEndpoint& source,
                const content::ClipboardPasteData& data);

}

#endif
