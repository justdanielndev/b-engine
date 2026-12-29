#include "engine/hidden.h"

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/barrier_callback.h"
#include "base/base64url.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "base/values.h"
#include "engine/hidden.mojom.h"
#include "media/base/callback_registry.h"
#include "media/base/cdm_callback_promise.h"
#include "media/base/cdm_config.h"
#include "media/base/cdm_context.h"
#include "media/base/content_decryption_module.h"
#include "media/base/decoder_buffer.h"
#include "media/base/decryptor.h"
#include "media/base/video_decoder_config.h"
#include "media/base/video_frame.h"
#include "media/cdm/aes_decryptor.h"
#include "media/cdm/json_web_key.h"
#include "media/mojo/mojom/frame_interface_factory.mojom.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/generic_pending_receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace engine {
namespace {

using Exception = media::CdmPromise::Exception;

constexpr size_t kKey = 16;
constexpr size_t kMostKeys = 16;

class Openers {
 public:
  static Openers& Get() {
    static base::NoDestructor<Openers> openers;
    return *openers;
  }

  void Add(media::CdmContext* context, media::Decryptor* decryptor) {
    base::AutoLock lock(lock_);
    all_[context] = decryptor;
  }

  void Remove(media::CdmContext* context) {
    base::AutoLock lock(lock_);
    all_.erase(context);
  }

  media::Decryptor* Find(media::CdmContext* context) {
    base::AutoLock lock(lock_);
    auto found = all_.find(context);
    return found == all_.end() ? nullptr : found->second.get();
  }

