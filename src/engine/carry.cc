#include "engine/carry.h"

#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "base/barrier_callback.h"
#include "base/barrier_closure.h"
#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/services/storage/public/mojom/local_storage_control.mojom.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_constants.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_util.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/blink/public/common/storage_key/storage_key.h"
#include "third_party/blink/public/mojom/dom_storage/storage_area.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kMostStored = 12 << 20;
constexpr size_t kMostCookies = 400;

std::string SiteOf(std::string_view host) {
  std::string site = net::registry_controlled_domains::GetDomainAndRegistry(
      host, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return site.empty() ? std::string(host) : site;
}

std::string SiteOfCookie(const std::string& domain) {
  return SiteOf(net::cookie_util::CookieDomainAsHost(domain));
}

std::string Coded(base::span<const uint8_t> bytes) {
  return base::Base64Encode(bytes);
}

std::vector<uint8_t> Decoded(const base::Value& value) {
  const std::string* text = value.GetIfString();
  return text ? base::Base64Decode(*text).value_or(std::vector<uint8_t>())
              : std::vector<uint8_t>();
}

base::DictValue Written(const net::CanonicalCookie& cookie) {
  return base::DictValue()
      .Set("name", cookie.Name())
      .Set("value", cookie.Value())
      .Set("domain", cookie.Domain())
      .Set("path", cookie.Path())
      .Set("expires", cookie.IsPersistent()
                          ? cookie.ExpiryDate().InSecondsFSinceUnixEpoch()
                          : 0.0)
      .Set("secure", cookie.SecureAttribute())
      .Set("http", cookie.IsHttpOnly())
      .Set("same", static_cast<int>(cookie.SameSite()))
      .Set("priority", static_cast<int>(cookie.Priority()));
}

struct Parcel {
  base::DictValue dict;
  base::OnceCallback<void(const std::string&)> done;
};

void Close(std::unique_ptr<Parcel> parcel, std::vector<base::DictValue> parts) {
  base::ListValue stored;
  for (base::DictValue& part : parts) {
    if (!part.empty()) {
      stored.Append(std::move(part));
    }
  }
  parcel->dict.Set("stored", std::move(stored));
  std::move(parcel->done)
      .Run(base::WriteJson(parcel->dict).value_or(std::string()));
}

mojo::Remote<blink::mojom::StorageArea> Area(content::StoragePartition* place,
                                             const url::Origin& origin) {
  mojo::Remote<blink::mojom::StorageArea> area;
  place->GetLocalStorageControl()->BindStorageArea(
      blink::StorageKey::CreateFirstParty(origin),
      area.BindNewPipeAndPassReceiver());
  return area;
}

}

