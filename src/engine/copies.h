#ifndef ENGINE_COPIES_H_
#define ENGINE_COPIES_H_

namespace content {
class RenderFrame;
}

namespace engine {

void AddCopies(content::RenderFrame* frame);
void DrawCopies(content::RenderFrame* frame);

}

#endif
