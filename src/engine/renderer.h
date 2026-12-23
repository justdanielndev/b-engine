#ifndef ENGINE_RENDERER_H_
#define ENGINE_RENDERER_H_

#include <memory>

namespace content {
class ContentRendererClient;
class ContentUtilityClient;
}

namespace engine {

std::unique_ptr<content::ContentRendererClient> MakeRenderer();
std::unique_ptr<content::ContentUtilityClient> MakeUtility();

}

#endif