void Pack(content::WebContents* contents,
          std::string history,
          base::OnceCallback<void(const std::string&)> done) {
  content::RenderFrameHost* page = contents->GetPrimaryMainFrame();
  const GURL address = page->GetLastCommittedURL();
  if (!address.SchemeIsHTTPOrHTTPS() || history.empty()) {
    std::move(done).Run(std::string());
    return;
  }
  const std::string site = SiteOf(address.host());
  content::StoragePartition* place = page->GetStoragePartition();
  std::set<url::Origin> origins;
  page->ForEachRenderFrameHost([&](content::RenderFrameHost* frame) {
    const url::Origin& origin = frame->GetLastCommittedOrigin();
    if (!origin.opaque() && SiteOf(origin.host()) == site &&
        origin.scheme() == address.scheme()) {
      origins.insert(origin);
    }
  });
  auto parcel = std::make_unique<Parcel>();
  parcel->done = std::move(done);
  parcel->dict.Set("version", 1);
  parcel->dict.Set("address", address.spec());
  parcel->dict.Set("history", std::move(history));
  auto stored = base::BindOnce(
      [](std::set<url::Origin> origins,
         base::WeakPtr<content::WebContents> contents,
         std::unique_ptr<Parcel> parcel) {
        if (!contents || origins.empty()) {
          Close(std::move(parcel), {});
          return;
        }
        content::StoragePartition* place =
            contents->GetPrimaryMainFrame()->GetStoragePartition();
        auto all = base::BarrierCallback<base::DictValue>(
            origins.size(), base::BindOnce(&Close, std::move(parcel)));
        for (const url::Origin& origin : origins) {
          mojo::Remote<blink::mojom::StorageArea> area = Area(place, origin);
          blink::mojom::StorageArea* open = area.get();
          open->GetAll(
              mojo::NullRemote(),
              mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                  base::BindOnce(
                      [](mojo::Remote<blink::mojom::StorageArea> area,
                         std::string origin,
                         base::RepeatingCallback<void(base::DictValue)> all,
                         std::vector<blink::mojom::KeyValuePtr> data) {
                        size_t size = 0;
                        base::ListValue pairs;
                        for (const auto& one : data) {
                          size += one->key.size() + one->value.size();
                          pairs.Append(base::ListValue()
                                           .Append(Coded(one->key))
                                           .Append(Coded(one->value)));
                        }
                        all.Run(pairs.empty() || size > kMostStored
                                    ? base::DictValue()
                                    : base::DictValue()
                                          .Set("origin", std::move(origin))
                                          .Set("pairs", std::move(pairs)));
                      },
                      std::move(area), origin.Serialize(), all),
                  std::vector<blink::mojom::KeyValuePtr>()));
        }
      },
      std::move(origins), contents->GetWeakPtr());
  place->GetCookieManagerForBrowserProcess()->GetAllCookies(
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](std::string site, std::unique_ptr<Parcel> parcel,
                 base::OnceCallback<void(std::unique_ptr<Parcel>)> next,
                 const std::vector<net::CanonicalCookie>& cookies) {
                base::ListValue list;
                for (const net::CanonicalCookie& cookie : cookies) {
                  if (SiteOfCookie(cookie.Domain()) == site &&
                      !cookie.IsPartitioned()) {
                    list.Append(Written(cookie));
                  }
                }
                parcel->dict.Set("cookies", std::move(list));
                std::move(next).Run(std::move(parcel));
              },
              site, std::move(parcel), std::move(stored)),
          std::vector<net::CanonicalCookie>()));
}

