#include "engine/share.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/data_pipe_drainer.h"
#include "third_party/blink/public/mojom/blob/blob.mojom.h"
#include "third_party/blink/public/mojom/blob/serialized_blob.mojom.h"
#include "services/network/public/mojom/permissions_policy/permissions_policy_feature.mojom.h"
#include "url/gurl.h"

namespace engine {
namespace {

using blink::mojom::ShareError;

constexpr uint64_t kMostBytes = 256 * 1024 * 1024;
constexpr size_t kMostFiles = 20;
constexpr size_t kLongestText = 1 << 20;

using Files = std::vector<std::pair<std::string, std::string>>;

std::vector<std::string> Write(const base::FilePath& folder, Files files) {
  std::vector<std::string> paths;
  for (size_t i = 0; i < files.size(); ++i) {
    const base::FilePath place = folder.Append(base::NumberToString(i));
    const base::FilePath path =
        place.Append(base::FilePath(files[i].first).BaseName());
    if (!base::CreateDirectory(place) ||
        !base::WriteFile(path, files[i].second)) {
      return {};
    }
    paths.push_back(path.value());
  }
  return paths;
}

class Collector : public mojo::DataPipeDrainer::Client {
 public:
  using Done = base::OnceCallback<void(std::optional<Files>)>;

  Collector(std::vector<blink::mojom::SharedFilePtr> files, Done done)
      : files_(std::move(files)), done_(std::move(done)) {}

  void Next() {
    if (read_.size() == files_.size()) {
      std::move(done_).Run(std::move(read_));
      return;
    }
    blink::mojom::SharedFilePtr& file = files_[read_.size()];
    mojo::ScopedDataPipeProducerHandle in;
    mojo::ScopedDataPipeConsumerHandle out;
    if (!file->blob || !file->blob->blob ||
        mojo::CreateDataPipe(nullptr, in, out) != MOJO_RESULT_OK) {
      std::move(done_).Run(std::nullopt);
      return;
    }
    text_.clear();
    blob_.reset();
    blob_.Bind(std::move(file->blob->blob));
    blob_->ReadAll(std::move(in), mojo::NullRemote());
    drainer_ =
        std::make_unique<mojo::DataPipeDrainer>(this, std::move(out));
  }

 private:
  void OnDataAvailable(base::span<const uint8_t> data) override {
    if (text_.size() + data.size() <= kMostBytes) {
      text_.append(base::as_string_view(data));
    }
  }

  void OnDataComplete() override {
    const blink::mojom::SharedFilePtr& file = files_[read_.size()];
    if (text_.size() != file->blob->size) {
      std::move(done_).Run(std::nullopt);
      return;
    }
    read_.emplace_back(file->name.path().value(), std::move(text_));
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Collector::Next, weak_.GetWeakPtr()));
  }

  std::vector<blink::mojom::SharedFilePtr> files_;
  Files read_;
  std::string text_;
  mojo::Remote<blink::mojom::Blob> blob_;
  std::unique_ptr<mojo::DataPipeDrainer> drainer_;
  Done done_;
  base::WeakPtrFactory<Collector> weak_{this};
};

class Sharer final : public content::DocumentService<blink::mojom::ShareService> {
 public:
  Sharer(content::RenderFrameHost& frame,
         mojo::PendingReceiver<blink::mojom::ShareService> receiver,
         base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Sharer() override { Forget(request_); }

  void Share(const std::string& title,
             const std::string& text,
             const GURL& url,
             std::vector<blink::mojom::SharedFilePtr> files,
             ShareCallback callback) override {
    uint64_t bytes = 0;
    for (const auto& file : files) {
      bytes += file->blob ? file->blob->size : kMostBytes;
    }
    if (!callback_.is_null() || files.size() > kMostFiles ||
        title.size() + text.size() > kLongestText ||
        !render_frame_host().IsActive() ||
        !render_frame_host().IsFeatureEnabled(
            network::mojom::PermissionsPolicyFeature::kWebShare) ||
        bytes > kMostBytes ||
        (!url.is_empty() && !url.SchemeIsHTTPOrHTTPS())) {
      std::move(callback).Run(ShareError::PERMISSION_DENIED);
      return;
    }
    callback_ = std::move(callback);
    detail_ = {title, text, url.spec()};
    if (files.empty()) {
      Show({});
      return;
    }
    collector_ = std::make_unique<Collector>(
        std::move(files), base::BindOnce(&Sharer::Read, weak_.GetWeakPtr()));
    collector_->Next();
  }

  void Read(std::optional<Files> files) {
    if (!files) {
      collector_.reset();
      std::move(callback_).Run(ShareError::INTERNAL_ERROR);
      return;
    }
    const base::FilePath folder = Folder().Append("Shared").Append(
        base::NumberToString(NextRequest()));
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock()},
        base::BindOnce(&Write, folder, std::move(*files)),
        base::BindOnce(&Sharer::Show, weak_.GetWeakPtr()));
  }

  void Show(std::vector<std::string> paths) {
    collector_.reset();
    detail_.insert(detail_.end(), paths.begin(), paths.end());
    const EngineTab tab = Tab::IdOf(
        content::WebContents::FromRenderFrameHost(&render_frame_host()));
    if (!tab) {
      std::move(callback_).Run(ShareError::INTERNAL_ERROR);
      return;
    }
    request_ = Ask(tab, EngineAskShare, origin().Serialize(), Joined(detail_),
                   base::BindOnce(&Sharer::Answered, weak_.GetWeakPtr()));
  }

  void Answered(bool yes, const std::string&) {
    request_ = 0;
    std::move(callback_).Run(yes ? ShareError::OK : ShareError::CANCELED);
  }

  EngineRequest request_ = 0;
  std::vector<std::string> detail_;
  ShareCallback callback_;
  std::unique_ptr<Collector> collector_;
  base::WeakPtrFactory<Sharer> weak_{this};
};

}

void BindShare(content::RenderFrameHost* frame,
               mojo::PendingReceiver<blink::mojom::ShareService> receiver) {
  base::MakeSelfDeleting<Sharer>(*frame, std::move(receiver));
}

}
