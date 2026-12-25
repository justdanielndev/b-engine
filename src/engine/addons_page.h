#ifndef ENGINE_ADDONS_PAGE_H_
#define ENGINE_ADDONS_PAGE_H_

#include <optional>
#include <string>
#include <vector>

#include "content/public/renderer/content_renderer_client.h"

namespace engine {

class AddonRenderer : public content::ContentRendererClient {
 public:
  void WebViewCreated(blink::WebView* view,
                      bool by_page,
                      const url::Origin* top) override;
  bool AllowPopup() override;
  bool ShouldNotifyServiceWorkerOnWebSocketActivity(
      v8::Local<v8::Context> context) override;
  blink::ProtocolHandlerSecurityLevel GetProtocolHandlerSecurityLevel(
      const url::Origin& origin) override;
  void WillSendRequest(blink::WebLocalFrame* frame,
                       ui::PageTransition transition,
                       const blink::WebURL& upstream,
                       const blink::WebURL& target,
                       const net::SiteForCookies& site,
                       const url::Origin* initiator,
                       GURL* changed) override;
  void RunScriptsAtDocumentStart(content::RenderFrame* frame) override;
  void RunScriptsAtDocumentEnd(content::RenderFrame* frame) override;
  void RunScriptsAtDocumentIdle(content::RenderFrame* frame) override;
  void DidInitializeServiceWorkerContextOnWorkerThread(
      blink::WebServiceWorkerContextProxy* proxy,
      const GURL& scope,
      const GURL& script) override;
  void WillEvaluateServiceWorkerOnWorkerThread(
      blink::WebServiceWorkerContextProxy* proxy,
      v8::Local<v8::Context> context,
      int64_t version,
      const GURL& scope,
      const GURL& script,
      const blink::ServiceWorkerToken& token) override;
  void DidStartServiceWorkerContextOnWorkerThread(
      int64_t version,
      const GURL& scope,
      const GURL& script,
      const blink::ServiceWorkerToken& token) override;
  void WillDestroyServiceWorkerContextOnWorkerThread(
      v8::Local<v8::Context> context,
      int64_t version,
      const GURL& scope,
      const GURL& script,
      const blink::ServiceWorkerToken& token) override;
  bool IsSafeRedirectTarget(
      const GURL& upstream,
      const GURL& target,
      const std::optional<url::Origin>& initiator) override;
  void AppendContentSecurityPolicy(
      const blink::WebURL& url,
      std::vector<blink::WebContentSecurityPolicyHeader>* list) override;

  static void Stir(content::RenderFrame* frame, bool clicked);

 protected:
  static void StartAddons();
  static void AddFrame(content::RenderFrame* frame);
};

}

#endif
