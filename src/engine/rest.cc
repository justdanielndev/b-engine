#include "engine/rest.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/pickle.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "base/timer/timer.h"
#include "content/public/browser/back_forward_cache.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_entry_restore_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/session_storage_namespace_handle.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/result_codes.h"
#include "crypto/aead.h"
#include "crypto/hash.h"
#include "crypto/random.h"
#include "engine/host.h"
#include "engine/mate.h"
#include "engine/rest.mojom.h"
#include "engine/rest_lent.h"
#include "engine/sealed.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/x509_certificate.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "net/http/http_response_headers.h"
#include "net/ssl/ssl_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/page_state/page_state.h"
#include "third_party/zstd/src/lib/zstd.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr size_t kNonce = 12;
constexpr size_t kMost = 256 << 20;
constexpr int64_t kAll = 1 << 30;
constexpr int64_t kFree = int64_t{4} << 30;
constexpr base::TimeDelta kWriting = base::Seconds(15);
constexpr base::TimeDelta kLeaving = base::Seconds(6);
constexpr size_t kAtOnce = 4;
constexpr base::TimeDelta kOpening = base::Seconds(12);
constexpr base::TimeDelta kEcho = base::Milliseconds(700);
constexpr base::TimeDelta kEnding = base::Seconds(3);
constexpr base::TimeDelta kSensitive = base::Hours(24);
constexpr base::TimeDelta kMoment = base::Milliseconds(20);
constexpr int kPatience = 50;
constexpr char kBody[] = "<!doctype html>";

bool g_allowed = false;
int g_lending = 0;

using Heads = std::map<std::string, std::vector<uint8_t>>;

struct Page {
  std::string address;
  std::string signs;
  base::Time when;
  Heads heads;
  base::ReadOnlySharedMemoryRegion memory;
};

base::FilePath Place() {
  return Folder().Append("Rest");
}
bool IsName(std::string_view name) {
  return !name.empty() && name.size() <= 64 &&
         std::ranges::all_of(name, [](char c) {
           return base::IsAsciiAlphaNumeric(c) || c == '_' || c == '-';
         });
}

std::string NameOf(content::WebContents* contents) {
  for (const auto& [space, memory] :
       contents->GetController().GetSessionStorageNamespaceMap()) {
    if (space ==
        contents->GetPrimaryMainFrame()->GetStoragePartition()->GetConfig())
      return IsName(memory->id()) ? memory->id() : std::string();
  }
  return std::string();
}

bool Save(const base::FilePath& file,
          const std::vector<uint8_t>& key,
          const std::string& address,
          const std::string& signs,
          const Heads& heads,
          base::ReadOnlySharedMemoryRegion memory) {
  base::ReadOnlySharedMemoryMapping place = memory.Map();
  if (!place.IsValid() || !base::CreateDirectory(file.DirName()))
    return false;
  int64_t used = 0;
  base::FileEnumerator all(file.DirName(), false, base::FileEnumerator::FILES);
  for (base::FilePath one = all.Next(); !one.empty(); one = all.Next())
    used += all.GetInfo().GetSize();
  const std::optional<int64_t> left =
      base::SysInfo::AmountOfFreeDiskSpace(file.DirName());
  if (used > kAll || !left || *left < kFree) {
    return false;
  }
  const base::span<const uint8_t> bytes(place);
  base::Pickle head;
  head.WriteString(address);
  head.WriteString(signs);
  head.WriteInt64(
      base::Time::Now().ToDeltaSinceWindowsEpoch().InMicroseconds());
  head.WriteInt(static_cast<int>(heads.size()));
  for (const auto& [url, one] : heads) {
    head.WriteString(url);
    head.WriteData(one);
  }
  head.WriteUInt64(bytes.size());
  std::vector<uint8_t> packed(ZSTD_compressBound(bytes.size()));
  const size_t size = ZSTD_compress(packed.data(), packed.size(), bytes.data(),
                                    bytes.size(), 1);
  if (ZSTD_isError(size))
    return false;
  packed.resize(size);
  head.WriteData(packed);
  std::vector<uint8_t> sealed(kNonce);
  crypto::RandBytes(sealed);
  const std::vector<uint8_t> text = crypto::aead::Seal(
      crypto::aead::AES_256_GCM_SIV, key, base::as_byte_span(head), sealed,
      base::as_byte_span(file.BaseName().value()));
  sealed.insert(sealed.end(), text.begin(), text.end());
  const base::FilePath part = file.AddExtension("part");
  if (!base::WriteFile(part, sealed) ||
      !base::ReplaceFile(part, file, nullptr)) {
    base::DeleteFile(part);
    return false;
  }

  return true;
}

