#include "engine/rest.h"

#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <atomic>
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
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/pickle.h"
#include "base/strings/strcat.h"
#include "base/synchronization/atomic_flag.h"
#include "base/synchronization/lock.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "base/timer/timer.h"
#include "base/values.h"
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
#include "content/public/browser/shared_worker_service.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/result_codes.h"
#include "crypto/aead.h"
#include "crypto/hash.h"
#include "crypto/hmac.h"
#include "crypto/random.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "engine/mate.h"
#include "engine/rest.mojom.h"
#include "engine/rest_lent.h"
#include "engine/sealed.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/schemeful_site.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/x509_certificate.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_change_dispatcher.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_partition_key.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "net/http/http_response_headers.h"
#include "net/ssl/ssl_info.h"
#include "services/network/public/cpp/request_destination.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/page_state/page_state.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom.h"
#include "third_party/zstd/src/lib/zstd.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr size_t kNonce = 12;
constexpr size_t kMost = 256 << 20;
constexpr int64_t kAll = 1 << 30;
constexpr int64_t kFree = int64_t{2} << 30;
constexpr base::TimeDelta kWriting = base::Seconds(15);
constexpr base::TimeDelta kLeaving = base::Seconds(6);
constexpr size_t kAtOnce = 4;
constexpr base::TimeDelta kOpening = base::Seconds(12);
constexpr base::TimeDelta kEcho = base::Milliseconds(700);
constexpr base::TimeDelta kEnding = base::Seconds(3);
constexpr base::TimeDelta kSensitive = base::Hours(24);
constexpr base::TimeDelta kMoment = base::Milliseconds(20);
constexpr int kPatience = 50;
constexpr int kForm = 0x72657332;
constexpr base::TimeDelta kTrying = base::Seconds(10);
constexpr char kBody[] = "<!doctype html>";

bool g_allowed = false;
int g_lending = 0;
std::atomic<int> g_cleared = 0;
std::set<int>& Written() {
  static base::NoDestructor<std::set<int>> all;
  return *all;
}

base::Lock& Door() {
  static base::NoDestructor<base::Lock> door;
  return *door;
}
using Stale = base::RefCountedData<base::AtomicFlag>;

std::set<int>& Spoiled() {
  static base::NoDestructor<std::set<int>> all;
  return *all;
}
std::set<int>& Parting() {
  static base::NoDestructor<std::set<int>> all;
  return *all;
}

using Heads = std::map<std::string, std::vector<uint8_t>>;

struct Page {
  std::string address;
  std::string lock;
  std::string signs;
  std::vector<std::string> marks;
  bool posted = false;
  base::Time when;
  Heads heads;
  base::ReadOnlySharedMemoryRegion memory;
};

base::FilePath Place() {
  return Folder().Append("Rest");
}

std::string NameOf(content::WebContents* contents) {
  for (const auto& [space, memory] :
       contents->GetController().GetSessionStorageNamespaceMap()) {
    if (space ==
        contents->GetPrimaryMainFrame()->GetStoragePartition()->GetConfig())
      return IsMemory(memory->id()) ? memory->id() : std::string();
  }
  return std::string();
}

std::string MarkOf(const std::string& domain) {
  return base::HexEncodeLower(
      base::span(
          crypto::hmac::SignSha256(KeyFor("rest"), base::as_byte_span(domain)))
          .first<8>());
}
std::string DomainOf(const GURL& url) {
  const std::string domain =
      net::registry_controlled_domains::GetDomainAndRegistry(
          url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return domain.empty() ? url.GetHost() : domain;
}
std::string FileOf(const std::string& name, const GURL& url) {
  return base::StrCat({name, ".", MarkOf(DomainOf(url))});
}

void Erase(const std::string& which) {
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
      base::BindOnce(
          [](const base::FilePath& place, const std::string& which) {
            base::AutoLock alone(Door());
            base::FileEnumerator all(place, false, base::FileEnumerator::FILES);
            for (base::FilePath one = all.Next(); !one.empty();
                 one = all.Next()) {
              const std::string name = one.BaseName().value();
              if (which.empty() ||
                  (which[0] == '.' ? name.contains(which)
                                   : name.starts_with(which + ".")))
                base::DeleteFile(one);
            }
          },
          Place(), which));
}

