#ifndef ENGINE_FETCHES_H_
#define ENGINE_FETCHES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "content/public/browser/background_fetch_delegate.h"

namespace engine {

class Fetches : public content::BackgroundFetchDelegate {
 public:
  Fetches();
  ~Fetches() override;

  void GetIconDisplaySize(GetIconDisplaySizeCallback callback) override;
  void CreateDownloadJob(
      base::WeakPtr<Client> client,
      std::unique_ptr<content::BackgroundFetchDescription> wish) override;
  void DownloadUrl(const std::string& job,
                   const std::string& id,
                   const std::string& method,
                   const GURL& url,
                   network::mojom::CredentialsMode credentials,
                   network::mojom::RequestMode mode,
                   const net::NetworkTrafficAnnotationTag& tag,
                   const net::HttpRequestHeaders& headers,
                   bool body,
                   scoped_refptr<network::SharedURLLoaderFactory> loader)
      override;
  void Abort(const std::string& job) override;
  void MarkJobComplete(const std::string& job) override;
  void UpdateUI(const std::string& job,
                const std::optional<std::string>& title,
                const std::optional<SkBitmap>& icon) override;

 private:
  void Fail(const std::string& job, const std::string& id, const GURL& url);

  base::WeakPtr<Client> client_;
  std::map<std::string, base::WeakPtr<Client>> jobs_;
  base::WeakPtrFactory<Fetches> weak_{this};
};

}

#endif
