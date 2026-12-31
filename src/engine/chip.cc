#include "engine/chip.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "base/base64.h"
#include "base/containers/extend.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "content/public/browser/browser_thread.h"
#include "crypto/hash.h"
#include "crypto/random.h"
#include "device/fido/attestation_object.h"
#include "device/fido/attestation_statement.h"
#include "device/fido/attested_credential_data.h"
#include "device/fido/authenticator_data.h"
#include "device/fido/authenticator_get_assertion_response.h"
#include "device/fido/authenticator_make_credential_response.h"
#include "device/fido/ctap_get_assertion_request.h"
#include "device/fido/ctap_make_credential_request.h"
#include "device/fido/discoverable_credential_metadata.h"
#include "device/fido/public_key.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "url/gurl.h"

namespace engine {
namespace {

using Blob = Chip::Bytes;
using device::GetAssertionStatus;
using device::MakeCredentialStatus;
using Recognized = device::FidoRequestHandlerBase::RecognizedCredential;

constexpr char kId[] = "chip";
constexpr size_t kLongestName = 256;
constexpr int64_t kLargestFile = 64 << 20;
constexpr size_t kLongestUser = 64;
constexpr size_t kLongestId = 1023;
constexpr size_t kLongestKey = 1 << 16;
constexpr int32_t kEs256 =
    static_cast<int32_t>(device::CoseAlgorithmIdentifier::kEs256);

base::FilePath File() {
  return Folder().Append("Passkeys");
}

std::string Coded(const Blob& bytes) {
  return base::Base64Encode(bytes);
}

std::optional<Blob> Decoded(const base::DictValue& from, const char* name) {
  const std::string* text = from.FindString(name);
  return text ? base::Base64Decode(*text) : std::nullopt;
}

std::string Written(const std::vector<Chip::Key>& keys, bool whole) {
  base::ListValue list;
  for (const Chip::Key& key : keys) {
    base::DictValue one = base::DictValue()
                              .Set("id", Coded(key.id))
                              .Set("site", key.site)
                              .Set("name", key.name)
                              .Set("full", key.full)
                              .Set("made", key.made.InSecondsFSinceUnixEpoch())
                              .Set("hidden", key.hidden)
                              .Set("given", key.given)
                              .Set("checked", key.checked)
                              .Set("synced", key.synced)
                              .Set("user", Coded(key.user));
    if (whole || key.synced) {
      one.Set("sealed", Coded(key.sealed));
    }
    list.Append(std::move(one));
  }
  return base::WriteJson(list).value_or(std::string());
}

std::optional<std::vector<Chip::Key>> Parsed(const std::string& text) {
  std::optional<base::ListValue> list =
      base::JSONReader::ReadList(text, base::JSON_PARSE_RFC);
  if (!list) {
    return std::nullopt;
  }
  std::vector<Chip::Key> keys;
  for (const base::Value& value : *list) {
    const base::DictValue* one = value.GetIfDict();
    const std::string* site = one ? one->FindString("site") : nullptr;
    const std::string* name = one ? one->FindString("name") : nullptr;
    const std::string* full = one ? one->FindString("full") : nullptr;
    if (!site || !name || !full) {
      return std::nullopt;
    }
    std::optional<Blob> id = Decoded(*one, "id");
    std::optional<Blob> user = Decoded(*one, "user");
    std::optional<Blob> sealed = Decoded(*one, "sealed");
    if (!id || !user || !sealed) {
      return std::nullopt;
    }
    keys.push_back({*id, *site, *user, *name, *full, *sealed,
                    base::Time::FromSecondsSinceUnixEpoch(
                        one->FindDouble("made").value_or(0)),
                    one->FindBool("hidden").value_or(false),
                    one->FindBool("given").value_or(false),
                    one->FindBool("checked").value_or(true),
                    one->FindBool("synced").value_or(false)});
  }
  return keys;
}

std::string Shortened(const std::string& name) {
  std::string start;
  base::TruncateUTF8ToByteSize(name, kLongestName, &start);
  return start;
}

bool IsSite(const std::string& site) {
  const GURL url("https://" + site + "/");
  return site.size() <= 253 && url.is_valid() && url.GetHost() == site;
}

using Read = std::pair<bool, std::vector<Chip::Key>>;

base::FilePath Second(const base::FilePath& file) {
  return file.AddExtension("copy");
}

Read ReadFrom(const base::FilePath& file,
              scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  const std::optional<Blob> locked = ReadPlain(file, kLargestFile);
  const std::optional<std::string> text =
      locked ? encryptor->DecryptData(*locked) : std::nullopt;
  std::optional<std::vector<Chip::Key>> keys =
      text ? Parsed(*text) : std::nullopt;
  return keys ? Read{true, std::move(*keys)} : Read{false, {}};
}

Read ReadKeys(const base::FilePath& file,
              scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  const base::FilePath second = Second(file);
  const bool here = base::PathExists(file);
  if (!here && !base::PathExists(second)) {
    return {true, {}};
  }
  Read first = ReadFrom(file, encryptor);
  if (first.first) {
    return first;
  }
  Read other = ReadFrom(second, encryptor);
  if (other.first && here) {
    base::ReplaceFile(file, file.AddExtension("damaged"), nullptr);
  }
  return other;
}

bool WriteKeys(const base::FilePath& file,
               scoped_refptr<os_crypt_async::Encryptor> encryptor,
               const std::string& text) {
  const std::optional<Blob> locked = encryptor->EncryptString(text);
  if (!locked || !base::ImportantFileWriter::WriteFileAtomically(
                     file, base::as_string_view(*locked))) {
    return false;
  }
  base::ImportantFileWriter::WriteFileAtomically(
      Second(file), base::as_string_view(*locked));
  return true;
}

device::AuthenticatorData Statement(
    const std::string& site,
    bool checked,
    bool synced,
    std::optional<device::AttestedCredentialData> data) {
  return device::AuthenticatorData(crypto::hash::Sha256(site), true, checked,
                                   synced, synced, 0, std::move(data),
                                   std::nullopt);
}

Blob ToSign(const device::AuthenticatorData& statement,
             base::span<const uint8_t> hash) {
  Blob bytes = statement.SerializeToByteArray();
  base::Extend(bytes, hash);
  return bytes;
}

EngineRequest Sign(EngineTab tab,
                   const std::string& site,
                   const std::string& name,
                   const Blob& key,
                   const Blob& data,
                   Reply reply) {
  const EngineRequest request = Expect(tab, std::move(reply));
  const EngineSign sign = {Text(site), Text(name),
                           Text(base::as_string_view(key)),
                           Text(base::as_string_view(data))};
  Host().sign(tab, request, &sign);
  return request;
}

device::AuthenticatorSupportedOptions Supported() {
  device::AuthenticatorSupportedOptions options;
  options.is_platform_device =
      device::AuthenticatorSupportedOptions::PlatformDevice::kYes;
  options.supports_resident_key = true;
  options.user_verification_availability =
      device::AuthenticatorSupportedOptions::UserVerificationAvailability::
          kSupportedAndConfigured;
  options.supports_user_presence = true;
  return options;
}

bool Checks(const device::CtapGetAssertionRequest& request) {
  return request.user_verification ==
         device::UserVerificationRequirement::kRequired;
}

bool Listed(const std::vector<device::PublicKeyCredentialDescriptor>& list,
            const Blob& id) {
  return std::ranges::contains(list, id,
                               &device::PublicKeyCredentialDescriptor::id);
}

}

Chip& Chip::Get() {
  static base::NoDestructor<Chip> chip;
  return *chip;
}

Chip::Chip() = default;
Chip::~Chip() = default;

void Chip::WhenReady(base::OnceCallback<void(bool)> callback) {
  if (!on_ || state_ == State::kReady || state_ == State::kBroken) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(callback), on_ && state_ == State::kReady));
    return;
  }
  waiting_.push_back(std::move(callback));
  if (state_ == State::kNew) {
    state_ = State::kLoading;
    Client::Get()->Unlock(
        base::BindOnce(&Chip::Unlocked, weak_.GetWeakPtr()));
  }
}