bool Save(const base::FilePath& file,
          const std::vector<uint8_t>& key,
          const std::string& address,
          const std::string& lock,
          const std::string& signs,
          const std::vector<std::string>& marks,
          base::Time when,
          bool posted,
          const Heads& heads,
          base::ReadOnlySharedMemoryRegion memory,
          scoped_refptr<Stale> stale,
          int cleared) {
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
  head.WriteInt(kForm);
  head.WriteString(address);
  head.WriteString(lock);
  head.WriteString(signs);
  head.WriteInt(static_cast<int>(marks.size()));
  for (const std::string& one : marks)
    head.WriteString(one);
  head.WriteBool(posted);
  head.WriteInt64(when.ToDeltaSinceWindowsEpoch().InMicroseconds());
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
  const bool written = base::WriteFile(part, sealed);
  base::AutoLock alone(Door());
  if (!written || stale->data.IsSet() || g_cleared != cleared ||
      !base::ReplaceFile(part, file, nullptr)) {
    base::DeleteFile(part);
    return false;
  }

  return true;
}

bool IsPlain(const base::FilePath& file) {
  struct stat info;
  return !lstat(file.value().c_str(), &info) && S_ISREG(info.st_mode) &&
         info.st_size <= static_cast<int64_t>(kMost) * 2;
}

std::optional<Page> Fetch(const base::FilePath& file,
                          const std::vector<uint8_t>& key) {
  const std::optional<std::vector<uint8_t>> all =
      IsPlain(file) ? base::ReadFileToBytes(file) : std::nullopt;
  base::FileEnumerator same(file.DirName(), false, base::FileEnumerator::FILES,
                            file.BaseName().RemoveExtension().value() + ".*");
  for (base::FilePath one = same.Next(); !one.empty(); one = same.Next())
    base::DeleteFile(one);
  if (!all || all->size() < kNonce || base::PathExists(file))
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
  int form = 0, marks = 0, count = 0;
  int64_t when = 0;
  if (!in.ReadInt(&form) || form != kForm || !in.ReadString(&page.address) ||
      !in.ReadString(&page.lock) || !in.ReadString(&page.signs) ||
      !in.ReadInt(&marks) || marks < 0)
    return std::nullopt;
  for (int n = 0; n < marks; ++n) {
    std::string one;
    if (!in.ReadString(&one))
      return std::nullopt;
    page.marks.push_back(std::move(one));
  }
  if (!in.ReadBool(&page.posted) || !in.ReadInt64(&when) ||
      !in.ReadInt(&count) || count < 0)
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

bool IsCheck(std::string_view name) {
  static constexpr std::string_view kWhole[] = {
      "__cf_bm", "_cfuvid", "cf_clearance", "ak_bmsc", "bm_sv",        "bm_sz",
      "bm_mi",   "_abck",   "datadome",     "reese84", "aws-waf-token"};
  static constexpr std::string_view kStart[] = {"incap_ses_", "visid_incap_",
                                                "nlbi_", "__ddg"};
  return std::ranges::contains(kWhole, name) ||
         std::ranges::any_of(kStart, [&](std::string_view start) {
           return name.starts_with(start);
         });
}

struct Signed {
  std::string sum;
  std::vector<std::string> marks;
  base::Time when;
};
std::string MarkOfCookie(const net::CanonicalCookie& one) {
  return base::StrCat({one.Name(), ";", one.Domain(), one.Path(),
                       one.IsPartitioned() ? ";own" : ""});
}
void Signs(content::WebContents* contents,
           base::OnceCallback<void(std::optional<Signed>)> done) {
  net::CookieOptions all = net::CookieOptions::MakeAllInclusive();
  auto sum = mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(done),
                                                         std::nullopt);
  auto see = base::BindOnce(
      [](base::Time when, base::OnceCallback<void(std::optional<Signed>)> done,
         const net::CookieAccessResultList& cookies,
         const net::CookieAccessResultList& left) {
        Signed now;
        now.when = when;
        std::vector<std::string> own;
        for (const net::CookieWithAccessResult& one : cookies)
          if (one.cookie.IsHttpOnly()) {
            own.push_back(
                base::StrCat({one.cookie.Name(), "=", one.cookie.Value(), ";",
                              one.cookie.Domain(), one.cookie.Path()}));
            if (!IsCheck(one.cookie.Name()))
              now.marks.push_back(MarkOfCookie(one.cookie));
          }
        std::ranges::sort(own);
        now.sum =
            base::HexEncode(crypto::hash::Sha256(base::JoinString(own, "\n")));
        std::move(done).Run(std::move(now));
      },
      base::Time::Now(), std::move(sum));
  const GURL url = contents->GetLastCommittedURL();
  const auto own = net::CookiePartitionKey::FromStorageKeyComponents(
      net::SchemefulSite(url),
      net::CookiePartitionKey::AncestorChainBit::kSameSite, std::nullopt);
  contents->GetPrimaryMainFrame()
      ->GetStoragePartition()
      ->GetCookieManagerForBrowserProcess()
      ->GetCookieList(url, all, net::CookiePartitionKeyCollection(own),
                      std::move(see));
}

