#ifndef ENGINE_REST_LENT_H_
#define ENGINE_REST_LENT_H_

#include <map>
#include <set>
#include <string>
#include <utility>

#include "base/memory/read_only_shared_memory_region.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "content/public/browser/frame_tree_node_id.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "url/gurl.h"

namespace content {
class RenderFrameHost;
class RenderProcessHost;
}

namespace engine {

struct Lending {
  base::Lock lock;
  std::map<int, base::ReadOnlySharedMemoryRegion> all;
};

inline Lending& Lends() {
  static base::NoDestructor<Lending> lending;
  return *lending;
}

using Hold = bool (*)(content::RenderFrameHost*);
inline Hold& Holding() {
  static Hold hold = nullptr;
  return hold;
}

using Replies = content::URLLoaderRequestInterceptor::RequestHandler (*)(
    content::FrameTreeNodeId,
    const GURL&);
inline Replies& Answering() {
  static Replies answer = nullptr;
  return answer;
}

inline std::set<int>& Given() {
  static base::NoDestructor<std::set<int>> all;
  return *all;
}

std::string LockOf(content::RenderProcessHost* process);
std::string GoingTo(content::RenderFrameHost* frame);
bool Moves(content::RenderFrameHost* frame);

inline int& Choosing() {
  static int frame = -1;
  return frame;
}

inline void Lend(int process, base::ReadOnlySharedMemoryRegion region) {
  base::AutoLock lock(Lends().lock);
  Lends().all.insert_or_assign(process, std::move(region));
}

inline base::ReadOnlySharedMemoryRegion Lent(int process) {
  base::AutoLock lock(Lends().lock);
  auto node = Lends().all.extract(process);
  return node.empty() ? base::ReadOnlySharedMemoryRegion()
                      : std::move(node.mapped());
}

}

#endif