 private:
  base::Lock lock_;
  std::map<raw_ptr<media::CdmContext>, raw_ptr<media::Decryptor>> all_
      GUARDED_BY(lock_);
};

class Module : public media::ContentDecryptionModule,
               public media::CdmContext {
 public:
  Module(mojo::PendingRemote<mojom::Keys> keys,
         const media::SessionClosedCB& closed,
         const media::SessionKeysChangeCB& changed,
         const media::SessionExpirationUpdateCB& expires)
      : keys_(std::move(keys)), changed_(changed) {
    inner_ = base::MakeRefCounted<media::AesDecryptor>(
        base::BindRepeating(&Module::Asked, weak_.GetWeakPtr()), closed,
        base::BindRepeating(&Module::Changed, weak_.GetWeakPtr()), expires);
    Openers::Get().Add(this, inner_->GetDecryptor());
  }

  void SetServerCertificate(
      const std::vector<uint8_t>& certificate,
      std::unique_ptr<media::SimpleCdmPromise> promise) override {
    promise->reject(Exception::NOT_SUPPORTED_ERROR, 0, std::string());
  }

  void CreateSessionAndGenerateRequest(
      media::CdmSessionType type,
      media::EmeInitDataType kind,
      const std::vector<uint8_t>& data,
      std::unique_ptr<media::NewSessionCdmPromise> promise) override {
    if (type != media::CdmSessionType::kTemporary ||
        kind == media::EmeInitDataType::UNKNOWN) {
      promise->reject(Exception::NOT_SUPPORTED_ERROR, 0, std::string());
      return;
    }
    auto [made, failed] = base::SplitOnceCallback(base::BindOnce(
        [](base::WeakPtr<Module> self,
           std::unique_ptr<media::NewSessionCdmPromise> promise,
           const std::string& session, std::optional<Exception> problem) {
          if (problem || !self) {
            promise->reject(problem.value_or(Exception::INVALID_STATE_ERROR), 0,
                            std::string());
          } else {
            self->opening_[session].promise = std::move(promise);
          }
        },
        weak_.GetWeakPtr(), std::move(promise)));
    inner_->CreateSessionAndGenerateRequest(
        type, kind, data,
        std::make_unique<media::CdmCallbackPromise<std::string>>(
            base::BindOnce(
                [](base::OnceCallback<void(const std::string&,
                                           std::optional<Exception>)> done,
                   const std::string& session) {
                  std::move(done).Run(session, std::nullopt);
                },
                std::move(made)),
            base::BindOnce(
                [](base::OnceCallback<void(const std::string&,
                                           std::optional<Exception>)> done,
                   Exception problem, uint32_t, const std::string&) {
                  std::move(done).Run(std::string(), problem);
                },
                std::move(failed))));
  }

  void LoadSession(
      media::CdmSessionType type,
      const std::string& session,
      std::unique_ptr<media::NewSessionCdmPromise> promise) override {
    promise->reject(Exception::NOT_SUPPORTED_ERROR, 0, std::string());
  }

  void UpdateSession(
      const std::string& session,
      const std::vector<uint8_t>& response,
      std::unique_ptr<media::SimpleCdmPromise> promise) override {
    promise->reject(Exception::NOT_SUPPORTED_ERROR, 0, std::string());
  }

  void CloseSession(
      const std::string& session,
      std::unique_ptr<media::SimpleCdmPromise> promise) override {
    inner_->CloseSession(session, std::move(promise));
  }

  void RemoveSession(
      const std::string& session,
      std::unique_ptr<media::SimpleCdmPromise> promise) override {
    inner_->RemoveSession(session, std::move(promise));
  }

  media::CdmContext* GetCdmContext() override { return this; }

  std::unique_ptr<media::CallbackRegistration> RegisterEventCB(
      EventCB callback) override {
    return inner_->RegisterEventCB(std::move(callback));
  }

 private:
  struct Opening {
    std::unique_ptr<media::NewSessionCdmPromise> promise;
    std::optional<std::pair<bool, media::CdmKeysInfo>> changed;
  };

  ~Module() override { Openers::Get().Remove(this); }

  void Asked(const std::string& session,
             media::CdmMessageType type,
             const std::vector<uint8_t>& message) {
    std::vector<std::vector<uint8_t>> ids;
    const std::optional<base::DictValue> request = base::JSONReader::ReadDict(
        base::as_string_view(message), base::JSON_PARSE_RFC);
    const base::ListValue* wanted =
        request ? request->FindList("kids") : nullptr;
    if (!wanted) {
      Refuse(session);
      return;
    }
    for (const base::Value& one : *wanted) {
      std::string id;
      if (one.is_string() &&
          base::Base64UrlDecode(
              one.GetString(),
              base::Base64UrlDecodePolicy::DISALLOW_PADDING, &id)) {
        ids.push_back(base::ToVector(base::as_byte_span(id)));
      }
    }
    if (ids.empty() || ids.size() > kMostKeys) {
      Refuse(session);
      return;
    }
    auto got = base::BarrierCallback<media::KeyIdAndKeyPair>(
        ids.size(),
        base::BindOnce(&Module::Got, weak_.GetWeakPtr(), session));
    for (const std::vector<uint8_t>& id : ids) {
      keys_->Get(id, mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                         base::BindOnce(
                             [](base::RepeatingCallback<void(
                                    media::KeyIdAndKeyPair)> got,
                                std::string id,
                                const std::vector<uint8_t>& key) {
                               got.Run({std::move(id),
                                        std::string(
                                            base::as_string_view(key))});
                             },
                             got, std::string(base::as_string_view(id))),
                         std::vector<uint8_t>()));
    }
  }

  void Got(const std::string& session, media::KeyIdAndKeyPairs keys) {
    std::erase_if(keys, [](const media::KeyIdAndKeyPair& one) {
      return one.second.size() != kKey;
    });
    if (keys.empty()) {
      Refuse(session);
      return;
    }
    const std::string set =
        media::GenerateJWKSet(keys, media::CdmSessionType::kTemporary);
    inner_->UpdateSession(
        session, base::ToVector(base::as_byte_span(set)),
        std::make_unique<media::CdmCallbackPromise<>>(
            base::BindOnce(&Module::Opened, weak_.GetWeakPtr(), session),
            base::BindOnce(
                [](base::WeakPtr<Module> self, const std::string& session,
                   Exception, uint32_t, const std::string&) {
                  if (self) {
                    self->Refuse(session);
                  }
                },
                weak_.GetWeakPtr(), session)));
  }

