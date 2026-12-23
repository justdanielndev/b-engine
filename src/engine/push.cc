#include "engine/push.h"

#include <optional>
#include <utility>

#include "base/base64url.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/permission_controller_delegate.h"
#include "content/public/browser/permission_request_description.h"
#include "content/public/browser/permission_result.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "third_party/blink/public/mojom/permissions/permission.mojom.h"
#include "third_party/blink/public/mojom/push_messaging/push_messaging_status.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace engine {
namespace {

using blink::mojom::PushRegistrationStatus;
using blink::mojom::PushUnregistrationStatus;

constexpr size_t kPointSize = 65;
constexpr size_t kSecretSize = 16;

struct Subscription {
  std::string id;
  GURL endpoint;
  std::vector<uint8_t> point;
  std::vector<uint8_t> secret;
};

std::string Coded(const std::vector<uint8_t>& bytes) {
  return base::Base64UrlEncode(bytes,
                               base::Base64UrlEncodePolicy::OMIT_PADDING);
}

std::optional<Subscription> Parsed(bool yes, const std::string& text) {
  const std::vector<std::string> parts =
      base::SplitString(text, std::string_view("\0", 1), base::KEEP_WHITESPACE,
                        base::SPLIT_WANT_ALL);
  if (!yes || parts.size() != 4 || parts[0].empty()) {
    return std::nullopt;
  }
  auto point = base::Base64UrlDecode(
      parts[2], base::Base64UrlDecodePolicy::IGNORE_PADDING);
  auto secret = base::Base64UrlDecode(
      parts[3], base::Base64UrlDecodePolicy::IGNORE_PADDING);
  const GURL endpoint(parts[1]);
  if (!endpoint.SchemeIs("https") || !point || point->size() != kPointSize ||
      !secret || secret->size() != kSecretSize) {
    return std::nullopt;
  }
  return Subscription{parts[0], endpoint, *point, *secret};
}

std::string About(std::string_view what,
                  int64_t registration,
                  const std::string& rest = std::string()) {
  return Joined(
      {std::string(what), base::NumberToString(registration), rest});
}

}

Push::Push(content::BrowserContext* context) : context_(context) {}

Push::~Push() = default;

void Push::SubscribeFromDocument(
    const GURL& site,
    int64_t registration,
    int process,
    int frame,
    blink::mojom::PushSubscriptionOptionsPtr options,
    bool clicked,
    RegisterCallback callback) {
  content::RenderFrameHost* host =
      content::RenderFrameHost::FromID(process, frame);
  const url::Origin origin = url::Origin::Create(site);
  if (!host || host->GetMainFrame()->GetLastCommittedOrigin() != origin) {
    std::move(callback).Run(std::string(), GURL(), std::nullopt, {}, {},
                            PushRegistrationStatus::PERMISSION_DENIED);
    return;
  }
  auto permission = blink::mojom::PermissionDescriptor::New();
  permission->name = blink::mojom::PermissionName::NOTIFICATIONS;
  std::vector<blink::mojom::PermissionDescriptorPtr> wanted;
  wanted.push_back(std::move(permission));
  context_->GetPermissionControllerDelegate()
      ->RequestPermissionsFromCurrentDocument(
          host, content::PermissionRequestDescription(std::move(wanted), clicked),
          base::BindOnce(
              [](base::WeakPtr<content::BrowserContext> context, GURL site,
                 int64_t registration, int process,
                 blink::mojom::PushSubscriptionOptionsPtr options,
                 RegisterCallback callback,
                 const std::vector<content::PermissionResult>&) {
                if (context) {
                  context->GetPushMessagingService()->SubscribeFromWorker(
                      site, registration, process, std::move(options),
                      std::move(callback));
                }
              },
              context_->GetWeakPtr(), site, registration, process,
              std::move(options), std::move(callback)));
}

void Push::SubscribeFromWorker(
    const GURL& site,
    int64_t registration,
    int process,
    blink::mojom::PushSubscriptionOptionsPtr options,
    RegisterCallback callback) {
  const url::Origin origin = url::Origin::Create(site);
  auto permission = blink::mojom::PermissionDescriptor::New();
  permission->name = blink::mojom::PermissionName::NOTIFICATIONS;
  if (!options->user_visible_only ||
      context_->GetPermissionControllerDelegate()
              ->GetPermissionResultForOriginWithoutContext(permission, origin,
                                                           origin)
              .status != content::PermissionStatus::GRANTED) {
    std::move(callback).Run(std::string(), GURL(), std::nullopt, {}, {},
                            PushRegistrationStatus::PERMISSION_DENIED);
    return;
  }
  Ask(0, EngineAskPush, origin.Serialize(),
      About("make", registration, Coded(options->application_server_key)),
      base::BindOnce(
          [](RegisterCallback callback, bool yes, const std::string& text) {
            std::optional<Subscription> made = Parsed(yes, text);
            if (!made) {
              std::move(callback).Run(std::string(), GURL(), std::nullopt, {},
                                      {},
                                      PushRegistrationStatus::SERVICE_ERROR);
              return;
            }
            std::move(callback).Run(
                made->id, made->endpoint, std::nullopt, made->point,
                made->secret, PushRegistrationStatus::SUCCESS_FROM_PUSH_SERVICE);
          },
          std::move(callback)));
}

void Push::GetSubscriptionInfo(const GURL& site,
                               int64_t registration,
                               const std::string& sender,
                               const std::string& subscription,
                               SubscriptionInfoCallback callback) {
  Ask(0, EngineAskPush, url::Origin::Create(site).Serialize(),
      About("find", registration, subscription),
      base::BindOnce(
          [](SubscriptionInfoCallback callback, bool yes,
             const std::string& text) {
            std::optional<Subscription> found = Parsed(yes, text);
            if (!found) {
              std::move(callback).Run(false, false, GURL(), std::nullopt, {},
                                      {});
              return;
            }
            std::move(callback).Run(true, true, found->endpoint, std::nullopt,
                                    found->point, found->secret);
          },
          std::move(callback)));
}

void Push::Unsubscribe(blink::mojom::PushUnregistrationReason reason,
                       const GURL& site,
                       int64_t registration,
                       UnregisterCallback callback) {
  DidDeleteServiceWorkerRegistration(site, registration);
  ClearPushSubscriptionId(
      context_, site, registration,
      base::BindOnce(std::move(callback),
                     PushUnregistrationStatus::SUCCESS_UNREGISTERED));
}

bool Push::SupportNonVisibleMessages() {
  return false;
}

void Push::DidDeleteServiceWorkerRegistration(const GURL& site,
                                              int64_t registration) {
  Ask(0, EngineAskPush, url::Origin::Create(site).Serialize(),
      About("drop", registration), base::DoNothing());
}

void Push::DidDeleteServiceWorkerDatabase() {
  Ask(0, EngineAskPush, std::string(), "drop", base::DoNothing());
}

}

void EnginePush(EngineText site, int64_t registration, EngineText payload) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* profile = engine::Client::Get()->profile(false);
  const GURL url(engine::View(site));
  if (!profile || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  profile->DeliverPushMessage(
      url, registration, base::NumberToString(engine::NextRequest()),
      payload.bytes ? std::optional<std::string>(
                          std::string(payload.bytes, payload.length))
                    : std::nullopt,
      false, base::DoNothing());
}