std::optional<Page> Fetch(const base::FilePath& file,
                          const std::vector<uint8_t>& key) {
  const std::optional<std::vector<uint8_t>> all = base::ReadFileToBytes(file);
  base::DeleteFile(file);
  if (!all || all->size() < kNonce)
    return std::nullopt;
  const auto [nonce, rest] = base::span(*all).split_at(kNonce);
  const std::optional<std::vector<uint8_t>> text =
      crypto::aead::Open(crypto::aead::AES_256_GCM_SIV, key, rest, nonce,
                         base::as_byte_span(file.BaseName().value()));
  if (!text)
    return std::nullopt;
  const base::Pickle head = base::Pickle::WithUnownedBuffer(*text);
  base::PickleIterator in(head);
  Page page;
  int count = 0;
  int64_t when = 0;
  if (!in.ReadString(&page.address) || !in.ReadString(&page.signs) ||
      !in.ReadInt64(&when) || !in.ReadInt(&count) || count < 0)
    return std::nullopt;
  page.when = base::Time::FromDeltaSinceWindowsEpoch(base::Microseconds(when));
  for (int n = 0; n < count; ++n) {
    std::string url;
    if (!in.ReadString(&url))
      return std::nullopt;
    const std::optional<base::span<const uint8_t>> one = in.ReadData();
    if (!one)
      return std::nullopt;
    page.heads.emplace(std::move(url),
                       std::vector<uint8_t>(one->begin(), one->end()));
  }
  uint64_t size = 0;
  if (!in.ReadUInt64(&size) || !size || size > kMost)
    return std::nullopt;
  const std::optional<base::span<const uint8_t>> packed = in.ReadData();
  if (!packed)
    return std::nullopt;
  base::MappedReadOnlyRegion place =
      base::ReadOnlySharedMemoryRegion::Create(size);
  if (!place.IsValid())
    return std::nullopt;
  const base::span<uint8_t> room(place.mapping);
  if (ZSTD_decompress(room.data(), size, packed->data(), packed->size()) !=
      size)
    return std::nullopt;
  page.memory = std::move(place.region);
  return page;
}

class Silent : public network::mojom::URLLoader {
 private:
  void FollowRedirect(network::HttpRequestHeadersUpdateParams params,
                      const std::optional<GURL>& url) override {}
  void SetPriority(net::RequestPriority priority, int32_t value) override {}
};

void Reply(network::mojom::URLResponseHeadPtr head,
           const network::ResourceRequest& request,
           mojo::PendingReceiver<network::mojom::URLLoader> loader,
           mojo::PendingRemote<network::mojom::URLLoaderClient> to) {
  mojo::Remote<network::mojom::URLLoaderClient> client(std::move(to));
  mojo::MakeSelfOwnedReceiver(std::make_unique<Silent>(), std::move(loader));
  mojo::ScopedDataPipeProducerHandle producer;
  mojo::ScopedDataPipeConsumerHandle consumer;
  const base::span<const uint8_t> body = base::byte_span_from_cstring(kBody);
  if (mojo::CreateDataPipe(body.size(), producer, consumer) != MOJO_RESULT_OK ||
      producer->WriteAllData(body) != MOJO_RESULT_OK) {
    client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_INSUFFICIENT_RESOURCES));
    return;
  }
  client->OnReceiveResponse(std::move(head), std::move(consumer), std::nullopt);
  client->OnComplete(network::URLLoaderCompletionStatus(net::OK));
}