void Chip::Stop() {
  weak_.InvalidateWeakPtrs();
  waiting_.clear();
  encryptor_.reset();
  state_ = State::kBroken;
}

void Chip::Unlocked(scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  if (!encryptor || !encryptor->IsEncryptionAvailable()) {
    Loaded(State::kBroken, {});
    return;
  }
  encryptor_ = std::move(encryptor);
  files_ = base::ThreadPool::CreateSequencedTaskRunner(
      {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
  files_->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&ReadKeys, File(), encryptor_),
      base::BindOnce(
          [](base::WeakPtr<Chip> self, Read read) {
            if (self) {
              self->Loaded(read.first ? State::kReady : State::kBroken,
                           std::move(read.second));
            }
          },
          weak_.GetWeakPtr()));
}

void Chip::Loaded(State state, std::vector<Key> keys) {
  state_ = state;
  keys_ = std::move(keys);
  for (auto& callback : std::exchange(waiting_, {})) {
    std::move(callback).Run(state == State::kReady);
  }
}

void Chip::Save(base::OnceCallback<void(bool)> kept) {
  if (state_ != State::kReady) {
    std::move(kept).Run(false);
    return;
  }
  files_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&WriteKeys, File(), encryptor_, Written(keys_, true)),
      std::move(kept));
}