  void Opened(const std::string& session) {
    auto node = opening_.extract(session);
    if (node.empty()) {
      return;
    }
    node.mapped().promise->resolve(session);
    if (std::optional<std::pair<bool, media::CdmKeysInfo>>& changed =
            node.mapped().changed) {
      changed_.Run(session, changed->first, std::move(changed->second));
    }
  }

  void Refuse(const std::string& session) {
    auto node = opening_.extract(session);
    if (!node.empty()) {
      node.mapped().promise->reject(Exception::NOT_SUPPORTED_ERROR, 0,
                                    std::string());
    }
  }

  void Changed(const std::string& session,
               bool usable,
               media::CdmKeysInfo keys) {
    auto found = opening_.find(session);
    if (found == opening_.end()) {
      changed_.Run(session, usable, std::move(keys));
    } else {
      found->second.changed.emplace(usable, std::move(keys));
    }
  }

  mojo::Remote<mojom::Keys> keys_;
  const media::SessionKeysChangeCB changed_;
  std::map<std::string, Opening> opening_;
  scoped_refptr<media::AesDecryptor> inner_;
  base::WeakPtrFactory<Module> weak_{this};
};

class Factory : public media::CdmFactory {
 public:
  explicit Factory(media::mojom::FrameInterfaceFactory* frame)
      : frame_(frame) {}

  void Create(const media::CdmConfig& config,
              const media::SessionMessageCB& message,
              const media::SessionClosedCB& closed,
              const media::SessionKeysChangeCB& changed,
              const media::SessionExpirationUpdateCB& expires,
              media::CdmCreatedCB callback) override {
    scoped_refptr<media::ContentDecryptionModule> made;
    if (config.key_system == kHiddenKeys && frame_) {
      mojo::PendingRemote<mojom::Keys> keys;
      frame_->BindEmbedderReceiver(mojo::GenericPendingReceiver(
          keys.InitWithNewPipeAndPassReceiver()));
      made = base::MakeRefCounted<Module>(std::move(keys), closed, changed,
                                          expires);
    }
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(callback), made,
                       made ? media::CreateCdmStatus::kSuccess
                            : media::CreateCdmStatus::kUnsupportedKeySystem));
  }

 private:
  const raw_ptr<media::mojom::FrameInterfaceFactory> frame_;
};

class Decoder : public media::VideoDecoder {
 public:
  explicit Decoder(std::unique_ptr<media::VideoDecoder> inner)
      : inner_(std::move(inner)) {}

  ~Decoder() override {
    for (Item& item : queue_) {
      std::move(item.done).Run(media::DecoderStatus::Codes::kAborted);
    }
  }

  void Initialize(const media::VideoDecoderConfig& config,
                  bool low_delay,
                  media::CdmContext* context,
                  InitCB init,
                  const OutputCB& output,
                  const media::WaitingCB& waiting) override {
    event_.reset();
    opener_ = nullptr;
    stuck_ = false;
    waiting_ = waiting;
    if (config.is_encrypted()) {
      opener_ = context ? Openers::Get().Find(context) : nullptr;
      if (!opener_) {
        Later(base::BindOnce(
            std::move(init),
            media::DecoderStatus::Codes::kUnsupportedEncryptionMode));
        return;
      }
      event_ = context->RegisterEventCB(base::BindPostTaskToCurrentDefault(
          base::BindRepeating(&Decoder::Heard, weak_.GetWeakPtr())));
      hidden_ = true;
    }
    media::VideoDecoderConfig wanted = config;
    if (wanted.is_encrypted() != hidden_) {
      wanted.SetIsEncrypted(hidden_);
    }
    inner_->Initialize(
        wanted, low_delay, nullptr, std::move(init),
        hidden_ ? base::BindRepeating(&Hide, output) : output, waiting);
  }

  void Decode(scoped_refptr<media::DecoderBuffer> buffer,
              DecodeCB done) override {
    queue_.push_back({std::move(buffer), std::move(done)});
    Next();
  }

  void Reset(base::OnceClosure done) override {
    ++turn_;
    busy_ = false;
    stuck_ = false;
    for (Item& item : std::exchange(queue_, {})) {
      Later(base::BindOnce(std::move(item.done),
                           media::DecoderStatus::Codes::kAborted));
    }
    inner_->Reset(std::move(done));
  }