class Gone : public network::mojom::CookieChangeListener {
 public:
  static Gone& Get() {
    static base::NoDestructor<Gone> gone;
    return *gone;
  }

  void Watch(content::StoragePartition* partition) {
    Open();
    const std::string space = SpaceOf(partition);
    if (!watched_.insert(space).second)
      return;
    mojo::PendingRemote<network::mojom::CookieChangeListener> listener;
    ears_.Add(this, listener.InitWithNewPipeAndPassReceiver(), space);
    partition->GetCookieManagerForBrowserProcess()->AddGlobalChangeListener(
        std::move(listener));
  }

  void WhenOpen(base::OnceClosure then) {
    Open();
    if (open_)
      std::move(then).Run();
    else
      waiting_.push_back(std::move(then));
  }
  bool Since(content::StoragePartition* partition,
             const std::string& mark,
             base::Time when) const {
    const auto at = all_.find(SpaceOf(partition) + "\n" + mark);
    return at != all_.end() && at->second >= when;
  }
  void Clear() {
    all_.clear();
    Keep();
  }

 private:
  friend class base::NoDestructor<Gone>;
  Gone() {
    ears_.set_disconnect_handler(base::BindRepeating(
        [](Gone* gone) { gone->watched_.erase(gone->ears_.current_context()); },
        base::Unretained(this)));
  }
  ~Gone() override = default;

  static base::FilePath File() { return Folder().Append("Gone"); }
  static std::string SpaceOf(content::StoragePartition* partition) {
    return partition->GetConfig().partition_domain() + "/" +
           partition->GetConfig().partition_name();
  }

  void OnCookieChange(const net::CookieChangeInfo& change) override {
    switch (change.cause) {
      case net::CookieChangeCause::EXPLICIT:
      case net::CookieChangeCause::UNKNOWN_DELETION:
      case net::CookieChangeCause::EXPIRED:
      case net::CookieChangeCause::EVICTED:
      case net::CookieChangeCause::EXPIRED_OVERWRITE:
        break;
      default:
        return;
    }
    if (!change.cookie.IsHttpOnly() || IsCheck(change.cookie.Name()))
      return;
    all_[ears_.current_context() + "\n" + MarkOfCookie(change.cookie)] =
        base::Time::Now();
    if (!later_.IsRunning())
      later_.Start(FROM_HERE, kSoon,
                   base::BindOnce(&Gone::Keep, base::Unretained(this)));
  }

  void Open() {
    if (std::exchange(opening_, true))
      return;
    const auto key = KeyFor("gone");
    files_->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&ReadKept, File(),
                       std::vector<uint8_t>(key.begin(), key.end())),
        base::BindOnce(&Gone::Take, base::Unretained(this)));
  }
  void Take(const std::string& text) {
    if (const std::optional<base::DictValue> read =
            base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC)) {
      for (const auto [mark, when] : *read)
        if (when.is_double() || when.is_int())
          all_.try_emplace(
              mark, base::Time::FromSecondsSinceUnixEpoch(when.GetDouble()));
    }
    open_ = true;
    for (base::OnceClosure& one : std::exchange(waiting_, {}))
      std::move(one).Run();
  }
  void Keep() {
    if (!open_ || !Seals())
      return;
    std::vector<std::pair<base::Time, std::string>> order;
    for (const auto& [mark, when] : all_)
      order.emplace_back(when, mark);
    std::ranges::sort(order, std::greater<>());
    base::DictValue out;
    for (const auto& [when, mark] : order) {
      if (out.size() >= kMostGone || base::Time::Now() - when > kGoneFor)
        all_.erase(mark);
      else
        out.Set(mark, when.InSecondsFSinceUnixEpoch());
    }
    const auto key = KeyFor("gone");
    files_->PostTask(
        FROM_HERE, base::BindOnce(&WriteKept, File(),
                                  std::vector<uint8_t>(key.begin(), key.end()),
                                  base::WriteJson(out).value_or("{}")));
  }

  static constexpr base::TimeDelta kSoon = base::Milliseconds(300);
  static constexpr base::TimeDelta kGoneFor = base::Days(90);
  static constexpr size_t kMostGone = 3000;
  std::map<std::string, base::Time> all_;
  std::set<std::string> watched_;
  std::vector<base::OnceClosure> waiting_;
  bool opening_ = false;
  bool open_ = false;
  mojo::ReceiverSet<network::mojom::CookieChangeListener, std::string> ears_;
  base::OneShotTimer later_;
  const scoped_refptr<base::SequencedTaskRunner> files_ =
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
};