std::vector<Chip::Key> Chip::Find(const std::string& site,
                                  bool checked) const {
  std::vector<Key> found;
  std::ranges::copy_if(keys_, std::back_inserter(found), [&](const Key& key) {
    return key.site == site && !key.hidden && (key.checked || !checked);
  });
  return found;
}

bool Chip::Give(Key key, base::OnceCallback<void(bool)> kept) {
  const auto old = std::ranges::find(keys_, key.id, &Key::id);
  if (old != keys_.end()) {
    if (old->site != key.site || old->user != key.user ||
        old->synced != key.synced || (!old->given && !old->synced)) {
      return false;
    }
    key.made = old->made;
    key.hidden = old->hidden;
    key.given = old->given;
  }
  Add(std::move(key), std::move(kept));
  return true;
}

void Chip::Add(Key key, base::OnceCallback<void(bool)> kept) {
  std::vector<Key> gone;
  std::erase_if(keys_, [&](const Key& old) {
    const bool over =
        old.id == key.id || (old.site == key.site && old.user == key.user &&
                             !old.given && !key.given);
    if (over) {
      gone.push_back(old);
    }
    return over;
  });
  key.name = Shortened(key.name);
  key.full = Shortened(key.full);
  const Bytes id = key.id;
  keys_.push_back(std::move(key));
  Save(base::BindOnce(
      [](base::WeakPtr<Chip> self, Bytes id, std::vector<Key> gone,
         base::OnceCallback<void(bool)> kept, bool good) {
        if (self && !good) {
          std::erase_if(self->keys_,
                        [&](const Key& one) { return one.id == id; });
          for (Key& old : gone) {
            self->keys_.push_back(std::move(old));
          }
        }
        std::move(kept).Run(good);
      },
      weak_.GetWeakPtr(), id, std::move(gone), std::move(kept)));
}

bool Chip::Remove(const Blob& id) {
  if (!std::erase_if(keys_, [&](const Key& key) { return key.id == id; })) {
    return false;
  }
  Save(base::DoNothing());
  return true;
}

void Chip::Hide(const std::string& site, const Blob& id) {
  for (Key& key : keys_) {
    if (key.site == site && key.id == id && !key.hidden) {
      key.hidden = true;
      Save(base::DoNothing());
    }
  }
}

void Chip::Keep(const std::string& site,
                const Blob& user,
                const std::vector<Blob>& ids) {
  bool changed = false;
  for (Key& key : keys_) {
    const bool hidden = !std::ranges::contains(ids, key.id);
    if (key.site == site && key.user == user && key.hidden != hidden) {
      key.hidden = hidden;
      changed = true;
    }
  }
  if (changed) {
    Save(base::DoNothing());
  }
}

void Chip::Rename(const std::string& site,
                  const Blob& user,
                  const std::string& name,
                  const std::string& full) {
  for (Key& key : keys_) {
    if (key.site == site && key.user == user &&
        (key.name != Shortened(name) || key.full != Shortened(full))) {
      key.name = Shortened(name);
      key.full = Shortened(full);
      Save(base::DoNothing());
    }
  }
}

std::string Chip::List() const {
  return Written(keys_, false);
}

ChipAuthenticator::ChipAuthenticator(EngineTab tab)
    : tab_(tab), options_(Supported()) {}

ChipAuthenticator::~ChipAuthenticator() {
  Cancel();
}

void ChipAuthenticator::InitializeAuthenticator(base::OnceClosure callback) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, std::move(callback));
}

void ChipAuthenticator::MakeCredential(
    device::CtapMakeCredentialRequest request,
    device::MakeCredentialOptions options,
    MakeCredentialCallback callback) {
  if (!std::ranges::contains(
          request.public_key_credential_params.public_key_credential_params(),
          kEs256,
          &device::PublicKeyCredentialParams::CredentialInfo::algorithm)) {
    std::move(callback).Run(MakeCredentialStatus::kNoCommonAlgorithms,
                            std::nullopt);
    return;
  }
  for (const Chip::Key& key : Chip::Get().Find(request.rp.id, false)) {
    if (Listed(request.exclude_list, key.id)) {
      std::move(callback).Run(
          MakeCredentialStatus::kUserConsentButCredentialExcluded,
          std::nullopt);
      return;
    }
  }
  if (request.user.id.empty() || request.user.id.size() > kLongestUser) {
    std::move(callback).Run(MakeCredentialStatus::kUserConsentDenied,
                            std::nullopt);
    return;
  }
  const std::string site = request.rp.id;
  const std::string name =
      Shortened(request.user.name.value_or(std::string()));
  request_ = Sign(tab_, site, name, {}, {},
                  base::BindOnce(&ChipAuthenticator::Made, weak_.GetWeakPtr(),
                                 std::move(request), std::move(callback)));
}

