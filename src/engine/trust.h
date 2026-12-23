#ifndef ENGINE_TRUST_H_
#define ENGINE_TRUST_H_

#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "base/functional/callback.h"
#include "content/public/browser/certificate_request_result_type.h"
#include "content/public/browser/ssl_host_state_delegate.h"
#include "net/ssl/client_cert_identity.h"

namespace content {
class ClientCertificateDelegate;
class WebContents;
}

namespace net {
class ClientCertStore;
class SSLCertRequestInfo;
class SSLInfo;
}

namespace engine {

class Trust : public content::SSLHostStateDelegate {
 public:
  Trust();
  ~Trust() override;

  void AllowCert(const std::string& host,
                 const net::X509Certificate& cert,
                 net::Error error,
                 content::StoragePartition* partition) override;
  void Clear(base::RepeatingCallback<bool(const std::string&)> match) override;
  CertJudgment QueryPolicy(const std::string& host,
                           const net::X509Certificate& cert,
                           net::Error error,
                           content::StoragePartition* partition) override;
  void HostRanInsecureContent(const std::string& host,
                              InsecureContentType type) override;
  bool DidHostRunInsecureContent(const std::string& host,
                                 InsecureContentType type) override;
  void AllowHttpForHost(const std::string& host,
                        content::StoragePartition* partition) override;
  bool IsHttpAllowedForHost(const std::string& host,
                            content::StoragePartition* partition) override;
  void RevokeUserAllowExceptions(const std::string& host) override;
  void SetHttpsEnforcementForHost(
      const std::string& host,
      bool enforce,
      content::StoragePartition* partition) override;
  bool IsHttpsEnforcedForUrl(const GURL& url,
                             content::StoragePartition* partition) override;
  bool HasAllowException(const std::string& host,
                         content::StoragePartition* partition) override;
  bool HasAllowExceptionForAnyHost(
      content::StoragePartition* partition) override;

 private:
  std::set<std::tuple<std::string, std::string, int>> certificates_;
  std::set<std::pair<std::string, InsecureContentType>> tainted_;
  std::set<std::string> plain_;
};

void AskTrust(
    content::WebContents* contents,
    int error,
    const net::SSLInfo& info,
    const GURL& url,
    base::OnceCallback<void(content::CertificateRequestResultType)> callback);

base::OnceClosure AskIdentity(
    content::WebContents* contents,
    const net::SSLCertRequestInfo& wanted,
    net::ClientCertIdentityList found,
    std::unique_ptr<content::ClientCertificateDelegate> delegate);

std::unique_ptr<net::ClientCertStore> MakeIdentities();

}

#endif
