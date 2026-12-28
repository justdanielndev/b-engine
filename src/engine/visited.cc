#include "engine/visited.h"

#include <optional>
#include <set>
#include <string>

#include "components/visitedlink/browser/partitioned_visitedlink_writer.h"
#include "components/visitedlink/core/visited_link.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/profile.h"
#include "engine/roads.h"
#include "net/base/schemeful_site.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

using visitedlink::VisitedLink;

net::SchemefulSite Around(content::NavigationHandle* handle,
                          const url::Origin& from) {
  if (handle->GetInitiatorFrameToken()) {
    content::RenderFrameHost* frame = content::RenderFrameHost::FromFrameToken(
        content::GlobalRenderFrameHostToken(handle->GetInitiatorProcessId(),
                                            *handle->GetInitiatorFrameToken()));
    if (frame && frame->GetLastCommittedOrigin() == from) {
      return net::SchemefulSite(
          frame->GetOutermostMainFrame()->GetLastCommittedOrigin());
    }
  }
  return net::SchemefulSite(from);
}

}

Visited::Visited(content::BrowserContext* context)
    : writer_(std::make_unique<visitedlink::PartitionedVisitedLinkWriter>(
          context, this)) {
  writer_->Init();
}

Visited::~Visited() = default;

void Visited::Committing(content::NavigationHandle* handle) {
  const std::optional<url::Origin> origin = handle->GetOriginToCommit();
  if (origin && !origin->opaque()) {
    if (const auto salt = writer_->GetOrAddOriginSalt(*origin)) {
      handle->SetVisitedLinkSalt(*salt);
    }
  }
}

void Visited::Committed(content::NavigationHandle* handle) {
  if (!handle->HasCommitted() || handle->IsErrorPage() ||
      handle->GetRenderFrameHost()->IsInLifecycleState(
          content::RenderFrameHost::LifecycleState::kPrerendering) ||
      !handle->ShouldUpdateHistory() ||
      !handle->GetURL().SchemeIsHTTPOrHTTPS()) {
    return;
  }
  const GURL& url = handle->GetURL();
  std::set<VisitedLink> links;
  if (handle->IsInPrimaryMainFrame()) {
    const url::Origin own = url::Origin::Create(url);
    links.insert({url, net::SchemefulSite(own), own});
  }
  const std::optional<url::Origin>& from = handle->GetInitiatorOrigin();
  if (from && !from->opaque()) {
    links.insert({handle->GetRedirectChain().empty()
                      ? url
                      : handle->GetRedirectChain().front(),
                  Around(handle, *from), *from});
  }
  for (const VisitedLink& link : links) {
    if (link.IsValid()) {
      Add(link);
      const std::string site = link.top_level_site.Serialize();
      const std::string frame = link.frame_origin.Serialize();
      Host().visited(Text(link.link_url.spec()), Text(site), Text(frame),
                     Text(url.spec()));
    }
  }
}

void Visited::Add(const VisitedLink& link) {
  writer_->AddVisitedLink(link);
  if (const std::optional<VisitedLink> own = link.MaybeCreateSelfLink()) {
    writer_->AddVisitedLink(*own);
  }
}

void Visited::Clear() {
  writer_->DeleteAllVisitedLinks();
}

void Visited::RebuildTable(const scoped_refptr<URLEnumerator>& list) {
  list->OnComplete(true);
}

void Visited::BuildVisitedLinkTable(
    const scoped_refptr<VisitedLinkEnumerator>& list) {
  list->OnVisitedLinkComplete(true);
}

}

void EngineVisited(EngineText link, EngineText site, EngineText frame) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto* profile =
      static_cast<engine::Profile*>(engine::Client::Get()->profile(false));
  const visitedlink::VisitedLink visit = {
      GURL(engine::View(link)),
      net::SchemefulSite(GURL(engine::View(site))),
      url::Origin::Create(GURL(engine::View(frame)))};
  if (profile && visit.IsValid()) {
    profile->visited()->Add(visit);
  }
}

void EngineForgetVisits() {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto* profile =
      static_cast<engine::Profile*>(engine::Client::Get()->profile(false));
  if (profile) {
    profile->visited()->Clear();
  }
  engine::ForgetRoads("", base::Time());
}
