#include "engine/passkey.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "base/base64url.h"
#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "crypto/random.h"
#include "device/fido/authenticator_get_assertion_response.h"
#include "device/fido/cable/v2_handshake.h"
#include "device/fido/discoverable_credential_metadata.h"
#include "device/fido/fido_discovery_factory.h"
#include "device/fido/pin.h"
#include "engine/addons.h"
#include "engine/chip.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "engine/ways.h"
#include "extensions/common/constants.h"
#include "url/origin.h"

namespace engine {
namespace {

using BleStatus = device::FidoRequestHandlerBase::BleStatus;

network::mojom::NetworkContext* Network(content::GlobalRenderFrameHostId id) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
  return frame ? frame->GetStoragePartition()->GetNetworkContext() : nullptr;
}

EngineTab TabOf(content::GlobalRenderFrameHostId id) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(id);
  return frame ? Tab::IdOf(content::WebContents::FromRenderFrameHost(frame))
               : 0;
}

constexpr char kPhone[] = "phone";

std::string Listed(std::string name) {
  std::erase(name, '\0');
  return std::string(1, '\0') + name;
}

EnginePasskeyState StateOf(BleStatus status) {
  switch (status) {
    case BleStatus::kOff:
      return EnginePasskeyBluetoothOff;
    case BleStatus::kPermissionDenied:
      return EnginePasskeyBluetoothDenied;
    default:
      return EnginePasskeyWaiting;
  }
}

}

bool Passkeys::OverrideCallerOriginAndRelyingPartyIdValidation(
    content::BrowserContext* context,
    const url::Origin& caller,
    const std::string& site) {
  return caller.scheme() == extensions::kExtensionScheme &&
         Addons::MaySign(context, caller.host(), site);
}

std::optional<std::string> Passkeys::MaybeGetRelyingPartyIdOverride(
    const std::string& site,
    const url::Origin& caller) {
  if (caller.scheme() == extensions::kExtensionScheme &&
      site == caller.host()) {
    return caller.Serialize();
  }
  return std::nullopt;
}

bool Passkeys::SupportsResidentKeys(content::RenderFrameHost* frame) {
  return true;
}

void Passkeys::IsUserVerifyingPlatformAuthenticatorAvailableOverride(
    content::RenderFrameHost* frame,
    base::OnceCallback<void(std::optional<bool>)> callback) {
  std::move(callback).Run(Chip::Get().on());
}

void Passkeys::PasskeyUnrecognized(content::WebContents* contents,
                                   const url::Origin& origin,
                                   const std::vector<uint8_t>& id,
                                   const std::string& site) {
  if (!contents->GetBrowserContext()->IsOffTheRecord()) {
    Chip::Get().Hide(site, id);
  }
}

void Passkeys::SignalAllAcceptedCredentials(
    content::WebContents* contents,
    const url::Origin& origin,
    const std::string& site,
    const std::vector<uint8_t>& user,
    const std::vector<std::vector<uint8_t>>& ids) {
  if (!contents->GetBrowserContext()->IsOffTheRecord()) {
    Chip::Get().Keep(site, user, ids);
  }
}

void Passkeys::UpdateUserPasskeys(content::WebContents* contents,
                                  const url::Origin& origin,
                                  const std::string& site,
                                  std::vector<uint8_t>& user,
                                  const std::string& name,
                                  const std::string& full) {
  if (!contents->GetBrowserContext()->IsOffTheRecord()) {
    Chip::Get().Rename(site, user, name, full);
  }
}

Passkey::Passkey(base::RepeatingCallback<EngineTab()> tab,
                 device::NetworkContextFactory network,
                 bool secret)
    : tab_(std::move(tab)), network_(std::move(network)), secret_(secret) {}

