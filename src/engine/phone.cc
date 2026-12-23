#include "engine/phone.h"

#include <array>
#include <utility>

#include "base/base64url.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "crypto/random.h"
#include "device/fido/ctap_get_assertion_request.h"
#include "device/fido/ctap_make_credential_request.h"
#include "device/fido/fido_discovery_factory.h"
#include "device/fido/get_assertion_request_handler.h"
#include "device/fido/make_credential_request_handler.h"
#include "engine/client.h"
#include "engine/engine.h"
#include "engine/host.h"
#include "engine/passkey.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kSecret = 32;

std::string Asked(std::string_view type, const std::string& site) {
  std::array<uint8_t, 32> challenge;
  crypto::RandBytes(challenge);
  const std::string text = base::Base64UrlEncode(
      challenge, base::Base64UrlEncodePolicy::OMIT_PADDING);
  return base::StrCat({"{\"type\":\"webauthn.", type, "\",\"challenge\":\"",
                       text, "\",\"origin\":\"https://", site,
                       "\",\"crossOrigin\":false}"});
}

std::unique_ptr<PhoneKey>& Current() {
  static base::NoDestructor<std::unique_ptr<PhoneKey>> current;
  return *current;
}

EngineText Raw(const std::vector<uint8_t>& bytes) {
  return Text(base::as_string_view(bytes));
}

}

PhoneKey::PhoneKey(const std::string& site,
                   std::vector<uint8_t> credential,
                   const std::vector<uint8_t>& salt,
                   const std::vector<uint8_t>& next,
                   device::NetworkContextFactory network,
                   std::unique_ptr<device::FidoDiscoveryFactory> factory,
                   Done done)
    : factory_(std::move(factory)), done_(std::move(done)) {
  const bool make = credential.empty();
  const auto type = make ? device::FidoRequestType::kMakeCredential
                         : device::FidoRequestType::kGetAssertion;
  const auto required = device::UserVerificationRequirement::kRequired;
  const device::FidoTransportProtocolSet phone = {
      device::FidoTransportProtocol::kHybrid};
  device::PRFInput input = device::PRFInput::FromUnhashedInputs(
      salt, next.empty() ? std::nullopt
                         : std::optional<base::span<const uint8_t>>(next));

  passkey_ = std::make_unique<Passkey>(
      base::BindRepeating([] { return EngineTab{0}; }), std::move(network),
      true);
  passkey_->SetRelyingPartyId(site);
  passkey_->ConfigureDiscoveries(
      url::Origin(), site, Passkey::RequestSource::kInternal, type,
      device::ResidentKeyRequirement::kPreferred, required, false,
      std::nullopt, false, factory_.get());

  if (make) {
    std::vector<uint8_t> id(32);
    crypto::RandBytes(id);
    device::PublicKeyCredentialRpEntity rp(site);
    rp.name = site;
    device::PublicKeyCredentialUserEntity user(std::move(id), site, site);
    device::CtapMakeCredentialRequest request(
        Asked("create", site), std::move(rp), std::move(user),
        device::PublicKeyCredentialParams(
            {{device::CredentialType::kPublicKey,
              static_cast<int32_t>(
                  device::CoseAlgorithmIdentifier::kEs256)},
             {device::CredentialType::kPublicKey,
              static_cast<int32_t>(
                  device::CoseAlgorithmIdentifier::kRs256)}}));
    request.prf = true;
    request.prf_input = std::move(input);
    device::MakeCredentialOptions options;
    options.resident_key = device::ResidentKeyRequirement::kPreferred;
    options.user_verification = required;
    handler_ = std::make_unique<device::MakeCredentialRequestHandler>(
        factory_.get(),
        std::vector<std::unique_ptr<device::FidoDiscoveryBase>>(), phone,
        std::move(request), options,
        base::BindOnce(&PhoneKey::Made, weak_.GetWeakPtr()));
  } else {
    device::CtapGetAssertionRequest request(site, Asked("get", site));
    request.user_verification = required;
    request.allow_list.emplace_back(device::CredentialType::kPublicKey,
                                    std::move(credential), phone);
    device::CtapGetAssertionOptions options;
    options.prf_inputs.push_back(std::move(input));
    handler_ = std::make_unique<device::GetAssertionRequestHandler>(
        factory_.get(),
        std::vector<std::unique_ptr<device::FidoDiscoveryBase>>(), phone,
        std::move(request), std::move(options), true,
        base::BindOnce(&PhoneKey::Used, weak_.GetWeakPtr()));
  }
  passkey_->RegisterActionCallbacks(
      base::BindOnce(&PhoneKey::Finish, weak_.GetWeakPtr(),
                     std::vector<uint8_t>(), std::nullopt),
      {}, {}, {}, {}, {}, {}, {},
      base::BindRepeating(
          &device::FidoRequestHandlerBase::RequestBluetoothPermission,
          handler_->GetWeakPtr()));
  timer_.Start(FROM_HERE, base::Minutes(3),
               base::BindOnce(&PhoneKey::Finish, weak_.GetWeakPtr(),
                              std::vector<uint8_t>(), std::nullopt));
  handler_->SetObserver(passkey_.get());
}

