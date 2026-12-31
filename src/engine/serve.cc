#include "engine/serve.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/byte_size.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/self_deleting.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/devtools_frontend_host.h"
#include "engine/host.h"
#include "engine/tools.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe_producer.h"
#include "mojo/public/cpp/system/data_pipe_utils.h"
#include "mojo/public/cpp/system/string_data_source.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/resource_request_body.h"
#include "services/network/public/cpp/self_deleting_url_loader_factory.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace engine {
namespace {

constexpr size_t kMostUpload = 8 << 20;

std::set<url::Origin>& Sites() {
  static base::NoDestructor<std::set<url::Origin>> sites;
  return *sites;
}

class Served;

std::map<EngineRequest, std::unique_ptr<Served>>& Requests() {
  static base::NoDestructor<std::map<EngineRequest, std::unique_ptr<Served>>>
      requests;
  return *requests;
}

std::optional<std::string> BodyOf(const network::ResourceRequest& request) {
  std::string body;
  if (request.request_body) {
    for (const network::DataElement& element :
         *request.request_body->elements()) {
      if (element.type() != network::DataElement::Tag::kBytes) {
        return std::nullopt;
      }
      body += element.As<network::DataElementBytes>().AsStringPiece();
      if (body.size() > kMostUpload) {
        return std::nullopt;
      }
    }
  }
  return body;
}

class Served : public network::mojom::URLLoader {
 public:
  Served(EngineRequest id,
         mojo::PendingReceiver<network::mojom::URLLoader> loader,
         int32_t request_id,
         uint32_t options,
         const network::ResourceRequest& request,
         mojo::PendingRemote<network::mojom::URLLoaderClient> client,
         const net::MutableNetworkTrafficAnnotationTag& annotation,
         mojo::PendingRemote<network::mojom::URLLoaderFactory> target)
      : id_(id),
        request_id_(request_id),
        options_(options),
        request_(request),
        annotation_(annotation),
        target_(std::move(target)),
        loader_(this, std::move(loader)),
        client_(std::move(client)) {
    client_.set_disconnect_handler(
        base::BindOnce(&Served::Gone, base::Unretained(this)));
  }

  Served(const Served&) = delete;
  Served& operator=(const Served&) = delete;
  ~Served() override = default;

  bool Start(int status, std::string_view headers) {
    if (started_ || status < 200 || status > 599) {
      return false;
    }
    auto head = network::mojom::URLResponseHead::New();
    head->headers = net::HttpResponseHeaders::TryToCreate(
        "HTTP/1.1 " + base::NumberToString(status) + "\r\n" +
        std::string(headers) + "\r\n");
    if (!head->headers) {
      return false;
    }
    head->headers->RemoveHeader("Set-Cookie");
    if (head->headers->IsRedirect(nullptr)) {
      return false;
    }
    head->headers->GetMimeTypeAndCharset(&head->mime_type, &head->charset);
    head->response_type = network::mojom::FetchResponseType::kBasic;
    head->request_time = head->response_time = base::Time::Now();
    mojo::ScopedDataPipeProducerHandle producer;
    mojo::ScopedDataPipeConsumerHandle consumer;
    if (mojo::CreateDataPipe(nullptr, producer, consumer) != MOJO_RESULT_OK) {
      return false;
    }
    started_ = true;
    producer_ = std::make_unique<mojo::DataPipeProducer>(std::move(producer));
    client_->OnReceiveResponse(std::move(head), std::move(consumer),
                               std::nullopt);
    return true;
  }

  size_t Bytes(std::string_view bytes) {
    if (started_ && !ended_ && !bytes.empty()) {
      waiting_ += bytes.size();
      total_ += bytes.size();
      chunks_.emplace_back(bytes);
      Pump();
    }
    return waiting_;
  }

  void Leave() {
    if (!started_ && request_.method != "GET" && request_.method != "HEAD") {
      Finish(net::ERR_CONNECTION_CLOSED);
      return;
    }
    End(false);
  }

  void End(bool ok) {
    if (ended_) {
      return;
    }
    if (!started_) {
      if (ok) {
        Finish(net::ERR_EMPTY_RESPONSE);
      } else {
        SendTheUsualWay();
      }
      return;
    }
    ended_ = true;
    if (!ok) {
      Finish(net::ERR_CONNECTION_CLOSED);
      return;
    }
    Pump();
  }

  void FollowRedirect(network::HttpRequestHeadersUpdateParams params,
                      const std::optional<GURL>& url) override {}
  void SetPriority(net::RequestPriority priority, int32_t value) override {}