std::unique_ptr<Passkey> Passkey::For(content::RenderFrameHost* frame) {
  const content::GlobalRenderFrameHostId id = frame->GetGlobalId();
  auto made = std::make_unique<Passkey>(
      base::BindRepeating(&TabOf, id), base::BindRepeating(&Network, id),
      frame->GetBrowserContext()->IsOffTheRecord());
  made->frame_ = id;
  if (const url::Origin& from = frame->GetLastCommittedOrigin();
      from.scheme() == extensions::kExtensionScheme) {
    made->from_ = from.Serialize();
  }
  return made;
}

Passkey::~Passkey() {
  weak_.InvalidateWeakPtrs();
  Forget(question_);
  Forget(second_);
}

void Passkey::OnTransactionSuccessful(
    RequestSource source,
    device::FidoRequestType type,
    device::AuthenticatorType authenticator) {
  kind_ = authenticator;
  used_ = asked_;
  End(EnginePasskeyDone);
}

bool Passkey::DoesBlockRequestOnFailure(InterestingFailureReason reason) {
  End(reason == InterestingFailureReason::kKeyAlreadyRegistered
          ? EnginePasskeyKnown
          : EnginePasskeyFailed);
  return false;
}

void Passkey::StartObserving(device::FidoRequestHandlerBase* handler) {
  handler->SetObserver(this);
}

void Passkey::StopObserving(device::FidoRequestHandlerBase* handler) {
  handler->RemoveObserver(this);
}

void Passkey::SetRelyingPartyId(const std::string& site) {
  site_ = from_.empty() || from_ == site ? site : site + " " + from_;
}

void Passkey::SetUIPresentation(UIPresentation presentation) {
  presentation_ = presentation;
}

void Passkey::RegisterActionCallbacks(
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
        bluetooth_ask) {
  cancel_ = std::move(cancel);
  not_found_ = std::move(not_found);
  again_ = std::move(start_over);
  request_ = std::move(request);
  bluetooth_ask_ = std::move(bluetooth_ask);
}

void Passkey::ConfigureDiscoveries(
    const url::Origin& origin,
    const std::string& site,
    RequestSource source,
    device::FidoRequestType type,
    std::optional<device::ResidentKeyRequirement> resident,
    device::UserVerificationRequirement verification,
    bool cmtg,
    std::optional<std::string_view> user,
    bool enclave,
    device::FidoDiscoveryFactory* factory) {
  make_ = type == device::FidoRequestType::kMakeCredential;
  name_ = std::string(user.value_or(std::string_view()));
  if (!factory || presentation_ != UIPresentation::kModal) {
    return;
  }
  phone_ = phone_ || !Chip::Get().on();
  if (!phone_) {
    code_ = kPhone;
    factory->set_phone_later();
    return;
  }
  std::array<uint8_t, device::cablev2::kQRKeySize> key;
  crypto::RandBytes(key);
  code_ = device::cablev2::qr::Encode(key, type);
  factory->set_cable_event_callback(
      base::BindRepeating(&Passkey::Heard, weak_.GetWeakPtr()));
  factory->set_cable_data(type, key, network_);
}

