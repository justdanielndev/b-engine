#ifndef ENGINE_VISITED_H_
#define ENGINE_VISITED_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "components/visitedlink/browser/visitedlink_delegate.h"

namespace content {
class BrowserContext;
class NavigationHandle;
}

namespace visitedlink {
class PartitionedVisitedLinkWriter;
struct VisitedLink;
}

namespace engine {

class Visited : public visitedlink::VisitedLinkDelegate {
 public:
  explicit Visited(content::BrowserContext* context);
  Visited(const Visited&) = delete;
  Visited& operator=(const Visited&) = delete;
  ~Visited() override;

  void Committing(content::NavigationHandle* handle);
  void Committed(content::NavigationHandle* handle);
  void Add(const visitedlink::VisitedLink& link);
  void Clear();

 private:
  void RebuildTable(const scoped_refptr<URLEnumerator>& list) override;
  void BuildVisitedLinkTable(
      const scoped_refptr<VisitedLinkEnumerator>& list) override;

  std::unique_ptr<visitedlink::PartitionedVisitedLinkWriter> writer_;
};

}

#endif