bool IsNo(int status) {
  return std::ranges::contains(std::array{401, 403, 407, 419, 429, 440, 498},
                               status);
}

bool Shared(content::StoragePartition* partition,
            content::ChildProcessId process) {
  struct Look : content::SharedWorkerService::Observer {
    void OnWorkerCreated(const blink::SharedWorkerToken& token,
                         content::ChildProcessId at,
                         const url::Origin& origin,
                         const base::UnguessableToken& tools) override {
      found |= at == process;
    }
    void OnBeforeWorkerDestroyed(
        const blink::SharedWorkerToken& token) override {}
    void OnClientAdded(const blink::SharedWorkerToken& token,
                       content::GlobalRenderFrameHostId frame) override {}
    void OnClientRemoved(const blink::SharedWorkerToken& token,
                         content::GlobalRenderFrameHostId frame) override {}
    content::ChildProcessId process;
    bool found = false;
  } look;
  look.process = process;
  partition->GetSharedWorkerService()->EnumerateSharedWorkers(&look);
  return look.found;
}

class Rest : public content::WebContentsObserver,
             public content::WebContentsUserData<Rest> {
 public:
  ~Rest() override {
    weak_.InvalidateWeakPtrs();
    writing_ = false;
    Drop();
    Written().erase(written_);
    if (done_)
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(done_), Rested::kGone));
  }

  static Rest* Of(content::WebContents* contents) {
    CreateForWebContents(contents);
    return FromWebContents(contents);
  }

  void Write(base::TimeDelta limit, base::OnceCallback<void(Rested)> done) {
    const std::string name = NameOf(web_contents());

    if (writing_) {
      if (limit < kWriting) {
        leaves_ = true;
        late_.Start(
            FROM_HERE, limit,
            base::BindOnce(&Rest::Wrote, base::Unretained(this), false));
      }
      done_ = base::BindOnce(
          [](base::OnceCallback<void(Rested)> first,
             base::OnceCallback<void(Rested)> second, Rested how) {
            std::move(first).Run(how);
            std::move(second).Run(how == Rested::kNot ? how : Rested::kGone);
          },
          std::move(done_), std::move(done));
      return;
    }
    leaves_ = limit < kWriting;
    if (name.empty() || Wakes() || !Fits()) {
      if (!name.empty() && !Wakes() &&
          web_contents()->GetPrimaryMainFrame()->IsRenderFrameLive() &&
          !web_contents()->WasDiscarded() &&
          !web_contents()->GetController().NeedsReload())
        Erase(name);
      std::move(done).Run(Rested::kNot);
      return;
    }
    file_ = FileOf(name, web_contents()->GetLastCommittedURL());
    here_ = web_contents()->GetPrimaryMainFrame()->GetWeakDocumentPtr();
    written_ =
        web_contents()->GetPrimaryMainFrame()->GetProcess()->GetDeprecatedID();
    Written().insert(written_);
    cleared_ = g_cleared;
    forgotten_ = false;
    stale_ = base::MakeRefCounted<Stale>();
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
    posted_ = web_contents()
                  ->GetController()
                  .GetLastCommittedEntry()
                  ->GetHasPostData();
    Heads heads;
    content::RenderProcessHost* process =
        web_contents()->GetPrimaryMainFrame()->GetProcess();
    web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [&](content::RenderFrameHost* frame) {
          const network::mojom::URLResponseHead* head =
              frame->GetLastResponseHead();
          bool ours = true;
          for (content::RenderFrameHost* one = frame; one;
               one = one->GetParent())
            ours &= one->GetProcess() == process;
          if (head && ours &&
              frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
            heads.emplace(frame->GetLastCommittedURL().spec(), BytesOf(*head));
          }
        });
    web_contents()
        ->GetPrimaryMainFrame()
        ->GetRemoteAssociatedInterfaces()
        ->GetInterface(&asked_);
    auto got = mojo::WrapCallbackWithDefaultInvokeIfNotRun(
        base::BindOnce(&Rest::Got, weak_.GetWeakPtr(),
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
    cleared_ = g_cleared;
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
        base::BindOnce(
            &Fetch,
            Place().Append(FileOf(name, web_contents()->GetLastCommittedURL())),
            KeyBytes()),
        base::BindOnce(&Rest::Found, weak_.GetWeakPtr()));
    return true;
  }

  void Forget() {
    forgotten_ = true;
    if (writing_)
      stale_->data.Set();
    if (const std::string name = NameOf(web_contents());
        !name.empty() && !writing_)
      Erase(name);
    Fail();
  }

  void Arrived() {
    born_.reset();
    Signs(web_contents(),
          base::BindOnce(
              [](base::WeakPtr<Rest> rest, content::WeakDocumentPtr page,
                 std::optional<Signed> signs) {
                if (rest && page.AsRenderFrameHostIfValid() ==
                                rest->web_contents()->GetPrimaryMainFrame())
                  rest->born_ = std::move(signs);
              },
              weak_.GetWeakPtr(),
              web_contents()->GetPrimaryMainFrame()->GetWeakDocumentPtr()));
  }
  bool forgotten() const { return forgotten_; }
  bool anew() const { return anew_; }
  int refused() const { return refused_; }

  void Sleep() {
    sleeps_ = true;
    looked_ = Looking::kNot;

    Parting().insert(
        web_contents()->GetPrimaryMainFrame()->GetProcess()->GetDeprecatedID());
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
    if (!Wakes() || committed_)
      return;
    const bool same =
        ToStep() &&
        GoingTo(web_contents()->GetPrimaryMainFrame()) == page_->address &&
        LockOf(process) == page_->lock;

    if (!same)
      return;
    lent_.insert(process->GetDeprecatedID());
    Given().insert(process->GetDeprecatedID());
    Lend(process->GetDeprecatedID(), page_->memory.Duplicate());
  }

  network::mojom::URLResponseHeadPtr Head(const GURL& url, bool main) const {
    if (!Wakes() || (main && (committed_ || !ToStep())))
      return nullptr;
    const auto at = std::ranges::find_if(page_->heads, [&](const auto& one) {
      return GURL(one.first).EqualsIgnoringRef(url);
    });
    return at == page_->heads.end() ? nullptr : HeadOf(at->second);
  }

 private:
  friend class content::WebContentsUserData<Rest>;

  bool ToStep() const {
    const content::NavigationEntry* to =
        web_contents()->GetController().GetPendingEntry();
    return to && to->GetUniqueID() == step_;
  }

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
        no(leaves_ && !Client::Get()->keeps_session()) ||
        no(!entry || entry->IsInitialEntry() ||
           entry->GetPageType() != content::PAGE_TYPE_NORMAL ||
           !frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) ||
        no(!contents->GetPrimaryMainFrame()->IsDOMContentLoaded() ||
           contents->GetController().GetPendingEntry() || Moves(frame)) ||
        no(!contents->GetInnerWebContents().empty() ||
           contents->IsBeingCaptured() || Mate::Of(contents) ||
           content::DevToolsAgentHost::IsDebuggerAttached(contents)) ||
        no(frame->GetSiteInstance()->GetRelatedActiveContentsCount() > 1) ||
        no(!head || !head->headers) ||
        no(Shared(frame->GetStoragePartition(),
                  frame->GetProcess()->GetID())) ||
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

  void Got(const std::string& address,
           Heads heads,
           base::ReadOnlySharedMemoryRegion memory,
           bool spent) {
    spent_ = spent;

    if (!writing_)
      return;
    if (!memory.IsValid() || memory.GetSize() > kMost)
      return Wrote(false);
    auto keep = base::BindOnce(&Rest::Keep, weak_.GetWeakPtr(), address,
                               std::move(heads), std::move(memory));
    if (!minds_)
      return Signs(web_contents(), std::move(keep));

    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<Rest> rest,
               base::OnceCallback<void(std::optional<Signed>)> keep) {
              if (rest)
                Signs(rest->web_contents(), std::move(keep));
            },
            weak_.GetWeakPtr(), std::move(keep)),
        leaves_ ? base::TimeDelta() : kEcho);
  }

  void Keep(const std::string& address,
            Heads heads,
            base::ReadOnlySharedMemoryRegion memory,
            std::optional<Signed> signs) {
    if (!writing_ || !Here() || !signs)
      return Wrote(false);

    if (born_ && std::ranges::any_of(born_->marks, [&](const std::string& one) {
          return !std::ranges::contains(signs->marks, one) ||
                 Gone::Get().Since(Partition(), one, born_->when);
        })) {
      return Wrote(false);
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
         base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
        base::BindOnce(
            &Save, Place().Append(file_), KeyBytes(), address,
            LockOf(web_contents()->GetPrimaryMainFrame()->GetProcess()),
            minds_ ? signs->sum : std::string(), signs->marks, signs->when,
            posted_, std::move(heads), std::move(memory), stale_, cleared_),
        base::BindOnce(&Rest::Wrote, weak_.GetWeakPtr()));
  }

  bool Here() const {
    return here_.AsRenderFrameHostIfValid() ==
           web_contents()->GetPrimaryMainFrame();
  }

  void Wrote(bool good) {
    if (!std::exchange(writing_, false))
      return;
    late_.Stop();
    asked_.reset();
    Written().erase(written_);
    const bool here = Here();
    if (!good)
      stale_->data.Set();
    if (!good || !here || cleared_ != g_cleared || forgotten_)
      Erase(file_.substr(0, file_.find('.')));

    if (!here)
      web_contents()->GetController().GetBackForwardCache().Flush();
    const bool over = good || spent_;

    const bool with = !here && over &&
                      web_contents()
                              ->GetPrimaryMainFrame()
                              ->GetProcess()
                              ->GetDeprecatedID() == written_;
    std::move(done_).Run(!over          ? Rested::kNot
                         : here || with ? Rested::kOver
                                        : Rested::kGone);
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
    if (page && !Fresh())
      page.reset();
    if (page && (!page->signs.empty() || !page->marks.empty())) {
      auto check =
          base::BindOnce(&Rest::Checked, weak_.GetWeakPtr(), std::move(page));
      Gone::Get().WhenOpen(base::BindOnce(
          [](base::WeakPtr<Rest> rest,
             base::OnceCallback<void(std::optional<Signed>)> check) {
            if (rest)
              Signs(rest->web_contents(), std::move(check));
          },
          weak_.GetWeakPtr(), std::move(check)));
      return;
    }
    Use(std::move(page));
  }

  void Checked(std::optional<Page> page, std::optional<Signed> signs) {
    const base::TimeDelta age = base::Time::Now() - page->when;
    if (!signs || std::ranges::any_of(page->marks, [&](const std::string& one) {
          return !std::ranges::contains(signs->marks, one) ||
                 Gone::Get().Since(Partition(), one, page->when);
        })) {
      page.reset();
      anew_ = true;
    } else if (!page->signs.empty() &&
               (signs->sum != page->signs || age > kSensitive ||
                age.is_negative())) {
      page.reset();
      anew_ = true;
    }
    Use(std::move(page));
  }
  content::StoragePartition* Partition() const {
    return web_contents()->GetPrimaryMainFrame()->GetStoragePartition();
  }
  bool Fresh() const { return cleared_ == g_cleared && !forgotten_; }

  void Use(std::optional<Page> page) {
    looked_ = Looking::kDone;
    if (page && !Fresh())
      page.reset();
    forgotten_ = false;
    content::NavigationController& history = web_contents()->GetController();
    content::NavigationEntry* entry = history.GetLastCommittedEntry();
    if (page && history.NeedsReload() && entry &&
        entry->GetURL().spec() == page->address &&
        entry->GetHasPostData() == page->posted) {
      step_ = entry->GetUniqueID();
      page_ = std::move(page);
      state_ = entry->GetPageState();
      ++g_lending;
    }

    sleeps_ = false;

    if (!history.NeedsReload() && !history.GetPendingEntry() &&
        !web_contents()->GetPrimaryMainFrame()->IsRenderFrameLive())
      history.SetNeedsReload();
    history.LoadIfNecessary();
    if (Wakes() && !history.GetPendingEntry() &&
        GoingTo(web_contents()->GetPrimaryMainFrame()).empty())
      Drop();
  }

  void Drop() {
    if (page_) {
      page_.reset();
      --g_lending;
    }
    late_.Stop();
    asked_.reset();
    for (int id : lent_) {
      Given().erase(id);
      std::ignore = Lent(id);
    }
    lent_.clear();
    committed_ = false;
  }

  void Fail() {
    if (!Wakes())
      return;

    const std::set<int> lent = lent_;
    Drop();
    web_contents()->Stop();

    ending_ = lent;
    Spoiled().insert(lent.begin(), lent.end());
    sleeps_ = true;
    late_.Start(FROM_HERE, kEnding,
                base::BindOnce(&Rest::Plain, base::Unretained(this)));
    Ended();
  }

  void Ended() {
    if (!late_.IsRunning() || !sleeps_ || Wakes())
      return;
    bool alive = false;
    for (int id : ending_) {
      content::RenderProcessHost* process =
          content::RenderProcessHost::FromID(id);
      if (!process || !process->IsInitializedAndNotDead())
        continue;
      alive = true;
      process->Shutdown(content::RESULT_CODE_KILLED);
    }
    if (!alive) {
      for (int id : ending_)
        Spoiled().erase(id);
      return Plain();
    }
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Rest::Ended, weak_.GetWeakPtr()), kMoment);
  }

  void Plain() {
    late_.Stop();
    sleeps_ = false;
    content::NavigationController& history = web_contents()->GetController();
    if (history.GetPendingEntry())
      return;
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
          FROM_HERE, base::BindOnce(&Rest::Ended, weak_.GetWeakPtr()));
  }

  void Woke(bool good) {
    if (!good)
      return Fail();

    Drop();
  }

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (!handle->IsInPrimaryMainFrame() || handle->IsSameDocument())
      return;
    anew_ = false;
    if (handle->HasCommitted()) {
      woke_ = base::TimeTicks();
      refused_ = 0;
      Parting().erase(
          handle->GetRenderFrameHost()->GetProcess()->GetDeprecatedID());
    }
    if (handle->HasCommitted() && looked_ == Looking::kNot && !sleeps_ &&
        !writing_) {
      looked_ = Looking::kDone;
      if (const std::string name = NameOf(web_contents());
          g_allowed && !name.empty())
        Erase(name);
    }
    if (!Wakes())
      return;
    if (committed_) {
      if (handle->HasCommitted())
        Drop();
      return;
    }
    if (!handle->HasCommitted()) {
      const bool died = std::ranges::any_of(lent_, [](int id) {
        content::RenderProcessHost* process =
            content::RenderProcessHost::FromID(id);
        return !process || !process->IsInitializedAndNotDead();
      });
      if (died)
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(&Rest::Fail, weak_.GetWeakPtr()));
      else if (!Moves(web_contents()->GetPrimaryMainFrame()))
        Drop();
      return;
    }
    if (handle->IsErrorPage() || handle->GetURL().spec() != page_->address ||
        !lent_.contains(
            handle->GetRenderFrameHost()->GetProcess()->GetDeprecatedID())) {
      const content::NavigationEntry* at =
          web_contents()->GetController().GetLastCommittedEntry();
      if (!handle->IsErrorPage() &&
          (handle->GetURL().spec() != page_->address ||
           (at && at->GetUniqueID() != step_)))
        return Drop();
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&Rest::Fail, weak_.GetWeakPtr()));
      return;
    }
    committed_ = true;
    woke_ = base::TimeTicks::Now();
    handle->GetRenderFrameHost()->GetRemoteAssociatedInterfaces()->GetInterface(
        &asked_);
    asked_->Wait(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
        base::BindOnce(&Rest::Woke, weak_.GetWeakPtr()), false));
  }

  void ResourceLoadComplete(
      content::RenderFrameHost* frame,
      const content::GlobalRequestID& request,
      const GURL& url,
      const blink::mojom::ResourceLoadInfo& info) override {
    if (woke_.is_null() || refused_ ||
        info.request_destination !=
            network::mojom::RequestDestination::kEmpty ||
        !IsNo(info.http_status_code) ||
        base::TimeTicks::Now() - woke_ > kTrying ||
        DomainOf(url) != DomainOf(web_contents()->GetLastCommittedURL()))
      return;
    refused_ = info.http_status_code;
    Host().changed(Tab::IdOf(web_contents()), EngineRefused);
  }

  void ReadyToCommitNavigation(content::NavigationHandle* handle) override {
    if (Wakes() && !committed_ && handle->IsInPrimaryMainFrame() &&
        !late_.IsRunning())
      late_.Start(FROM_HERE, kOpening,
                  base::BindOnce(&Rest::Fail, base::Unretained(this)));
  }

  std::optional<Page> page_;
  bool anew_ = false;
  bool forgotten_ = false;
  std::optional<Signed> born_;
  scoped_refptr<Stale> stale_;
  base::TimeTicks woke_;
  int refused_ = 0;
  blink::PageState state_;
  std::string file_;
  content::WeakDocumentPtr here_;
  int written_ = -1;
  int cleared_ = 0;
  std::set<int> lent_;
  std::set<int> ending_;
  bool committed_ = false;
  bool writing_ = false;
  bool spent_ = false;
  bool posted_ = false;
  int step_ = 0;
  bool minds_ = false;
  bool leaves_ = false;
  Looking looked_ = Looking::kNot;
  bool sleeps_ = false;
  int waited_ = 0;
  base::OnceCallback<void(Rested)> done_;
  mojo::AssociatedRemote<mojom::Rest> asked_;
  base::OneShotTimer late_;
  base::WeakPtrFactory<Rest> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Rest);