std::vector<uint8_t> BytesOf(const network::mojom::URLResponseHead& head) {
  base::Pickle all;
  all.WriteString(head.headers ? head.headers->raw_headers() : std::string());
  all.WriteString(head.mime_type);
  all.WriteString(head.charset);
  all.WriteString(head.alpn_negotiated_protocol);
  all.WriteInt(static_cast<int>(head.connection_info));

  all.WriteString(head.remote_endpoint.address().IsValid()
                      ? head.remote_endpoint.ToStringWithoutPort()
                      : std::string());
  all.WriteInt(head.remote_endpoint.port());
  const bool sure = head.ssl_info && head.ssl_info->cert;
  all.WriteBool(sure);
  if (sure) {
    all.WriteUInt32(head.ssl_info->cert_status);
    all.WriteInt(head.ssl_info->connection_status);
    all.WriteInt(head.ssl_info->key_exchange_group);
    all.WriteInt(head.ssl_info->peer_signature_algorithm);
    all.WriteBool(head.ssl_info->is_issued_by_known_root);
    head.ssl_info->cert->Persist(&all);
  }
  return std::vector<uint8_t>(all.begin(), all.end());
}

network::mojom::URLResponseHeadPtr HeadOf(const std::vector<uint8_t>& bytes) {
  const base::Pickle all = base::Pickle::WithUnownedBuffer(bytes);
  base::PickleIterator in(all);
  auto head = network::mojom::URLResponseHead::New();
  std::string raw, place;
  int line = 0, port = 0;
  bool sure = false;
  if (!in.ReadString(&raw) || raw.empty() || !in.ReadString(&head->mime_type) ||
      !in.ReadString(&head->charset) ||
      !in.ReadString(&head->alpn_negotiated_protocol) || !in.ReadInt(&line) ||
      !in.ReadString(&place) || !in.ReadInt(&port) || !in.ReadBool(&sure))
    return nullptr;
  if (net::IPAddress address; address.AssignFromIPLiteral(place))
    head->remote_endpoint =
        net::IPEndPoint(address, static_cast<uint16_t>(port));
  head->connection_info = static_cast<net::HttpConnectionInfo>(line);
  if (sure) {
    net::SSLInfo ssl;
    uint32_t status = 0;
    int group = 0, sign = 0;
    if (!in.ReadUInt32(&status) || !in.ReadInt(&ssl.connection_status) ||
        !in.ReadInt(&group) || !in.ReadInt(&sign) ||
        !in.ReadBool(&ssl.is_issued_by_known_root))
      return nullptr;
    ssl.cert_status = status;
    ssl.key_exchange_group = group;
    ssl.peer_signature_algorithm = sign;
    ssl.cert = net::X509Certificate::CreateFromPickle(&in);
    if (!ssl.cert)
      return nullptr;
    head->ssl_info = std::move(ssl);
  }
  head->headers = base::MakeRefCounted<net::HttpResponseHeaders>(raw);
  head->request_time = head->response_time = head->original_response_time =
      base::Time::Now();
  for (const char* name :
       {"Clear-Site-Data", "Refresh", "Critical-CH", "Set-Cookie",
        "Content-Length", "Content-Encoding", "Link"})
    head->headers->RemoveHeader(name);
  return head;
}

void Signs(content::WebContents* contents,
           base::OnceCallback<void(const std::string&)> done) {
  net::CookieOptions all = net::CookieOptions::MakeAllInclusive();
  auto sum = base::BindOnce([](const net::CookieAccessResultList& cookies,
                               const net::CookieAccessResultList& left) {
               std::vector<std::string> own;
               for (const net::CookieWithAccessResult& one : cookies)
                 if (one.cookie.IsHttpOnly())
                   own.push_back(base::StrCat(
                       {one.cookie.Name(), "=", one.cookie.Value(), ";",
                        one.cookie.Domain(), one.cookie.Path()}));
               std::ranges::sort(own);
               return base::HexEncode(
                   crypto::hash::Sha256(base::JoinString(own, "\n")));
             }).Then(std::move(done));
  contents->GetPrimaryMainFrame()
      ->GetStoragePartition()
      ->GetCookieManagerForBrowserProcess()
      ->GetCookieList(contents->GetLastCommittedURL(), all,
                      net::CookiePartitionKeyCollection(), std::move(sum));
}