void ChipAuthenticator::Made(device::CtapMakeCredentialRequest request,
                             MakeCredentialCallback callback,
                             Blob sealed,
                             Blob point) {
  request_ = 0;
  const bool synced = point.size() == 66 && point.back() == 1;
  if (synced) {
    point.pop_back();
  }
  std::unique_ptr<device::PublicKey> open =
      sealed.empty() || point.size() != 65
          ? nullptr
          : device::PublicKey::FromRawP256UncompressedPoint(kEs256, point);
  if (!open) {
    std::move(callback).Run(MakeCredentialStatus::kUserConsentDenied,
                            std::nullopt);
    return;
  }
  Blob id(32);
  crypto::RandBytes(id);
  device::AuthenticatorMakeCredentialResponse response(
      device::FidoTransportProtocol::kInternal,
      device::AttestationObject(
          Statement(request.rp.id, true, synced,
                    device::AttestedCredentialData(
                        std::array<uint8_t, device::kAaguidLength>{}, id,
                        std::move(open))),
          std::make_unique<device::NoneAttestationStatement>()));
  response.is_resident_key = true;
  response.transports = {device::FidoTransportProtocol::kInternal};
  if (synced) {
    response.transports->Put(device::FidoTransportProtocol::kHybrid);
  }
  Chip::Get().Add(
      {id, request.rp.id, request.user.id,
       request.user.name.value_or(std::string()),
       request.user.display_name.value_or(std::string()), std::move(sealed),
       base::Time::Now(), false, false, true, synced},
      base::BindOnce(
          [](base::WeakPtr<ChipAuthenticator> self,
             MakeCredentialCallback callback,
             device::AuthenticatorMakeCredentialResponse response,
             bool kept) {
            if (!self) {
              return;
            }
            if (!kept) {
              std::move(callback).Run(MakeCredentialStatus::kUserConsentDenied,
                                      std::nullopt);
              return;
            }
            std::move(callback).Run(MakeCredentialStatus::kSuccess,
                                    std::move(response));
          },
          weak_.GetWeakPtr(), std::move(callback), std::move(response)));
}

void ChipAuthenticator::GetAssertion(device::CtapGetAssertionRequest request,
                                     device::CtapGetAssertionOptions options,
                                     GetAssertionCallback callback) {
  std::vector<Chip::Key> keys =
      Chip::Get().Find(request.rp_id, Checks(request));
  const auto key = std::ranges::find(keys, chosen_, &Chip::Key::id);
  if (key == keys.end() ||
      (!request.allow_list.empty() && !Listed(request.allow_list, key->id))) {
    std::move(callback).Run(
        GetAssertionStatus::kUserConsentButCredentialNotRecognized, {});
    return;
  }
  device::AuthenticatorData statement =
      Statement(request.rp_id, key->checked, key->synced, std::nullopt);
  const Blob data = ToSign(statement, request.client_data_hash);
  request_ = Sign(
      tab_, request.rp_id, key->name, key->sealed, data,
      base::BindOnce(
          [](base::WeakPtr<ChipAuthenticator> self, Chip::Key key,
             device::AuthenticatorData statement,
             GetAssertionCallback callback, Blob, Blob signature) {
            if (!self) {
              return;
            }
            self->request_ = 0;
            std::vector<device::AuthenticatorGetAssertionResponse> responses;
            if (signature.empty()) {
              std::move(callback).Run(GetAssertionStatus::kUserConsentDenied,
                                      std::move(responses));
              return;
            }
            device::AuthenticatorGetAssertionResponse response(
                std::move(statement), std::move(signature),
                device::FidoTransportProtocol::kInternal);
            response.credential = device::PublicKeyCredentialDescriptor(
                device::CredentialType::kPublicKey, key.id);
            response.user_entity = device::PublicKeyCredentialUserEntity(
                key.user,
                key.checked ? std::make_optional(key.name) : std::nullopt,
                key.checked ? std::make_optional(key.full) : std::nullopt);
            response.user_selected = true;
            responses.push_back(std::move(response));
            std::move(callback).Run(GetAssertionStatus::kSuccess,
                                    std::move(responses));
          },
          weak_.GetWeakPtr(), *key, std::move(statement),
          std::move(callback)));
}

