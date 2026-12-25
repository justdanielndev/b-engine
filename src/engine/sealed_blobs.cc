#include <stdint.h>

#include <optional>
#include <utility>

#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "components/services/storage/public/mojom/blob_storage_context.mojom.h"
#include "engine/sealed_files.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/data_pipe_drainer.h"
#include "net/base/net_errors.h"
#include "third_party/blink/public/mojom/blob/blob.mojom.h"

namespace content::indexed_db::level_db {
extern void (*g_seal_blob)(
    mojo::PendingRemote<blink::mojom::Blob>,
    const base::FilePath&,
    bool,
    uint64_t,
    base::OnceCallback<void(storage::mojom::WriteBlobToFileResult)>);
}

namespace engine {
namespace {

using Result = storage::mojom::WriteBlobToFileResult;
using Done = base::OnceCallback<void(Result)>;

class Keeping : public mojo::DataPipeDrainer::Client,
                public blink::mojom::BlobReaderClient {
 public:
  ~Keeping() override = default;

  static void Start(mojo::PendingRemote<blink::mojom::Blob> blob,
                    const base::FilePath& path,
                    bool flush,
                    uint64_t size,
                    Done done) {
    new Keeping(std::move(blob), path, flush, size, std::move(done));
  }

 private:
  Keeping(mojo::PendingRemote<blink::mojom::Blob> blob,
          const base::FilePath& path,
          bool flush,
          uint64_t size,
          Done done)
      : path_(path),
        flush_(flush),
        size_(size),
        done_(std::move(done)),
        blob_(std::move(blob)),
        output_(base::File(path,
                           base::File::FLAG_CREATE_ALWAYS |
                               base::File::FLAG_WRITE)) {
    mojo::ScopedDataPipeProducerHandle in;
    mojo::ScopedDataPipeConsumerHandle out;
    if (mojo::CreateDataPipe(nullptr, in, out) != MOJO_RESULT_OK) {
      drained_ = true;
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&Keeping::OnComplete,
                                    base::Unretained(this), net::ERR_FAILED, 0));
      return;
    }
    blob_->ReadAll(std::move(in), client_.BindNewPipeAndPassRemote());
    client_.set_disconnect_handler(
        base::BindOnce(&Keeping::OnComplete, base::Unretained(this),
                       net::ERR_ABORTED, 0));
    drainer_.emplace(this, std::move(out));
  }

  void OnDataAvailable(base::span<const uint8_t> data) override {
    got_ += data.size();
    output_.Write(data);
  }

  void OnDataComplete() override {
    drained_ = true;
    Finish();
  }

  void OnCalculatedSize(uint64_t, uint64_t) override {}

  void OnComplete(int32_t status, uint64_t) override {
    if (!status_) {
      status_ = status;
    }
    client_.reset();
    Finish();
  }

  void Finish() {
    if (!drained_ || !status_ || !done_) {
      return;
    }
    const bool written = output_.End(flush_);
    const Result result = *status_ != net::OK || got_ != size_
                              ? Result::kInvalidBlob
                          : written ? Result::kSuccess
                                    : Result::kIOError;
    if (result != Result::kSuccess) {
      base::DeleteFile(path_);
    }
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE, this);
    std::move(done_).Run(result);
  }

  const base::FilePath path_;
  const bool flush_;
  const uint64_t size_;
  Done done_;
  mojo::Remote<blink::mojom::Blob> blob_;
  mojo::Receiver<blink::mojom::BlobReaderClient> client_{this};
  std::optional<mojo::DataPipeDrainer> drainer_;
  SealedOutput output_;
  uint64_t got_ = 0;
  std::optional<int32_t> status_;
  bool drained_ = false;
};

}

void SealBlobs() {
  content::indexed_db::level_db::g_seal_blob = &Keeping::Start;
}

}
