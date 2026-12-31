#ifndef ENGINE_REST_H_
#define ENGINE_REST_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/time/time.h"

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
bool IsParting(content::RenderProcessHost* process);
void WriteRest(content::WebContents* contents,
               base::OnceCallback<void(Rested)> done);
void WriteRests(std::vector<content::WebContents*> all, base::OnceClosure done);
void SweepRests(const std::vector<std::string>& names);
void ForgetRests(const std::string& domain);
void WatchRest(content::WebContents* contents);
void ArriveRest(content::WebContents* contents);
void ForgetRest(content::WebContents* contents);
void DateRest(content::WebContents* contents,
              base::OnceCallback<void(base::Time)> done);
int RefusedRest(content::WebContents* contents);
bool AnewRest(content::WebContents* contents);
void EndRest(content::WebContents* contents);
bool Resting(content::WebContents* contents);
void LendRest(content::RenderProcessHost* process);
std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerRest(
    content::WebContents* contents);

}

#endif