PhoneKey::~PhoneKey() {
  handler_.reset();
}

void PhoneKey::Made(
    device::MakeCredentialStatus status,
    std::optional<device::AuthenticatorMakeCredentialResponse> answer,
    const device::FidoAuthenticator* phone) {
  if (status != device::MakeCredentialStatus::kSuccess || !answer ||
      !answer->prf_enabled) {
    Finish({}, std::nullopt);
    return;
  }
  Finish(base::ToVector(answer->attestation_object.GetCredentialId()),
         answer->prf_results.value_or(std::vector<uint8_t>()));
}

void PhoneKey::Used(
    device::GetAssertionStatus status,
    std::optional<std::vector<device::AuthenticatorGetAssertionResponse>>
        answers,
    device::FidoAuthenticator* phone) {
  if (status != device::GetAssertionStatus::kSuccess || !answers ||
      answers->size() != 1 || !answers->front().credential ||
      !answers->front().hmac_secret) {
    Finish({}, std::nullopt);
    return;
  }
  Finish(answers->front().credential->id, answers->front().hmac_secret);
}

void PhoneKey::Finish(std::vector<uint8_t> credential,
                      const std::optional<std::vector<uint8_t>>& secret) {
  if (!done_) {
    return;
  }
  Result result;
  if (secret) {
    result.credential = std::move(credential);
    if (secret->size() >= kSecret) {
      result.key.assign(secret->begin(), secret->begin() + kSecret);
    }
    if (secret->size() == 2 * kSecret) {
      result.next.assign(secret->begin() + kSecret, secret->end());
    }
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(std::move(done_), std::move(result)));
}

}

void EngineKey(EngineText site,
               EngineText credential,
               EngineText salt,
               EngineText next,
               void* context,
               EngineKeyDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto network = base::BindRepeating([]() -> network::mojom::NetworkContext* {
    content::BrowserContext* profile = engine::Client::Get()->profile(true);
    return profile ? profile->GetDefaultStoragePartition()->GetNetworkContext()
                   : nullptr;
  });
  if (engine::View(site).empty() || salt.length < 16 ||
      engine::Current()) {
    done(context, {}, {}, {});
    return;
  }
  engine::Current() = std::make_unique<engine::PhoneKey>(
      std::string(engine::View(site)), engine::Bytes(credential),
      engine::Bytes(salt), engine::Bytes(next), std::move(network),
      std::make_unique<device::FidoDiscoveryFactory>(),
      base::BindOnce(
          [](void* context, EngineKeyDone done,
             engine::PhoneKey::Result result) {
            engine::Current().reset();
            done(context, engine::Raw(result.credential),
                 engine::Raw(result.key), engine::Raw(result.next));
          },
          base::Unretained(context), base::Unretained(done)));
}
