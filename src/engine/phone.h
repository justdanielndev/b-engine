#ifndef ENGINE_PHONE_H_
#define ENGINE_PHONE_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "device/fido/authenticator_get_assertion_response.h"
#include "device/fido/authenticator_make_credential_response.h"
#include "device/fido/fido_authenticator.h"
#include "device/fido/fido_request_handler_base.h"
#include "device/fido/network_context_factory.h"

namespace device {
class FidoDiscoveryFactory;
}

namespace engine {

class Passkey;

class PhoneKey {
 public:
  struct Result {
    std::vector<uint8_t> credential;
    std::vector<uint8_t> key;
    std::vector<uint8_t> next;
  };
  using Done = base::OnceCallback<void(Result result)>;

  PhoneKey(const std::string& site,
           std::vector<uint8_t> credential,
           const std::vector<uint8_t>& salt,
           const std::vector<uint8_t>& next,
           device::NetworkContextFactory network,
           std::unique_ptr<device::FidoDiscoveryFactory> factory,
           Done done);
  ~PhoneKey();

 private:
  void Made(device::MakeCredentialStatus status,
            std::optional<device::AuthenticatorMakeCredentialResponse> answer,
            const device::FidoAuthenticator* phone);
  void Used(device::GetAssertionStatus status,
            std::optional<std::vector<device::AuthenticatorGetAssertionResponse>>
                answers,
            device::FidoAuthenticator* phone);
  void Finish(std::vector<uint8_t> credential,
              const std::optional<std::vector<uint8_t>>& secret);

  std::unique_ptr<Passkey> passkey_;
  std::unique_ptr<device::FidoDiscoveryFactory> factory_;
  std::unique_ptr<device::FidoRequestHandlerBase> handler_;
  Done done_;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<PhoneKey> weak_{this};
};

}

#endif
