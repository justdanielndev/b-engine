#ifndef ENGINE_PUSH_H_
#define ENGINE_PUSH_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "content/public/browser/push_messaging_service.h"

namespace engine {

class Push : public content::PushMessagingService {
 public:
  explicit Push(content::BrowserContext* context);
  ~Push() override;

  void SubscribeFromDocument(const GURL& site,
                             int64_t registration,
                             int process,
                             int frame,
                             blink::mojom::PushSubscriptionOptionsPtr options,
                             bool clicked,
                             RegisterCallback callback) override;
  void SubscribeFromWorker(const GURL& site,
                           int64_t registration,
                           int process,
                           blink::mojom::PushSubscriptionOptionsPtr options,
                           RegisterCallback callback) override;
  void GetSubscriptionInfo(const GURL& site,
                           int64_t registration,
                           const std::string& sender,
                           const std::string& subscription,
                           SubscriptionInfoCallback callback) override;
  void Unsubscribe(blink::mojom::PushUnregistrationReason reason,
                   const GURL& site,
                   int64_t registration,
                   UnregisterCallback callback) override;
  bool SupportNonVisibleMessages() override;
  void DidDeleteServiceWorkerRegistration(const GURL& site,
                                          int64_t registration) override;
  void DidDeleteServiceWorkerDatabase() override;

 private:
  const raw_ptr<content::BrowserContext> context_;
};

}

#endif