class Rest : public content::WebContentsObserver,
             public content::WebContentsUserData<Rest> {
 public:
  ~Rest() override { Drop(); }

  static Rest* Of(content::WebContents* contents) {
    CreateForWebContents(contents);
    return FromWebContents(contents);
  }

  void Write(base::TimeDelta limit, base::OnceCallback<void(bool)> done) {
    const std::string name = NameOf(web_contents());

    if (name.empty() || writing_ || Wakes() || !Fits()) {
      std::move(done).Run(false);
      return;
    }
    writing_ = true;
    spent_ = false;
    done_ = std::move(done);
    late_.Start(FROM_HERE, limit,
                base::BindOnce(&Rest::Wrote, base::Unretained(this), false));
    const net::HttpResponseHeaders* asks = web_contents()
                                               ->GetPrimaryMainFrame()
                                               ->GetLastResponseHead()
                                               ->headers.get();
    minds_ = asks->HasHeaderValue("cache-control", "no-store");
    leaves_ = limit < kWriting;
    Heads heads;
    content::RenderProcessHost* process =
        web_contents()->GetPrimaryMainFrame()->GetProcess();
    web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [&](content::RenderFrameHost* frame) {
          const network::mojom::URLResponseHead* head =
              frame->GetLastResponseHead();
          if (head && frame->GetProcess() == process &&
              frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
            heads.emplace(frame->GetLastCommittedURL().spec(), BytesOf(*head));
          }
        });
    web_contents()
        ->GetPrimaryMainFrame()
        ->GetRemoteAssociatedInterfaces()
        ->GetInterface(&asked_);
    auto got = mojo::WrapCallbackWithDefaultInvokeIfNotRun(
        base::BindOnce(&Rest::Got, weak_.GetWeakPtr(), name,
                       web_contents()->GetLastCommittedURL().spec(),
                       std::move(heads)),
        base::ReadOnlySharedMemoryRegion(), true);
    spent_ = true;
    asked_->Write(std::move(got));
  }

  bool Hold() {
    if (looked_ == Looking::kNow)
      return true;
    if (looked_ == Looking::kDone || Wakes())
      return false;
    const std::string name = NameOf(web_contents());
    if (name.empty())
      return false;
    looked_ = Looking::kNow;
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
        base::BindOnce(&Fetch, Place().Append(name), KeyBytes()),
        base::BindOnce(&Rest::Found, weak_.GetWeakPtr()));
    return true;
  }

  void Sleep() {
    sleeps_ = true;
    looked_ = Looking::kNot;
    web_contents()->GetPrimaryMainFrame()->GetProcess()->Shutdown(
        content::RESULT_CODE_KILLED);
    web_contents()->GetController().SetNeedsReload();
  }
  bool Rests() const { return sleeps_ || Wakes(); }
  bool Wants(content::RenderProcessHost* process) const {
    return Wakes() && !lent_.contains(process->GetDeprecatedID());
  }
  bool Wakes() const { return page_.has_value(); }

  void Launch(content::RenderProcessHost* process) {
    if (Wakes()) {
      lent_.insert(process->GetDeprecatedID());
      Lend(process->GetDeprecatedID(), page_->memory.Duplicate());
    }
  }

  network::mojom::URLResponseHeadPtr Head(const GURL& url) const {
    if (!Wakes())
      return nullptr;
    const auto at = page_->heads.find(url.spec());
    return at == page_->heads.end() ? nullptr : HeadOf(at->second);
  }

 private:
  friend class content::WebContentsUserData<Rest>;
  enum class Looking { kNot, kNow, kDone };

  explicit Rest(content::WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Rest>(*contents) {}

  static std::vector<uint8_t> KeyBytes() {
    const auto key = KeyFor("rest");
    return std::vector<uint8_t>(key.begin(), key.end());
  }

  bool Fits() {
    content::WebContents* contents = web_contents();
    content::RenderFrameHost* frame = contents->GetPrimaryMainFrame();
    content::NavigationEntry* entry =
        contents->GetController().GetLastCommittedEntry();
    const network::mojom::URLResponseHead* head = frame->GetLastResponseHead();
    const auto no = [](bool is) { return is; };
    if (no(!g_allowed || !Seals() ||
           contents->GetBrowserContext()->IsOffTheRecord()) ||
        no(contents->IsCrashed() || contents->WasDiscarded() ||
           contents->GetController().NeedsReload() ||
           !frame->IsRenderFrameLive()) ||
        no(!entry || entry->IsInitialEntry() ||
           entry->GetPageType() != content::PAGE_TYPE_NORMAL ||
           !frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) ||
        no(entry->GetHasPostData()) ||
        no(!contents->GetPrimaryMainFrame()->IsDOMContentLoaded() ||
           contents->GetController().GetPendingEntry()) ||
        no(!contents->GetInnerWebContents().empty() ||
           contents->IsBeingCaptured() || Mate::Of(contents) ||
           content::DevToolsAgentHost::IsDebuggerAttached(contents)) ||
        no(frame->GetSiteInstance()->GetRelatedActiveContentsCount() > 1) ||
        no(!head || !head->headers) ||
        no(head->ssl_info &&
           net::IsCertStatusError(head->ssl_info->cert_status)))
      return false;
    contents->GetController().GetBackForwardCache().Flush();
    bool alone = true;
    frame->GetProcess()->ForEachRenderFrameHost(
        [&](content::RenderFrameHost* one) {
          alone &= content::WebContents::FromRenderFrameHost(one) == contents;
        });

    return alone;
  }

  void Got(const std::string& name,
           const std::string& address,
           Heads heads,
           base::ReadOnlySharedMemoryRegion memory,
           bool spent) {
    spent_ = spent;

    if (!writing_)
      return;
    if (!memory.IsValid() || memory.GetSize() > kMost)
      return Wrote(false);
    auto keep = base::BindOnce(&Rest::Keep, weak_.GetWeakPtr(), name, address,
                               std::move(heads), std::move(memory));
    if (!minds_)
      return std::move(keep).Run(std::string());

    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<Rest> rest,
               base::OnceCallback<void(const std::string&)> keep) {
              if (rest)
                Signs(rest->web_contents(), std::move(keep));
            },
            weak_.GetWeakPtr(), std::move(keep)),
        leaves_ ? base::TimeDelta() : kEcho);
  }

  void Keep(const std::string& name,
            const std::string& address,
            Heads heads,
            base::ReadOnlySharedMemoryRegion memory,
            const std::string& signs) {
    if (!writing_)
      return;
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
         base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
        base::BindOnce(&Save, Place().Append(name), KeyBytes(), address, signs,
                       std::move(heads), std::move(memory)),
        base::BindOnce(&Rest::Wrote, weak_.GetWeakPtr()));
  }

  void Wrote(bool good) {
    if (!std::exchange(writing_, false))
      return;
    late_.Stop();
    asked_.reset();
    std::move(done_).Run(good || spent_);
  }

  void Found(std::optional<Page> page) {
    const bool ending = sleeps_ && web_contents()
                                       ->GetPrimaryMainFrame()
                                       ->GetProcess()
                                       ->IsInitializedAndNotDead();
    if ((ending || (page && web_contents()->GetContainerBounds().IsEmpty())) &&
        ++waited_ < kPatience) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(&Rest::Found, weak_.GetWeakPtr(), std::move(page)),
          kMoment);
      return;
    }
    waited_ = 0;
    if (page && !page->signs.empty()) {
      auto check =
          base::BindOnce(&Rest::Checked, weak_.GetWeakPtr(), std::move(page));
      Signs(web_contents(), std::move(check));
      return;
    }
    Use(std::move(page));
  }

  void Checked(std::optional<Page> page, const std::string& signs) {
    const base::TimeDelta age = base::Time::Now() - page->when;
    if (signs != page->signs || age > kSensitive || age.is_negative()) {
      page.reset();
    }
    Use(std::move(page));
  }

  void Use(std::optional<Page> page) {
    looked_ = Looking::kDone;
    content::NavigationController& history = web_contents()->GetController();
    content::NavigationEntry* entry = history.GetLastCommittedEntry();
    if (page && history.NeedsReload() && entry &&
        entry->GetURL().spec() == page->address) {
      page_ = std::move(page);
      state_ = entry->GetPageState();
      ++g_lending;
      late_.Start(FROM_HERE, kOpening,
                  base::BindOnce(&Rest::Fail, base::Unretained(this)));
    }

    sleeps_ = false;
    history.LoadIfNecessary();
  }

  void Drop() {
    if (page_) {
      page_.reset();
      --g_lending;
    }
    late_.Stop();
    asked_.reset();
    lent_.clear();
    committed_ = false;
  }

  void Fail() {
    if (!Wakes())
      return;

    const std::set<int> lent = lent_;
    Drop();
    web_contents()->Stop();

    content::RenderProcessHost* own =
        web_contents()->GetPrimaryMainFrame()->GetProcess();
    sleeps_ =
        lent.contains(own->GetDeprecatedID()) && own->IsInitializedAndNotDead();
    for (int id : lent)
      if (content::RenderProcessHost* process =
              content::RenderProcessHost::FromID(id))
        process->Shutdown(content::RESULT_CODE_KILLED);
    if (sleeps_)
      late_.Start(FROM_HERE, kEnding,
                  base::BindOnce(&Rest::Plain, base::Unretained(this)));
    else
      Plain();
  }

  void Plain() {
    late_.Stop();
    sleeps_ = false;
    content::NavigationController& history = web_contents()->GetController();
    if (content::NavigationEntry* entry = history.GetLastCommittedEntry()) {
      auto context = content::NavigationEntryRestoreContext::Create();
      entry->SetPageState(state_, context.get());
    }
    looked_ = Looking::kDone;
    history.SetNeedsReload();
    history.LoadIfNecessary();
  }

  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override {
    if (Wakes() && committed_)
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&Rest::Fail, weak_.GetWeakPtr()));
    else if (late_.IsRunning() && sleeps_)
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&Rest::Plain, weak_.GetWeakPtr()));
  }

  void Woke(bool good) {
    if (!good)
      return Fail();

    Drop();
  }

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (!Wakes() || !handle->IsInPrimaryMainFrame() ||
        handle->IsSameDocument() || committed_)
      return;
    if (!handle->HasCommitted())
      return;
    if (handle->IsErrorPage() || handle->GetURL().spec() != page_->address ||
        !lent_.contains(
            handle->GetRenderFrameHost()->GetProcess()->GetDeprecatedID())) {
      if (handle->GetURL().spec() != page_->address && !handle->IsErrorPage())
        return Drop();
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&Rest::Fail, weak_.GetWeakPtr()));
      return;
    }
    committed_ = true;
    handle->GetRenderFrameHost()->GetRemoteAssociatedInterfaces()->GetInterface(
        &asked_);
    asked_->Wait(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
        base::BindOnce(&Rest::Woke, weak_.GetWeakPtr()), false));
  }

  std::optional<Page> page_;
  blink::PageState state_;
  std::set<int> lent_;
  bool committed_ = false;
  bool writing_ = false;
  bool spent_ = false;
  bool minds_ = false;
  bool leaves_ = false;
  Looking looked_ = Looking::kNot;
  bool sleeps_ = false;
  int waited_ = 0;
  base::OnceCallback<void(bool)> done_;
  mojo::AssociatedRemote<mojom::Rest> asked_;
  base::OneShotTimer late_;
  base::WeakPtrFactory<Rest> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Rest);

