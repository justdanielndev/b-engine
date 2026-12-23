#include "engine/safety.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "components/certificate_transparency/ct_known_logs.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/network_service_instance.h"
#include "crypto/sha2.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "net/dns/public/dns_over_https_config.h"
#include "services/cert_verifier/public/mojom/cert_verifier_service_factory.mojom.h"
#include "services/network/public/mojom/ct_log_info.mojom.h"
#include "services/network/public/mojom/network_service.mojom.h"

namespace engine {
namespace {

net::DnsOverHttpsConfig& Resolver() {
  static base::NoDestructor<net::DnsOverHttpsConfig> resolver;
  return *resolver;
}

network::mojom::CTLogInfo::LogType TypeOf(certificate_transparency::LogType type) {
  switch (type) {
    case certificate_transparency::LogType::kRFC6962:
      return network::mojom::CTLogInfo::LogType::kRFC6962;
    case certificate_transparency::LogType::kStaticCTAPI:
      return network::mojom::CTLogInfo::LogType::kStaticCTAPI;
    default:
      return network::mojom::CTLogInfo::LogType::kUnspecified;
  }
}

std::vector<network::mojom::CTLogInfoPtr> Logs() {
  const std::vector<std::pair<std::string, base::Time>> stopped =
      certificate_transparency::GetDisqualifiedLogs();
  std::vector<network::mojom::CTLogInfoPtr> list;
  for (const auto& log : certificate_transparency::GetKnownLogs()) {
    auto info = network::mojom::CTLogInfo::New();
    info->public_key = std::string(log.log_key, log.log_key_length);
    info->id = crypto::SHA256HashString(info->public_key);
    info->name = log.log_name;
    info->log_type = TypeOf(log.log_type);
    info->current_operator = log.current_operator;
    for (const auto& [id, when] : stopped) {
      if (id == info->id) {
        info->disqualified_at = when;
      }
    }
    for (const auto& old :
         UNSAFE_BUFFERS(base::span(log.previous_operators,
                                   log.previous_operators_length))) {
      info->previous_operators.push_back(
          network::mojom::PreviousOperatorEntry::New(old.name, old.end_time));
    }
    list.push_back(std::move(info));
  }
  return list;
}

}

void SetUpNetwork(network::mojom::NetworkService* service) {
  service->UpdateCtLogList(Logs(), base::DoNothing());
  service->ConfigureStubHostResolver(
      net::InsecureDnsMode::kEnabledBuiltIn, false,
      Resolver().servers().empty() ? net::SecureDnsMode::kAutomatic
                                   : net::SecureDnsMode::kSecure,
      Resolver(), true, {});
}

void SetUpCertificates() {
  content::GetCertVerifierServiceFactory()->UpdateCtLogList(
      Logs(), certificate_transparency::GetLogListTimestamp(),
      base::DoNothing());
}

}

bool EngineResolver(EngineText address) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string_view text = engine::View(address);
  std::optional<net::DnsOverHttpsConfig> resolver =
      text.empty() ? net::DnsOverHttpsConfig()
                   : net::DnsOverHttpsConfig::FromString(text);
  if (!resolver) {
    return false;
  }
  engine::Resolver() = *std::move(resolver);
  engine::SetUpNetwork(content::GetNetworkService());
  return true;
}

void EngineRevoked(EngineText list) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (list.bytes && list.length) {
    content::GetCertVerifierServiceFactory()->UpdateCRLSet(
        mojo_base::BigBuffer(
            base::as_byte_span(std::string_view(list.bytes, list.length))),
        base::DoNothing());
  }
}
