#include "engine/fetches.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/background_fetch_description.h"
#include "content/public/browser/background_fetch_response.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace engine {

Fetches::Fetches() = default;

Fetches::~Fetches() = default;

void Fetches::GetIconDisplaySize(GetIconDisplaySizeCallback callback) {
  std::move(callback).Run(gfx::Size());
}

void Fetches::CreateDownloadJob(
    base::WeakPtr<Client> client,
    std::unique_ptr<content::BackgroundFetchDescription> wish) {
  jobs_[wish->job_unique_id] = std::move(client);
}

void Fetches::DownloadUrl(
    const std::string& job,
    const std::string& id,
    const std::string& method,
    const GURL& url,
    network::mojom::CredentialsMode credentials,
    network::mojom::RequestMode mode,
    const net::NetworkTrafficAnnotationTag& tag,
    const net::HttpRequestHeaders& headers,
    bool body,
    scoped_refptr<network::SharedURLLoaderFactory> loader) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&Fetches::Fail, weak_.GetWeakPtr(), job, id, url));
}

void Fetches::Fail(const std::string& job,
                   const std::string& id,
                   const GURL& url) {
  auto found = jobs_.find(job);
  if (found != jobs_.end() && found->second) {
    found->second->OnDownloadComplete(
        job, id,
        std::make_unique<content::BackgroundFetchResult>(
            std::make_unique<content::BackgroundFetchResponse>(
                std::vector<GURL>{url}, nullptr),
            base::Time::Now(),
            content::BackgroundFetchResult::FailureReason::NETWORK));
  }
}

void Fetches::Abort(const std::string& job) {
  jobs_.erase(job);
}

void Fetches::MarkJobComplete(const std::string& job) {
  jobs_.erase(job);
}

void Fetches::UpdateUI(const std::string& job,
                       const std::optional<std::string>& title,
                       const std::optional<SkBitmap>& icon) {
  auto found = jobs_.find(job);
  if (found != jobs_.end() && found->second) {
    found->second->OnUIUpdated(job);
  }
}

}