void ChipAuthenticator::GetPlatformCredentialInfoForRequest(
    const device::CtapGetAssertionRequest& request,
    const device::CtapGetAssertionOptions& options,
    GetPlatformCredentialInfoForRequestCallback callback) {
  std::vector<device::DiscoverableCredentialMetadata> found;
  for (const Chip::Key& key : Chip::Get().Find(request.rp_id, Checks(request))) {
    if (request.allow_list.empty() || Listed(request.allow_list, key.id)) {
      found.emplace_back(GetType(), key.site, key.id,
                         device::PublicKeyCredentialUserEntity(
                             key.user, key.name, key.full),
                         std::nullopt);
    }
  }
  const Recognized any = found.empty() ? Recognized::kNoRecognizedCredential
                                       : Recognized::kHasRecognizedCredential;
  std::move(callback).Run(std::move(found), any);
}

void ChipAuthenticator::GetTouch(base::OnceClosure callback) {
  std::move(callback).Run();
}

void ChipAuthenticator::Cancel() {
  weak_.InvalidateWeakPtrs();
  Forget(std::exchange(request_, 0));
}

device::AuthenticatorType ChipAuthenticator::GetType() const {
  return device::AuthenticatorType::kOther;
}

std::string ChipAuthenticator::GetId() const {
  return kId;
}

std::optional<device::FidoTransportProtocol>
ChipAuthenticator::AuthenticatorTransport() const {
  return device::FidoTransportProtocol::kInternal;
}

const device::AuthenticatorSupportedOptions& ChipAuthenticator::Options()
    const {
  return options_;
}

base::WeakPtr<device::FidoAuthenticator> ChipAuthenticator::GetWeakPtr() {
  return weak_.GetWeakPtr();
}

ChipDiscovery::ChipDiscovery(EngineTab tab)
    : device::FidoDiscoveryBase(device::FidoTransportProtocol::kInternal),
      authenticator_(tab) {}

ChipDiscovery::~ChipDiscovery() = default;

void ChipDiscovery::Start() {
  Chip::Get().WhenReady(
      base::BindOnce(&ChipDiscovery::Ready, weak_.GetWeakPtr()));
}

void ChipDiscovery::Ready(bool ok) {
  if (!observer()) {
    return;
  }
  if (ok) {
    observer()->DiscoveryStarted(this, true, {&authenticator_});
  } else {
    observer()->DiscoveryStarted(this, false);
  }
}

}

void EnginePasskeys(void* context,
                    void (*done)(void* context, EngineText passkeys)) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Chip::Get().WhenReady(base::BindOnce(
      [](void* context, void (*done)(void*, EngineText), bool ok) {
        const std::string list =
            ok ? engine::Chip::Get().List() : std::string();
        done(context, engine::Text(list));
      },
      base::Unretained(context), base::Unretained(done)));
}

void EngineGivePasskey(const EnginePasskey* passkey,
                       void* context,
                       void (*done)(void* context, EngineText problem)) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Chip::Key key = {engine::Bytes(passkey->id),
                           std::string(engine::View(passkey->site)),
                           engine::Bytes(passkey->user),
                           std::string(engine::View(passkey->name)),
                           std::string(engine::View(passkey->full)),
                           engine::Bytes(passkey->key),
                           base::Time::Now(),
                           false,
                           true,
                           passkey->checked,
                           passkey->synced};
  engine::Chip::Get().WhenReady(base::BindOnce(
      [](engine::Chip::Key key, void* context,
         void (*done)(void*, EngineText), bool ok) {
        if (!ok || key.id.empty() || key.id.size() > engine::kLongestId ||
            key.user.size() > engine::kLongestUser ||
            key.sealed.empty() || key.sealed.size() > engine::kLongestKey ||
            !engine::IsSite(key.site) ||
            !engine::Chip::Get().Give(
                std::move(key),
                base::BindOnce(
                    [](void* context, void (*done)(void*, EngineText),
                       bool kept) {
                      done(context, engine::Text(kept ? "" : "not kept"));
                    },
                    base::Unretained(context), base::Unretained(done)))) {
          done(context, engine::Text("refused"));
        }
      },
      std::move(key), base::Unretained(context), base::Unretained(done)));
}

void EngineForgetPasskey(EngineText id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (const auto bytes = base::Base64Decode(engine::View(id))) {
    engine::Chip::Get().Remove(*bytes);
  }
}
