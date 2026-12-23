#include "engine/trust.h"

#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "content/public/browser/client_certificate_delegate.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "net/base/net_errors.h"
#include "net/cert/x509_certificate.h"
#include "net/ssl/client_cert_store.h"
#include "net/ssl/ssl_cert_request_info.h"
#include "net/ssl/ssl_info.h"
#include "net/ssl/ssl_private_key.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

bool MayTrust(int error) {
  switch (error) {
    case net::ERR_CERT_COMMON_NAME_INVALID:
    case net::ERR_CERT_DATE_INVALID:
    case net::ERR_CERT_AUTHORITY_INVALID:
    case net::ERR_CERT_WEAK_SIGNATURE_ALGORITHM:
    case net::ERR_CERT_NON_UNIQUE_NAME:
    case net::ERR_CERT_WEAK_KEY:
    case net::ERR_CERT_VALIDITY_TOO_LONG:
    case net::ERR_CERTIFICATE_TRANSPARENCY_REQUIRED:
      return true;
    default:
      return false;
  }
}

std::string PrintOf(const net::X509Certificate& cert) {
  return base::HexEncode(
      net::X509Certificate::CalculateFingerprint256(cert.cert_buffer()));
}

std::vector<std::string> Described(const net::X509Certificate& cert) {
  return {cert.subject().GetDisplayName(), cert.issuer().GetDisplayName(),
          base::NumberToString(
              cert.valid_expiry().InMillisecondsSinceUnixEpoch() / 1000),
          PrintOf(cert)};
}

}

Trust::Trust() = default;

Trust::~Trust() = default;

void Trust::AllowCert(const std::string& host,
                      const net::X509Certificate& cert,
                      net::Error error,
                      content::StoragePartition* partition) {
  certificates_.emplace(host, PrintOf(cert), error);
}

void Trust::Clear(base::RepeatingCallback<bool(const std::string&)> match) {
  auto drop = [&](const std::string& host) {
    return match.is_null() || match.Run(host);
  };
  std::erase_if(certificates_,
                [&](const auto& one) { return drop(std::get<0>(one)); });
  std::erase_if(tainted_, [&](const auto& one) { return drop(one.first); });
  std::erase_if(plain_, drop);
}

content::SSLHostStateDelegate::CertJudgment Trust::QueryPolicy(
    const std::string& host,
    const net::X509Certificate& cert,
    net::Error error,
    content::StoragePartition* partition) {
  return certificates_.contains({host, PrintOf(cert), error}) ? ALLOWED
                                                              : DENIED;
}

void Trust::HostRanInsecureContent(const std::string& host,
                                   InsecureContentType type) {
  tainted_.emplace(host, type);
}

bool Trust::DidHostRunInsecureContent(const std::string& host,
                                      InsecureContentType type) {
  return tainted_.contains({host, type});
}

void Trust::AllowHttpForHost(const std::string& host,
                             content::StoragePartition* partition) {
  plain_.insert(host);
}

bool Trust::IsHttpAllowedForHost(const std::string& host,
                                 content::StoragePartition* partition) {
  return plain_.contains(host);
}

void Trust::RevokeUserAllowExceptions(const std::string& host) {
  Clear(base::BindRepeating(
      [](const std::string& host, const std::string& one) {
        return host == one;
      },
      host));
}

void Trust::SetHttpsEnforcementForHost(const std::string& host,
                                       bool enforce,
                                       content::StoragePartition* partition) {}

bool Trust::IsHttpsEnforcedForUrl(const GURL& url,
                                  content::StoragePartition* partition) {
  return false;
}

bool Trust::HasAllowException(const std::string& host,
                              content::StoragePartition* partition) {
  return plain_.contains(host) ||
         std::ranges::any_of(certificates_, [&](const auto& one) {
           return std::get<0>(one) == host;
         });
}

bool Trust::HasAllowExceptionForAnyHost(content::StoragePartition* partition) {
  return !plain_.empty() || !certificates_.empty();
}

void AskTrust(
    content::WebContents* contents,
    int error,
    const net::SSLInfo& info,
    const GURL& url,
    base::OnceCallback<void(content::CertificateRequestResultType)> callback) {
  const EngineTab id = Tab::IdOf(contents);
  if (!id || info.is_fatal_cert_error || !info.cert || !MayTrust(error)) {
    std::move(callback).Run(content::CERTIFICATE_REQUEST_RESULT_TYPE_DENY);
    return;
  }
  std::vector<std::string> detail = Described(*info.cert);
  detail.insert(detail.begin(), net::ErrorToShortString(error));
  const EngineRequest request = Ask(
      id, EngineAskTrust, url::Origin::Create(url).Serialize(), Joined(detail),
      base::BindOnce(
          [](base::OnceCallback<void(content::CertificateRequestResultType)>
                 callback,
             bool yes, const std::string&) {
            std::move(callback).Run(
                yes ? content::CERTIFICATE_REQUEST_RESULT_TYPE_CONTINUE
                    : content::CERTIFICATE_REQUEST_RESULT_TYPE_DENY);
          },
          std::move(callback)));
  if (Tab* tab = Tab::Find(id)) {
    tab->Waiting(request);
  }
}

base::OnceClosure AskIdentity(
    content::WebContents* contents,
    const net::SSLCertRequestInfo& wanted,
    net::ClientCertIdentityList found,
    std::unique_ptr<content::ClientCertificateDelegate> delegate) {
  const EngineTab id = Tab::IdOf(contents);
  if (!id || found.empty()) {
    delegate->ContinueWithCertificate(nullptr, nullptr);
    return base::OnceClosure();
  }
  std::vector<std::string> detail;
  for (const auto& one : found) {
    std::vector<std::string> parts = Described(*one->certificate());
    detail.insert(detail.end(), parts.begin(), parts.end());
  }
  const EngineRequest request = Ask(
      id, EngineAskIdentity, "https://" + wanted.host_and_port.ToString(),
      Joined(detail),
      base::BindOnce(
          [](net::ClientCertIdentityList found,
             std::unique_ptr<content::ClientCertificateDelegate> delegate,
             bool yes, const std::string& text) {
            size_t index = 0;
            if (!yes || !base::StringToSizeT(text, &index) ||
                index >= found.size()) {
              delegate->ContinueWithCertificate(nullptr, nullptr);
              return;
            }
            scoped_refptr<net::X509Certificate> cert =
                found[index]->certificate();
            net::ClientCertIdentity::SelfOwningAcquirePrivateKey(
                std::move(found[index]),
                base::BindOnce(
                    [](std::unique_ptr<content::ClientCertificateDelegate>
                           delegate,
                       scoped_refptr<net::X509Certificate> cert,
                       scoped_refptr<net::SSLPrivateKey> key) {
                      delegate->ContinueWithCertificate(std::move(cert),
                                                        std::move(key));
                    },
                    std::move(delegate), std::move(cert)));
          },
          std::move(found), std::move(delegate)));
  return base::BindOnce(&Forget, request);
}

}