content::URLLoaderRequestInterceptor::RequestHandler AnswerFor(
    content::FrameTreeNodeId frame,
    const GURL& url) {
  content::WebContents* contents =
      g_lending ? content::WebContents::FromFrameTreeNodeId(frame) : nullptr;
  Rest* rest = contents ? Rest::FromWebContents(contents) : nullptr;
  network::mojom::URLResponseHeadPtr head =
      rest ? rest->Head(
                 url,
                 contents->GetPrimaryMainFrame()->GetFrameTreeNodeId() == frame)
           : nullptr;
  return head ? base::BindOnce(&Reply, std::move(head))
              : content::URLLoaderRequestInterceptor::RequestHandler();
}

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
        rest ? rest->Head(request.url, request.is_outermost_main_frame)
             : nullptr;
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
  if (!on)
    ++g_cleared;
  if (g_allowed) {
    Holding() = &HoldBack;
    Answering() = &AnswerFor;
  }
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

bool ChoosesRest() {
  content::WebContents* whose = g_lending
                                    ? content::WebContents::FromFrameTreeNodeId(
                                          content::FrameTreeNodeId(Choosing()))
                                    : nullptr;
  return whose &&
         whose->GetPrimaryMainFrame()->GetFrameTreeNodeId().value() ==
             Choosing() &&
         Waking(whose);
}

