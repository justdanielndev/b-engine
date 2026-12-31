#ifndef ENGINE_CHIP_H_
#define ENGINE_CHIP_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "device/fido/authenticator_supported_options.h"
#include "device/fido/fido_authenticator.h"
#include "device/fido/fido_discovery_base.h"
#include "engine/engine.h"

namespace os_crypt_async {
class Encryptor;
}

namespace engine {

class Chip {
 public:
  using Bytes = std::vector<uint8_t>;

  struct Key {
    Bytes id;
    std::string site;
    Bytes user;
    std::string name;
    std::string full;
    Bytes sealed;
    base::Time made;
    bool hidden = false;
    bool given = false;
    bool checked = true;
    bool synced = false;
  };

  static Chip& Get();

  Chip();
  Chip(const Chip&) = delete;
  Chip& operator=(const Chip&) = delete;
  ~Chip();

  void Allow(bool on) { on_ = on; }
  bool on() const { return on_; }
  bool ready() const { return state_ == State::kReady; }
  void WhenReady(base::OnceCallback<void(bool)> callback);
  void Stop();

  std::vector<Key> Find(const std::string& site, bool checked) const;
  void Add(Key key, base::OnceCallback<void(bool)> kept);
  bool Give(Key key, base::OnceCallback<void(bool)> kept);
  bool Remove(const Bytes& id);
  void Hide(const std::string& site, const Bytes& id);
  void Keep(const std::string& site,
            const Bytes& user,
            const std::vector<Bytes>& ids);
  void Rename(const std::string& site,
              const Bytes& user,
              const std::string& name,
              const std::string& full);
  std::string List() const;

 private:
  enum class State { kNew, kLoading, kReady, kBroken };

  void Unlocked(scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void Loaded(State state, std::vector<Key> keys);
  void Save(base::OnceCallback<void(bool)> kept);

  bool on_ = false;
  State state_ = State::kNew;
  std::vector<Key> keys_;
  std::vector<base::OnceCallback<void(bool)>> waiting_;
  scoped_refptr<os_crypt_async::Encryptor> encryptor_;
  scoped_refptr<base::SequencedTaskRunner> files_;
  base::WeakPtrFactory<Chip> weak_{this};
};

class ChipAuthenticator : public device::FidoAuthenticator {
 public:
  explicit ChipAuthenticator(EngineTab tab);
  ~ChipAuthenticator() override;

  void Choose(Chip::Bytes id) { chosen_ = std::move(id); }

  void InitializeAuthenticator(base::OnceClosure callback) override;
  void MakeCredential(device::CtapMakeCredentialRequest request,
                      device::MakeCredentialOptions options,
                      MakeCredentialCallback callback) override;
  void GetAssertion(device::CtapGetAssertionRequest request,
                    device::CtapGetAssertionOptions options,
                    GetAssertionCallback callback) override;
  void GetPlatformCredentialInfoForRequest(
      const device::CtapGetAssertionRequest& request,
      const device::CtapGetAssertionOptions& options,
      GetPlatformCredentialInfoForRequestCallback callback) override;
  void GetTouch(base::OnceClosure callback) override;
  void Cancel() override;
  device::AuthenticatorType GetType() const override;
  std::string GetId() const override;
  std::optional<device::FidoTransportProtocol> AuthenticatorTransport()
      const override;
  const device::AuthenticatorSupportedOptions& Options() const override;
  base::WeakPtr<device::FidoAuthenticator> GetWeakPtr() override;
  base::WeakPtr<ChipAuthenticator> GetWeak() { return weak_.GetWeakPtr(); }

 private:
  void Made(device::CtapMakeCredentialRequest request,
            MakeCredentialCallback callback,
            Chip::Bytes sealed,
            Chip::Bytes point);

  const EngineTab tab_;
  const device::AuthenticatorSupportedOptions options_;
  Chip::Bytes chosen_;
  EngineRequest request_ = 0;
  base::WeakPtrFactory<ChipAuthenticator> weak_{this};
};

class ChipDiscovery : public device::FidoDiscoveryBase {
 public:
  explicit ChipDiscovery(EngineTab tab);
  ~ChipDiscovery() override;

  void Start() override;
  base::WeakPtr<ChipAuthenticator> authenticator() {
    return authenticator_.GetWeak();
  }

 private:
  void Ready(bool ok);

  ChipAuthenticator authenticator_;
  base::WeakPtrFactory<ChipDiscovery> weak_{this};
};

}

#endif
