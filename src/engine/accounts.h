#ifndef ENGINE_ACCOUNTS_H_
#define ENGINE_ACCOUNTS_H_

#include <memory>

#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/mojom/credentialmanagement/credential_manager.mojom.h"

namespace content {
class IdentityRequestDialogController;
class RenderFrameHost;
class WebContents;
}

namespace engine {

std::unique_ptr<content::IdentityRequestDialogController> MakeAccounts(
    content::WebContents* contents);
void BindPasswords(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::CredentialManager> receiver);

}

#endif
