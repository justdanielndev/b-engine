#ifndef ENGINE_AHEAD_H_
#define ENGINE_AHEAD_H_

#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/timer/timer.h"
#include "components/network_hints/common/network_hints.mojom.h"
#include "content/public/browser/anchor_element_preconnect_delegate.h"
#include "content/public/browser/prefetch_service_delegate.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "url/gurl.h"

namespace content {
class PrerenderHandle;
class RenderFrameHost;
class WebContents;
}

namespace engine {

void AllowAhead(bool on);
bool AheadAllowed();
void BindHints(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<network_hints::mojom::NetworkHintsHandler> receiver);
std::unique_ptr<content::AnchorElementPreconnectDelegate> MakeAhead(
    content::RenderFrameHost& frame);
std::unique_ptr<content::PrefetchServiceDelegate> MakePrefetches(
    std::string languages);

class Ahead {
 public:
  explicit Ahead(content::WebContents* contents);
  ~Ahead();

  void Hover(const GURL& url);
  void Expect(const GURL& url, bool load);
  void Arrived();

 private:
  const raw_ptr<content::WebContents> contents_;
  base::OneShotTimer timer_;
  GURL expected_;
  std::unique_ptr<content::PrerenderHandle> loaded_;
};

}

#endif