bool IsTaken(content::RenderProcessHost* process) {
  return Written().contains(process->GetDeprecatedID()) ||
         Spoiled().contains(process->GetDeprecatedID()) ||
         Given().contains(process->GetDeprecatedID());
}

bool WantsOther(content::RenderProcessHost* process) {
  bool wants = Written().contains(process->GetDeprecatedID()) ||
               (Spoiled().contains(process->GetDeprecatedID()) &&
                process->IsInitializedAndNotDead());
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

bool IsParting(content::RenderProcessHost* process) {
  return Parting().contains(process->GetDeprecatedID()) &&
         process->IsInitializedAndNotDead();
}

void LendRest(content::RenderProcessHost* process) {
  Parting().erase(process->GetDeprecatedID());
  Spoiled().erase(process->GetDeprecatedID());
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
  void Wrote(base::WeakPtr<content::WebContents> contents, Rested how) {
    if (how == Rested::kOver && contents)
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
               base::OnceCallback<void(Rested)> done) {
  if (!g_allowed) {
    std::move(done).Run(Rested::kNot);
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
    if (IsMemory(name))
      kept.insert(name);
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(
          [](const base::FilePath& place, const std::set<std::string>& kept) {
            base::FileEnumerator all(place, false, base::FileEnumerator::FILES);
            for (base::FilePath one = all.Next(); !one.empty();
                 one = all.Next())
              if (const std::string name = one.BaseName().value();
                  !kept.contains(name.substr(0, name.find('.'))))
                base::DeleteFile(one);
          },
          Place(), std::move(kept)));
}

void ForgetRests(const std::string& domain) {
  ++g_cleared;
  if (domain.empty() && g_allowed)
    Gone::Get().Clear();
  if (Seals())
    Erase(domain.empty() ? std::string() : "." + MarkOf(domain));
}

void WatchRest(content::WebContents* contents) {
  if (g_allowed && !contents->GetBrowserContext()->IsOffTheRecord())
    Gone::Get().Watch(contents->GetPrimaryMainFrame()->GetStoragePartition());
}

void ArriveRest(content::WebContents* contents) {
  if (g_allowed && !contents->GetBrowserContext()->IsOffTheRecord() &&
      contents->GetLastCommittedURL().SchemeIsHTTPOrHTTPS())
    Rest::Of(contents)->Arrived();
}

void ForgetRest(content::WebContents* contents) {
  if (g_allowed)
    Rest::Of(contents)->Forget();
}

bool AnewRest(content::WebContents* contents) {
  Rest* rest = Rest::FromWebContents(contents);
  return rest && rest->anew();
}

int RefusedRest(content::WebContents* contents) {
  Rest* rest = Rest::FromWebContents(contents);
  return rest ? rest->refused() : 0;
}

void DateRest(content::WebContents* contents,
              base::OnceCallback<void(base::Time)> done) {
  const std::string name = NameOf(contents);
  Rest* rest = Rest::FromWebContents(contents);
  if (!g_allowed || name.empty() || (rest && rest->forgotten())) {
    std::move(done).Run(base::Time());
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(
          [](const base::FilePath& place, const std::string& pattern) {
            base::Time when;
            base::FileEnumerator all(place, false, base::FileEnumerator::FILES,
                                     pattern);
            for (base::FilePath one = all.Next(); !one.empty();
                 one = all.Next())
              if (one.Extension() != ".part")
                when = std::max(when, all.GetInfo().GetLastModifiedTime());
            return when;
          },
          Place(), name + ".*"),
      std::move(done));
}

std::unique_ptr<content::URLLoaderRequestInterceptor> AnswerRest(
    content::WebContents* contents) {
  return contents && Waking(contents)
             ? std::make_unique<Answers>(contents->GetWeakPtr())
             : nullptr;
}

}