void Passkey::OnTransportAvailabilityEnumerated(
    device::FidoRequestHandlerBase::TransportAvailabilityInfo info) {
  std::vector<device::DiscoverableCredentialMetadata> found =
      chip_ ? std::move(info.recognized_credentials)
            : std::vector<device::DiscoverableCredentialMetadata>();
  std::string names;
  for (const auto& one : found) {
    names += Listed(one.user.name.value_or(
        one.user.display_name.value_or(site_)));
  }
  switch (presentation_) {
    case UIPresentation::kModal:
      break;
    case UIPresentation::kModalImmediate:
      if (names.empty() && not_found_ && WaysHere().empty()) {
        std::move(not_found_).Run();
        return;
      }
      break;
    case UIPresentation::kAutofill:
    case UIPresentation::kAmbient:
      if (!names.empty()) {
        question_ = Ask(tab_.Run(), EngineAskSuggest, site_, names.substr(1),
                        base::BindOnce(&Passkey::Chosen, weak_.GetWeakPtr(),
                                       std::move(found)));
      }
      return;
    case UIPresentation::kPasskeyUpgrade:
      Cancel();
      return;
    case UIPresentation::kDisabled:
      return;
  }
  if (make_ && chip_ && Chip::Get().ready() &&
      info.make_credential_attachment !=
          device::AuthenticatorAttachment::kCrossPlatform) {
    names = Listed(name_.empty() ? site_ : name_);
  }
  offers_ = !make_ || info.make_credential_attachment !=
                          device::AuthenticatorAttachment::kCrossPlatform;
  const std::string ways = WaysNow();
  if (presentation_ == UIPresentation::kModal && !phone_ && names.empty() &&
      ways_.empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Passkey::Phone, weak_.GetWeakPtr()));
    return;
  }
  const bool phone = !phone_ || info.available_transports.Has(
                                    device::FidoTransportProtocol::kHybrid);
  before_ = std::string(make_ ? "make" : "use") + std::string(1, '\0') +
            (phone ? code_ : "");
  after_ = names;
  question_ = Ask(tab_.Run(), EngineAskPasskey, site_, before_ + ways + after_,
                  base::BindOnce(&Passkey::Chosen, weak_.GetWeakPtr(),
                                 std::move(found)));
  asked_ = question_;
  if (!make_ && !ways_.empty()) {
    WatchWays(content::RenderFrameHost::FromID(frame_),
              base::BindRepeating(&Passkey::Moved, weak_.GetWeakPtr()));
  }
  if (!phone || !phone_) {
    return;
  }
  if (info.ble_status == BleStatus::kPendingPermissionRequest &&
      bluetooth_ask_) {
    bluetooth_ask_.Run(base::BindOnce(&Passkey::BluetoothAdapterStatusChanged,
                                      weak_.GetWeakPtr()));
    return;
  }
  Tell(StateOf(info.ble_status));
}

void Passkey::Chosen(
    std::vector<device::DiscoverableCredentialMetadata> found,
    bool yes,
    const std::string& text) {
  const EngineRequest question = std::exchange(question_, 0);
  if (yes && !phone_ && text == kPhone &&
      presentation_ == UIPresentation::kModal) {
    Phone();
    return;
  }
  if (yes && std::ranges::contains(ways_, text) &&
      PickWay(content::RenderFrameHost::FromID(frame_), text, question)) {
    Cancel();
    return;
  }
  size_t picked = 0;
  if (yes && chip_ && request_ && base::StringToSizeT(text, &picked) &&
      (make_ ? picked == 0 : picked < found.size())) {
    if (!make_) {
      chip_->Choose(found[picked].cred_id);
    }
    own_ = true;
    request_.Run(chip_->GetId());
  } else if (presentation_ != UIPresentation::kAutofill &&
             presentation_ != UIPresentation::kAmbient) {
    Cancel();
  }
}

std::vector<std::unique_ptr<device::FidoDiscoveryBase>>
Passkey::CreatePlatformDiscoveries() {
  std::vector<std::unique_ptr<device::FidoDiscoveryBase>> discoveries;
  if (Chip::Get().on() && !(make_ && secret_)) {
    auto discovery = std::make_unique<ChipDiscovery>(tab_.Run());
    chip_ = discovery->authenticator();
    discoveries.push_back(std::move(discovery));
  }
  return discoveries;
}

bool Passkey::EmbedderControlsAuthenticatorDispatch(
    const device::FidoAuthenticator& authenticator) {
  return presentation_ != UIPresentation::kModal ||
         authenticator.AuthenticatorTransport() ==
             device::FidoTransportProtocol::kInternal;
}

void Passkey::BluetoothAdapterStatusChanged(BleStatus status) {
  Tell(StateOf(status));
}

void Passkey::Heard(device::cablev2::Event event) {
  Tell(event == device::cablev2::Event::kReady ? EnginePasskeyPhoneReady
                                               : EnginePasskeyPhoneFound);
}

void Passkey::Tell(EnginePasskeyState state) {
  if (question_) {
    Host().passkey(question_, state);
  }
}

void Passkey::End(EnginePasskeyState state) {
  if (asked_) {
    Host().passkey(asked_, state);
    asked_ = 0;
  }
}