 private:
  void Pump() {
    if (writing_) {
      return;
    }
    if (chunks_.empty()) {
      if (ended_) {
        Finish(net::OK);
      }
      return;
    }
    writing_ = true;
    current_ = std::move(chunks_.front());
    chunks_.pop_front();
    producer_->Write(
        std::make_unique<mojo::StringDataSource>(
            current_, mojo::StringDataSource::AsyncWritingMode::
                          STRING_MAY_BE_INVALIDATED_BEFORE_COMPLETION),
        base::BindOnce(&Served::Written, base::Unretained(this)));
  }

  void Written(MojoResult result) {
    writing_ = false;
    waiting_ -= current_.size();
    if (result != MOJO_RESULT_OK) {
      Gone();
      return;
    }
    Pump();
  }

  void SendTheUsualWay() {
    client_.set_disconnect_handler(base::OnceClosure());
    mojo::Remote<network::mojom::URLLoaderFactory> target(std::move(target_));
    target->CreateLoaderAndStart(loader_.Unbind(), request_id_, options_,
                                 request_, client_.Unbind(), annotation_);
    const EngineRequest id = id_;
    Requests().erase(id);
  }

  void Finish(int error) {
    producer_.reset();
    network::URLLoaderCompletionStatus status(error);
    status.encoded_data_length = base::ByteSize(total_);
    status.encoded_body_length = base::ByteSize(total_);
    status.decoded_body_length = base::ByteSize(total_);
    client_->OnComplete(status);
    const EngineRequest id = id_;
    Requests().erase(id);
  }

  void Gone() {
    const EngineRequest id = id_;
    Requests().erase(id);
    Host().dropped(id);
  }

  const EngineRequest id_;
  const int32_t request_id_;
  const uint32_t options_;
  const network::ResourceRequest request_;
  const net::MutableNetworkTrafficAnnotationTag annotation_;
  mojo::PendingRemote<network::mojom::URLLoaderFactory> target_;
  mojo::Receiver<network::mojom::URLLoader> loader_;
  mojo::Remote<network::mojom::URLLoaderClient> client_;
  std::unique_ptr<mojo::DataPipeProducer> producer_;
  std::deque<std::string> chunks_;
  std::string current_;
  size_t waiting_ = 0;
  uint64_t total_ = 0;
  bool started_ = false;
  bool ended_ = false;
  bool writing_ = false;
};

class Factory : public network::mojom::URLLoaderFactory {
 public:
  Factory(EngineTab tab,
          const url::Origin& site,
          mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
          mojo::PendingRemote<network::mojom::URLLoaderFactory> target)
      : tab_(tab), site_(site), target_(std::move(target)) {
    receivers_.Add(this, std::move(receiver));
    receivers_.set_disconnect_handler(
        base::BindRepeating(&Factory::Left, base::Unretained(this)));
    target_.set_disconnect_handler(
        base::BindOnce(&Factory::Lost, base::Unretained(this)));
  }

  Factory(const Factory&) = delete;
  Factory& operator=(const Factory&) = delete;

  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& annotation) override {
    std::optional<std::string> body;
    if (Sites().contains(site_) && request.request_initiator == site_ &&
        site_.IsSameOriginWith(request.url)) {
      body = BodyOf(request);
    }
    if (!body) {
      target_->CreateLoaderAndStart(std::move(loader), request_id, options,
                                    request, std::move(client), annotation);
      return;
    }
    const EngineRequest id = NextRequest();
    mojo::PendingRemote<network::mojom::URLLoaderFactory> target;
    target_->Clone(target.InitWithNewPipeAndPassReceiver());
    Requests().emplace(
        id, std::make_unique<Served>(id, std::move(loader), request_id,
                                     options, request, std::move(client),
                                     annotation, std::move(target)));
    const std::string headers = request.headers.ToString();
    const EngineFetch fetch = {Text(request.url.spec()), Text(request.method),
                               Text(headers), Text(*body)};
    Host().serve(tab_, id, &fetch);
  }

  void Clone(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver)
      override {
    receivers_.Add(this, std::move(receiver));
  }

 private:
  ~Factory() override = default;

  void Left() {
    if (receivers_.empty()) {
      delete this;
    }
  }

  void Lost() { delete this; }

  const EngineTab tab_;
  const url::Origin site_;
  mojo::ReceiverSet<network::mojom::URLLoaderFactory> receivers_;
  mojo::Remote<network::mojom::URLLoaderFactory> target_;
};