class Answers : public content::URLLoaderRequestInterceptor {
 public:
  explicit Answers(base::WeakPtr<content::WebContents> contents)
      : contents_(std::move(contents)) {}

 private:
  void MaybeCreateLoader(const network::ResourceRequest& request,
                         content::BrowserContext* context,
                         LoaderCallback done) override {
    Rest* rest = contents_ ? Rest::FromWebContents(contents_.get()) : nullptr;
    network::mojom::URLResponseHeadPtr head =
        rest ? rest->Head(request.url) : nullptr;
    std::move(done).Run(head ? base::BindOnce(&Reply, std::move(head))
                             : RequestHandler());
  }

  base::WeakPtr<content::WebContents> contents_;
};

bool Waking(content::WebContents* contents) {
  Rest* rest = Rest::FromWebContents(contents);
  return rest && rest->Wakes();
}

bool HoldBack(content::RenderFrameHost* frame) {
  content::WebContents* contents =
      content::WebContents::FromRenderFrameHost(frame);
  return g_allowed && contents && frame->IsInPrimaryMainFrame() &&
         !contents->GetBrowserContext()->IsOffTheRecord() &&
         Rest::Of(contents)->Hold();
}

}

bool AllowRests(bool on) {
  const bool before = std::exchange(g_allowed, on && Seals());
  if (g_allowed)
    Holding() = &HoldBack;
  if (!on)
    base::ThreadPool::PostTask(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
        base::BindOnce(base::IgnoreResult(&base::DeletePathRecursively),
                       Place()));
  return g_allowed != before;
}