void Passkey::Phone() {
  if (phone_ || !again_) {
    return;
  }
  phone_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE, again_);
}

std::string Passkey::WaysNow() {
  ways_.clear();
  if (!Client::Get()->ways()) {
    return std::string();
  }
  const std::vector<Way> all = offers_ ? WaysHere() : std::vector<Way>();
  std::string ways = Listed(base::NumberToString(all.size()));
  for (const Way& one : all) {
    ways_.push_back(one.id);
    ways += Listed(one.id) + Listed(one.name) + Listed(one.state);
  }
  return ways;
}

void Passkey::Moved() {
  if (!question_) {
    return;
  }
  const std::string ways = WaysNow();
  if (ways_.empty() && after_.empty() && !phone_ &&
      presentation_ == UIPresentation::kModal) {
    Forget(std::exchange(question_, 0));
    asked_ = 0;
    Phone();
    return;
  }
  Host().updated(question_, Text(before_ + ways + after_));
}

void Passkey::CredentialUsed(const std::vector<uint8_t>& id) {
  if (!used_ || secret_ || !Client::Get()->ways()) {
    return;
  }
  const std::string way =
      own_ ? "mac" : kind_ == device::AuthenticatorType::kPhone ? "qr" : "key";
  TellUsed(used_, way,
           base::Base64UrlEncode(id,
                                 base::Base64UrlEncodePolicy::OMIT_PADDING));
}

std::vector<Way> Passkey::WaysHere() {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_);
  return frame && Client::Get()->ways() ? WaysOf(frame, make_)
                                        : std::vector<Way>();
}

void Passkey::Cancel() {
  if (cancel_) {
    std::move(cancel_).Run();
  }
}

void Passkey::SelectAccount(
    std::vector<device::AuthenticatorGetAssertionResponse> responses,
    base::OnceCallback<void(device::AuthenticatorGetAssertionResponse)>
        callback) {
  std::string names;
  for (const auto& one : responses) {
    names += Listed(one.user_entity ? one.user_entity->name.value_or("") : "");
  }
  names.erase(0, 1);
  second_ = Ask(
      tab_.Run(), EngineAskAccount, site_, names,
      base::BindOnce(
          [](base::WeakPtr<Passkey> self,
             std::vector<device::AuthenticatorGetAssertionResponse> responses,
             base::OnceCallback<void(
                 device::AuthenticatorGetAssertionResponse)> callback,
             bool yes, const std::string& text) {
            if (!self) {
              return;
            }
            self->second_ = 0;
            size_t picked = 0;
            if (yes && base::StringToSizeT(text, &picked) &&
                picked < responses.size()) {
              std::move(callback).Run(std::move(responses[picked]));
            } else {
              self->Cancel();
            }
          },
          weak_.GetWeakPtr(), std::move(responses), std::move(callback)));
}

bool Passkey::SupportsPIN() const {
  return true;
}

void Passkey::CollectPIN(CollectPINOptions options,
                         base::OnceCallback<void(std::u16string)> callback) {
  const std::string detail =
      std::string(options.reason == device::pin::PINEntryReason::kChallenge
                      ? "enter"
                      : "set") +
      std::string(1, '\0') + base::NumberToString(options.attempts) +
      std::string(1, '\0') +
      (options.error == device::pin::PINEntryError::kNoError ? "" : "wrong");
  second_ = Ask(tab_.Run(), EngineAskPin, site_, detail,
                base::BindOnce(
                    [](base::WeakPtr<Passkey> self,
                       base::OnceCallback<void(std::u16string)> callback,
                       bool yes, const std::string& text) {
                      if (!self) {
                        return;
                      }
                      self->second_ = 0;
                      if (yes) {
                        std::move(callback).Run(base::UTF8ToUTF16(text));
                      } else {
                        self->Cancel();
                      }
                    },
                    weak_.GetWeakPtr(), std::move(callback)));
}

void Passkey::FinishCollectToken() {}

}