  bool NeedsBitstreamConversion() const override {
    return inner_->NeedsBitstreamConversion();
  }
  bool CanReadWithoutStalling() const override {
    return inner_->CanReadWithoutStalling();
  }
  int GetMaxDecodeRequests() const override {
    return inner_->GetMaxDecodeRequests();
  }
  bool FramesHoldExternalResources() const override {
    return inner_->FramesHoldExternalResources();
  }
  bool IsPlatformDecoder() const override {
    return inner_->IsPlatformDecoder();
  }
  bool SupportsDecryption() const override { return true; }
  media::VideoDecoderType GetDecoderType() const override {
    return inner_->GetDecoderType();
  }

 private:
  struct Item {
    scoped_refptr<media::DecoderBuffer> buffer;
    DecodeCB done;
  };

  static void Hide(const OutputCB& output,
                   scoped_refptr<media::VideoFrame> frame) {
    frame->metadata().protected_video = true;
    frame->metadata().hw_protected = true;
    output.Run(std::move(frame));
  }

  static void Later(base::OnceClosure task) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                             std::move(task));
  }

  void Next() {
    while (!busy_ && !stuck_ && !queue_.empty()) {
      const scoped_refptr<media::DecoderBuffer>& buffer =
          queue_.front().buffer;
      if (buffer->end_of_stream() || !buffer->decrypt_config()) {
        Pass(buffer);
        continue;
      }
      if (!opener_) {
        Fail();
        continue;
      }
      busy_ = true;
      opener_->Decrypt(
          media::Decryptor::kVideo, buffer,
          base::BindOnce(&Decoder::Open, weak_.GetWeakPtr(), turn_));
    }
  }

  void Open(int turn,
            media::Decryptor::Status status,
            scoped_refptr<media::DecoderBuffer> buffer) {
    if (turn != turn_) {
      return;
    }
    busy_ = false;
    if (status == media::Decryptor::kNoKey) {
      stuck_ = true;
      waiting_.Run(media::WaitingReason::kNoDecryptionKey);
      return;
    }
    if (status == media::Decryptor::kSuccess && buffer) {
      Pass(std::move(buffer));
    } else {
      Fail();
    }
    Next();
  }

  void Pass(scoped_refptr<media::DecoderBuffer> buffer) {
    DecodeCB done = std::move(queue_.front().done);
    queue_.pop_front();
    inner_->Decode(std::move(buffer), std::move(done));
  }

  void Fail() {
    Later(base::BindOnce(std::move(queue_.front().done),
                         media::DecoderStatus::Codes::kFailed));
    queue_.pop_front();
  }

  void Heard(media::CdmContext::Event event) {
    if (event == media::CdmContext::Event::kHasAdditionalUsableKey && stuck_) {
      stuck_ = false;
      Next();
    }
  }

  const std::unique_ptr<media::VideoDecoder> inner_;
  raw_ptr<media::Decryptor> opener_ = nullptr;
  std::unique_ptr<media::CallbackRegistration> event_;
  media::WaitingCB waiting_;
  std::deque<Item> queue_;
  int turn_ = 0;
  bool hidden_ = false;
  bool busy_ = false;
  bool stuck_ = false;
  base::WeakPtrFactory<Decoder> weak_{this};
};

}

std::unique_ptr<media::CdmFactory> HiddenKeys(
    media::mojom::FrameInterfaceFactory* frame) {
  return std::make_unique<Factory>(frame);
}

std::unique_ptr<media::VideoDecoder> HiddenDecoder(
    std::unique_ptr<media::VideoDecoder> decoder) {
  return decoder ? std::make_unique<Decoder>(std::move(decoder)) : nullptr;
}

media::SupportedVideoDecoderConfigs HiddenConfigs(
    media::SupportedVideoDecoderConfigs configs) {
  for (media::SupportedVideoDecoderConfig& config : configs) {
    config.allow_encrypted = true;
  }
  return configs;
}

}
