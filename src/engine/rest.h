#ifndef ENGINE_REST_H_
#define ENGINE_REST_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"

namespace base {
class CommandLine;
}

namespace content {
class NavigationController;
class RenderProcessHost;
class URLLoaderRequestInterceptor;
class WebContents;
}

namespace engine {

bool AllowRests(bool on);
void MarkRests(content::RenderProcessHost* process, base::CommandLine* line);
bool LendsRest();
bool WantsOther(content::RenderProcessHost* process);
void WriteRest(content::WebContents* contents,
               base::OnceCallback<void(bool ended)> done);
void WriteRests(std::vector<content::WebContents*> all, base::OnceClosure done);
void SweepRests(const std::vector<std::string>& names);
void EndRest(content::WebContents* contents);
bool Resting(content::WebContents* contents);
void LendRest(content::RenderProcessHost* process);
std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerRest(
    content::WebContents* contents);

}

#endif