void MarkRests(content::RenderProcessHost* process, base::CommandLine* line) {
  if (g_allowed && process && !process->GetBrowserContext()->IsOffTheRecord())
    line->AppendSwitch("rests");
}

bool LendsRest() {
  return g_lending > 0;
}

bool WantsOther(content::RenderProcessHost* process) {
  bool wants = false;
  if (g_lending && process->IsInitializedAndNotDead()) {
    process->ForEachRenderFrameHost([&](content::RenderFrameHost* frame) {
      content::WebContents* contents =
          content::WebContents::FromRenderFrameHost(frame);
      Rest* rest = contents && frame->IsInPrimaryMainFrame()
                       ? Rest::FromWebContents(contents)
                       : nullptr;
      wants |= rest && rest->Wants(process);
    });
  }
  return wants;
}

void LendRest(content::RenderProcessHost* process) {
  if (!g_lending)
    return;

  content::FrameTreeNodeId frame(Choosing());
  process->ForEachRenderFrameHost([&](content::RenderFrameHost* one) {
    if (!frame && !one->GetParent())
      frame = one->GetFrameTreeNodeId();
  });
  content::WebContents* whose =
      content::WebContents::FromFrameTreeNodeId(frame);
  if (whose && whose->GetPrimaryMainFrame()->GetFrameTreeNodeId() != frame)
    whose = nullptr;

  if (Rest* rest = whose ? Rest::FromWebContents(whose) : nullptr)
    rest->Launch(process);
}