void Unpack(content::WebContents* contents,
            std::string_view text,
            base::OnceCallback<void(std::string history)> done) {
  std::optional<base::DictValue> parcel =
      base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC);
  const std::string* where = parcel ? parcel->FindString("address") : nullptr;
  const std::string* history = parcel ? parcel->FindString("history") : nullptr;
  const GURL address(where ? *where : std::string());
  if (!history || !address.SchemeIsHTTPOrHTTPS() ||
      parcel->FindInt("version") != 1) {
    std::move(done).Run(std::string());
    return;
  }
  const std::string site = SiteOf(address.host());
  content::StoragePartition* place =
      contents->GetPrimaryMainFrame()->GetStoragePartition();
  std::vector<std::unique_ptr<net::CanonicalCookie>> cookies;
  const base::Time now = base::Time::Now();
  if (const base::ListValue* list = parcel->FindList("cookies")) {
    for (const base::Value& value : *list) {
      const base::DictValue* one = value.GetIfDict();
      const std::string* name = one ? one->FindString("name") : nullptr;
      const std::string* held = one ? one->FindString("value") : nullptr;
      const std::string* domain = one ? one->FindString("domain") : nullptr;
      const std::string* path = one ? one->FindString("path") : nullptr;
      if (!name || !held || !domain || !path ||
          SiteOfCookie(*domain) != site || cookies.size() >= kMostCookies) {
        continue;
      }
      const double expires = one->FindDouble("expires").value_or(0);
      const int same = one->FindInt("same").value_or(-1);
      const int priority = one->FindInt("priority").value_or(1);
      net::CookieInclusionStatus status;
      std::unique_ptr<net::CanonicalCookie> cookie =
          net::CanonicalCookie::CreateSanitizedCookie(
              GURL(base::StrCat(
                  {address.scheme(), "://",
                   net::cookie_util::CookieDomainAsHost(*domain), *path})),
              *name, *held, domain->starts_with(".") ? *domain : std::string(),
              *path, now,
              expires > 0 ? base::Time::FromSecondsSinceUnixEpoch(expires)
                          : base::Time(),
              now, one->FindBool("secure").value_or(true),
              one->FindBool("http").value_or(true),
              same >= -1 && same <= 2 ? static_cast<net::CookieSameSite>(same)
                                      : net::CookieSameSite::UNSPECIFIED,
              priority >= 0 && priority <= 2
                  ? static_cast<net::CookiePriority>(priority)
                  : net::COOKIE_PRIORITY_DEFAULT,
              std::nullopt, &status);
      if (cookie && status.IsInclude()) {
        cookies.push_back(std::move(cookie));
      }
    }
  }
  struct Stored {
    url::Origin origin;
    std::vector<std::pair<std::vector<uint8_t>, std::vector<uint8_t>>> pairs;
  };
  std::vector<Stored> stored;
  size_t size = 0;
  size_t count = 0;
  if (const base::ListValue* list = parcel->FindList("stored")) {
    for (const base::Value& value : *list) {
      const base::DictValue* one = value.GetIfDict();
      const std::string* origin = one ? one->FindString("origin") : nullptr;
      const base::ListValue* pairs = one ? one->FindList("pairs") : nullptr;
      const GURL url(origin ? *origin : std::string());
      if (!pairs || url.scheme() != address.scheme() ||
          SiteOf(url.host()) != site) {
        continue;
      }
      Stored part{url::Origin::Create(url), {}};
      for (const base::Value& pair : *pairs) {
        const base::ListValue* both = pair.GetIfList();
        if (both && both->size() == 2) {
          part.pairs.emplace_back(Decoded((*both)[0]), Decoded((*both)[1]));
          size += part.pairs.back().first.size() +
                  part.pairs.back().second.size();
        }
      }
      if (size > 2 * kMostStored) {
        break;
      }
      count += part.pairs.size();
      stored.push_back(std::move(part));
    }
  }
  base::RepeatingClosure all = base::BarrierClosure(
      cookies.size() + count + 1,
      base::BindOnce(std::move(done), *history));
  for (const std::unique_ptr<net::CanonicalCookie>& cookie : cookies) {
    place->GetCookieManagerForBrowserProcess()->SetCanonicalCookie(
        *cookie, address, net::CookieOptions::MakeAllInclusive(),
        mojo::WrapCallbackWithDefaultInvokeIfNotRun(
            base::BindOnce([](base::RepeatingClosure all,
                              net::CookieAccessResult) { all.Run(); },
                           all),
            net::CookieAccessResult()));
  }
  for (Stored& part : stored) {
    if (part.pairs.empty()) {
      continue;
    }
    auto area = std::make_unique<mojo::Remote<blink::mojom::StorageArea>>(
        Area(place, part.origin));
    blink::mojom::StorageArea* open = area->get();
    base::RepeatingClosure kept = base::BarrierClosure(
        part.pairs.size(),
        base::DoNothingWithBoundArgs(std::move(area)));
    for (auto& [key, value] : part.pairs) {
      open->Put(key, value, std::nullopt, nullptr,
                mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                    base::BindOnce(
                        [](base::RepeatingClosure all,
                           base::RepeatingClosure kept, bool) {
                          kept.Run();
                          all.Run();
                        },
                        all, kept),
                    false));
    }
  }
  all.Run();
}

}

void EnginePack(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found || found->locked() ||
      found->web_contents()->GetBrowserContext()->IsOffTheRecord()) {
    done(context, {});
    return;
  }
  engine::Pack(found->web_contents(), found->Read(EngineHistory),
               base::BindOnce(
                   [](void* context, EngineTextDone done,
                      const std::string& text) {
                     done(context, engine::Text(text));
                   },
                   base::Unretained(context), base::Unretained(done)));
}

void EngineUnpack(EngineTab tab,
                  EngineText parcel,
                  void* context,
                  EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    done(context, {});
    return;
  }
  engine::Unpack(
      found->web_contents(), engine::View(parcel),
      base::BindOnce(
          [](EngineTab tab, void* context, EngineTextDone done,
             std::string history) {
            engine::Tab* found = engine::Tab::Find(tab);
            const bool open = found && !history.empty() &&
                              found->Restore(history);
            const std::string address =
                open ? found->Read(EngineAddress) : std::string();
            done(context, engine::Text(address));
          },
          tab, base::Unretained(context), base::Unretained(done)));
}
