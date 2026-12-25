#ifndef ENGINE_PEEK_H_
#define ENGINE_PEEK_H_

namespace content {
class RenderFrame;
}

namespace blink {
class WebElement;
class WebNode;
}

namespace engine {

void AddPeek(content::RenderFrame* frame);
void NotePress(content::RenderFrame* frame, const blink::WebNode& node);
void NoteEdit(content::RenderFrame* frame, const blink::WebElement& element);

}

#endif
