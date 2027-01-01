#ifndef ENGINE_PASSKEY_H_
#define ENGINE_PASSKEY_H_

#include <memory>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "content/public/browser/authenticator_request_client_delegate.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/web_authentication_delegate.h"
#include "device/fido/cable/v2_constants.h"
#include "device/fido/network_context_factory.h"
#include "device/fido/public/public_key_credential_descriptor.h"
#include "engine/engine.h"
#include "engine/ways.h"

namespace content {
class RenderFrameHost;
}

namespace engine {

class ChipAuthenticator;

class Passkeys : public content::WebAuthenticationDelegate {
 public:
  bool OverrideCallerOriginAndRelyingPartyIdValidation(
      content::BrowserContext* context,
      const url::Origin& caller,
      const std::string& site) override;
  std::optional<std::string> MaybeGetRelyingPartyIdOverride(
      const std::string& site,
      const url::Origin& caller) override;
  bool SupportsResidentKeys(content::RenderFrameHost* frame) override;
  void IsUserVerifyingPlatformAuthenticatorAvailableOverride(
      content::RenderFrameHost* frame,
      base::OnceCallback<void(std::optional<bool>)> callback) override;
  void PasskeyUnrecognized(content::WebContents* contents,
                           const url::Origin& origin,
                           const std::vector<uint8_t>& id,
                           const std::string& site) override;
  void SignalAllAcceptedCredentials(
      content::WebContents* contents,
      const url::Origin& origin,
      const std::string& site,
      const std::vector<uint8_t>& user,
      const std::vector<std::vector<uint8_t>>& ids) override;
  void UpdateUserPasskeys(content::WebContents* contents,
                          const url::Origin& origin,
                          const std::string& site,
                          std::vector<uint8_t>& user,
                          const std::string& name,
                          const std::string& full) override;
};

class Passkey : public content::AuthenticatorRequestClientDelegate {
 public:
  Passkey(base::RepeatingCallback<EngineTab()> tab,
          device::NetworkContextFactory network,
          bool secret);
  ~Passkey() override;

  static std::unique_ptr<Passkey> For(content::RenderFrameHost* frame);

  void SetRelyingPartyId(const std::string& site) override;
  void SetUIPresentation(UIPresentation presentation) override;
  void RegisterActionCallbacks(
      base::OnceClosure cancel,
      base::OnceClosure not_found,
      base::RepeatingClosure start_over,
      AccountPreselectedCallback account,
      PasswordSelectedCallback password,
      device::FidoRequestHandlerBase::RequestCallback request,
      base::OnceClosure stop_timeout,
      base::RepeatingClosure bluetooth_on,
      base::RepeatingCallback<
          void(device::FidoRequestHandlerBase::BlePermissionCallback)>
          bluetooth_ask) override;
  void ConfigureDiscoveries(
      const url::Origin& origin,
      const std::string& site,
      RequestSource source,
      device::FidoRequestType type,
      std::optional<device::ResidentKeyRequirement> resident,
      device::UserVerificationRequirement verification,
      bool cmtg,
      std::optional<std::string_view> user,
      bool enclave,
      device::FidoDiscoveryFactory* factory) override;
  std::vector<std::unique_ptr<device::FidoDiscoveryBase>>
  CreatePlatformDiscoveries() override;

 private:
  void OnTransactionSuccessful(
      RequestSource source,
      device::FidoRequestType type,
      device::AuthenticatorType authenticator) override;
  void CredentialUsed(const std::vector<uint8_t>& id) override;
  bool DoesBlockRequestOnFailure(InterestingFailureReason reason) override;
  void StartObserving(device::FidoRequestHandlerBase* handler) override;
  void StopObserving(device::FidoRequestHandlerBase* handler) override;
  void SelectAccount(
      std::vector<device::AuthenticatorGetAssertionResponse> responses,
      base::OnceCallback<void(device::AuthenticatorGetAssertionResponse)>
          callback) override;
  void OnTransportAvailabilityEnumerated(
      device::FidoRequestHandlerBase::TransportAvailabilityInfo info) override;
  bool EmbedderControlsAuthenticatorDispatch(
      const device::FidoAuthenticator& authenticator) override;
  void BluetoothAdapterStatusChanged(
      device::FidoRequestHandlerBase::BleStatus status) override;
  bool SupportsPIN() const override;
  void CollectPIN(CollectPINOptions options,
                  base::OnceCallback<void(std::u16string)> callback) override;
  void FinishCollectToken() override;

  void Heard(device::cablev2::Event event);
  void Phone();
  void Tell(EnginePasskeyState state);
  void End(EnginePasskeyState state);
  void Cancel();
  std::vector<Way> WaysHere();
  std::string WaysNow();
  void Moved();
  void Chosen(std::vector<device::DiscoverableCredentialMetadata> found,
              bool yes,
              const std::string& text);

  const base::RepeatingCallback<EngineTab()> tab_;
  const device::NetworkContextFactory network_;
  content::GlobalRenderFrameHostId frame_;
  std::string site_;
  std::string from_;
  std::string code_;
  std::string name_;
  const bool secret_;
  bool make_ = false;
  bool phone_ = false;
  bool offers_ = true;
  bool own_ = false;
  device::AuthenticatorType kind_ = device::AuthenticatorType::kOther;
  std::vector<std::string> ways_;
  std::string before_;
  std::string after_;
  UIPresentation presentation_ = UIPresentation::kModal;
  EngineRequest question_ = 0;
  EngineRequest second_ = 0;
  EngineRequest asked_ = 0;
  EngineRequest used_ = 0;
  base::OnceClosure cancel_;
  base::OnceClosure not_found_;
  base::RepeatingClosure again_;
  device::FidoRequestHandlerBase::RequestCallback request_;
  base::WeakPtr<ChipAuthenticator> chip_;
  base::RepeatingCallback<
      void(device::FidoRequestHandlerBase::BlePermissionCallback)>
      bluetooth_ask_;
  base::WeakPtrFactory<Passkey> weak_{this};
};

}

#endif