std::string_view TypeOf(std::string_view path) {
  static constexpr std::pair<std::string_view, std::string_view> kTypes[] = {
      {".js", "text/javascript"}, {".html", "text/html"},
      {".css", "text/css"},       {".svg", "image/svg+xml"},
      {".png", "image/png"},      {".avif", "image/avif"},
      {".json", "application/json"}, {".wasm", "application/wasm"},
  };
  for (const auto& [end, type] : kTypes) {
    if (path.ends_with(end)) {
      return type;
    }
  }
  return "application/octet-stream";
}

class ToolsFactory : public network::SelfDeletingURLLoaderFactory {
 public:
  ToolsFactory(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
               mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
               base::SelfDeletingPassKey key)
      : network::SelfDeletingURLLoaderFactory(std::move(receiver), key),
        target_(std::move(target)) {}

  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& annotation) override {
    if (request.url.host() != kToolsHost ||
        !request.url.SchemeIs(url::kHttpsScheme) ||
        request.url.path().empty()) {
      target_->CreateLoaderAndStart(std::move(loader), request_id, options,
                                    request, std::move(client), annotation);
      return;
    }
    mojo::Remote<network::mojom::URLLoaderClient> reply(std::move(client));
    const std::string path(request.url.path().substr(1));
    scoped_refptr<base::RefCountedMemory> bytes =
        content::DevToolsFrontendHost::GetFrontendResourceBytes(path);
    if (!bytes) {
      reply->OnComplete(
          network::URLLoaderCompletionStatus(net::ERR_FILE_NOT_FOUND));
      return;
    }
    const std::string body(base::as_string_view(*bytes));
    auto head = network::mojom::URLResponseHead::New();
    head->mime_type = std::string(TypeOf(path));
    head->charset = "utf-8";
    head->headers = net::HttpResponseHeaders::TryToCreate(
        "HTTP/1.1 200 OK\r\nContent-Type: " + head->mime_type +
        "; charset=utf-8\r\n\r\n");
    head->content_length = body.size();
    head->response_type = network::mojom::FetchResponseType::kBasic;
    mojo::ScopedDataPipeProducerHandle producer;
    mojo::ScopedDataPipeConsumerHandle consumer;
    if (mojo::CreateDataPipe(body.size() + 1, producer, consumer) !=
            MOJO_RESULT_OK ||
        !mojo::BlockingCopyFromString(body, producer)) {
      reply->OnComplete(
          network::URLLoaderCompletionStatus(net::ERR_INSUFFICIENT_RESOURCES));
      return;
    }
    reply->OnReceiveResponse(std::move(head), std::move(consumer),
                             std::nullopt);
    network::URLLoaderCompletionStatus status(net::OK);
    status.decoded_body_length = base::ByteSize(body.size());
    reply->OnComplete(status);
  }

 private:
  ~ToolsFactory() override = default;

  mojo::Remote<network::mojom::URLLoaderFactory> target_;
};

Served* Find(EngineRequest request) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto it = Requests().find(request);
  return it == Requests().end() ? nullptr : it->second.get();
}

}

void Intercept(EngineTab tab,
               const url::Origin& initiator,
               network::URLLoaderFactoryBuilder& builder) {
  if (!Sites().contains(initiator)) {
    return;
  }
  auto [receiver, remote] = builder.Append();
  new Factory(tab, initiator, std::move(receiver), std::move(remote));
}

void ServeNothing() {
  Sites().clear();
  std::vector<EngineRequest> all;
  for (const auto& [request, served] : Requests()) {
    all.push_back(request);
  }
  for (const EngineRequest request : all) {
    if (Served* served = Find(request)) {
      served->Leave();
    }
  }
}

}

namespace engine {

void ServeTools(network::URLLoaderFactoryBuilder& builder) {
  auto [receiver, remote] = builder.Append();
  base::MakeSelfDeleting<ToolsFactory>(std::move(receiver),
                                       std::move(remote));
}

}

bool EngineServe(EngineText site, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const GURL url(engine::View(site));
  if (!url.is_valid() || !url.SchemeIs(url::kHttpsScheme)) {
    return false;
  }
  const url::Origin origin = url::Origin::Create(url);
  if (on) {
    engine::Sites().insert(origin);
  } else {
    engine::Sites().erase(origin);
  }
  return true;
}

bool EngineServeStart(EngineRequest request,
                      int32_t status,
                      EngineText headers) {
  engine::Served* served = engine::Find(request);
  return served && served->Start(status, engine::View(headers));
}

size_t EngineServeBytes(EngineRequest request, EngineText bytes) {
  engine::Served* served = engine::Find(request);
  return served && bytes.bytes
             ? served->Bytes(std::string_view(bytes.bytes, bytes.length))
             : 0;
}

void EngineServeEnd(EngineRequest request, bool ok) {
  if (engine::Served* served = engine::Find(request)) {
    served->End(ok);
  }
}