void EndRest(content::WebContents* contents) {
  Rest::Of(contents)->Sleep();
}

bool Resting(content::WebContents* contents) {
  Rest* rest = Rest::FromWebContents(contents);
  return rest && rest->Rests();
}

namespace {

struct Leaving : base::RefCounted<Leaving> {
  void Next() {
    while (at < left.size() &&
           (!left[at] || base::TimeTicks::Now() - since >= kLeaving))
      ++at;
    if (at >= left.size()) {
      if (!going && done)
        std::move(done).Run();
      return;
    }
    ++going;
    base::WeakPtr<content::WebContents> contents = left[at++];
    if (contents->GetVisibility() == content::Visibility::VISIBLE)
      contents->WasHidden();
    Rest::Of(contents.get())
        ->Write(kLeaving - (base::TimeTicks::Now() - since),
                base::BindOnce(&Leaving::Wrote, this, contents));
  }
  void Wrote(base::WeakPtr<content::WebContents> contents, bool ended) {
    if (ended && contents)
      EndRest(contents.get());
    --going;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Leaving::Next, this));
  }
  std::vector<base::WeakPtr<content::WebContents>> left;
  size_t at = 0, going = 0;
  base::OnceClosure done;
  const base::TimeTicks since = base::TimeTicks::Now();

 private:
  friend class base::RefCounted<Leaving>;
  ~Leaving() = default;
};
}

void WriteRest(content::WebContents* contents,
               base::OnceCallback<void(bool)> done) {
  if (!g_allowed) {
    std::move(done).Run(false);
    return;
  }
  Rest::Of(contents)->Write(kWriting, std::move(done));
}

void WriteRests(std::vector<content::WebContents*> all,
                base::OnceClosure done) {
  if (!g_allowed || all.empty()) {
    std::move(done).Run();
    return;
  }
  std::ranges::sort(all, std::greater<>(), [](content::WebContents* one) {
    return one->GetLastActiveTime();
  });
  auto last = base::MakeRefCounted<Leaving>();
  for (content::WebContents* contents : all)
    last->left.push_back(contents->GetWeakPtr());
  last->done = std::move(done);
  for (size_t n = 0; n < kAtOnce; ++n)
    last->Next();
}

void SweepRests(const std::vector<std::string>& names) {
  std::set<std::string> kept;
  for (const std::string& name : names)
    if (IsName(name))
      kept.insert(name);
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(
          [](const base::FilePath& place, const std::set<std::string>& kept) {
            base::FileEnumerator all(place, false, base::FileEnumerator::FILES);
            for (base::FilePath one = all.Next(); !one.empty();
                 one = all.Next())
              if (!kept.contains(one.BaseName().value()))
                base::DeleteFile(one);
          },
          Place(), std::move(kept)));
}

std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerRest(
    content::WebContents* contents) {
  return contents && Waking(contents)
             ? std::make_unique<Answers>(contents->GetWeakPtr())
             : nullptr;
}

}
