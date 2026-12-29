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

enum class Rested { kNot, kOver, kGone };

bool AllowRests(bool on);
void MarkRests(content::RenderProcessHost* process, base::CommandLine* line);
bool ChoosesRest();
bool IsTaken(content::RenderProcessHost* process);
bool WantsOther(content::RenderProcessHost* process);
void WriteRest(content::WebContents* contents,
               base::OnceCallback<void(Rested)> done);
void WriteRests(std::vector<content::WebContents*> all, base::OnceClosure done);
void SweepRests(const std::vector<std::string>& names);
void ForgetRests(const std::string& domain);
void EndRest(content::WebContents* contents);
bool Resting(content::WebContents* contents);
void LendRest(content::RenderProcessHost* process);
std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerRest(
    content::WebContents* contents);

}

#endif
