#include "engine/accounts.h"

#include "engine/addons.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/self_deleting.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "components/password_manager/core/common/credential_manager_types.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/webid/identity_request_account.h"
#include "content/public/browser/webid/identity_request_dialog_controller.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"

namespace engine {
namespace {

using Account = content::IdentityRequestAccount;
using Accounts = std::vector<scoped_refptr<Account>>;
using password_manager::CredentialInfo;
using password_manager::CredentialManagerError;
using password_manager::CredentialMediationRequirement;
using password_manager::CredentialType;

constexpr size_t kLongest = 10000;

bool Known(const Account& account) {
  return account.idp_claimed_login_state.value_or(
             account.browser_trusted_login_state) ==
         Account::LoginState::kSignIn;
}

class Chooser : public content::IdentityRequestDialogController {
 public:
  explicit Chooser(content::WebContents* contents)
      : contents_(contents->GetWeakPtr()) {}

  ~Chooser() override {
    Forget(request_);
    CloseModalDialog();
  }

 private:
  EngineTab tab() const { return Tab::IdOf(contents_.get()); }

  std::string Site() const {
    return contents_->GetPrimaryMainFrame()
        ->GetLastCommittedOrigin()
        .Serialize();
  }

  bool ShowAccountsDialog(
      content::RelyingPartyData site,
      const std::vector<scoped_refptr<content::IdentityProviderData>>&
          providers,
      const Accounts& accounts,
      const Accounts& filtered,
      blink::mojom::RpMode mode,
      AccountSelectionCallback selected,
      LoginToIdPCallback add,
      DismissCallback dismiss,
      AccountsDisplayedCallback displayed) override {
    Forget(std::exchange(request_, 0));
    if (!tab() || accounts.empty()) {
      std::move(dismiss).Run(DismissReason::kOther);
      return false;
    }
    dismiss_ = std::move(dismiss);
    std::vector<std::string> detail;
    for (const auto& account : accounts) {
      detail.insert(
          detail.end(),
          {account->identity_provider->idp_for_display, account->name,
           account->email, account->picture.spec(),
           Known(*account) ? "known" : "new"});
    }
    request_ = Ask(tab(), EngineAskProvider, Site(), Joined(detail),
                   base::BindOnce(&Chooser::Chosen, weak_.GetWeakPtr(),
                                  accounts, std::move(selected)));
    std::move(displayed).Run();
    return true;
  }

  void Chosen(Accounts accounts,
              AccountSelectionCallback selected,
              bool yes,
              const std::string& text) {
    request_ = 0;
    size_t index = 0;
    if (!yes || !base::StringToSizeT(text, &index) ||
        index >= accounts.size()) {
      if (dismiss_) {
        std::move(dismiss_).Run(DismissReason::kCloseButton);
      }
      return;
    }
    const Account& account = *accounts[index];
    std::move(selected).Run(
        account.identity_provider->idp_metadata.config_url, account.id,
        Known(account));
  }

  bool ShowFailureDialog(const content::RelyingPartyData& site,
                         const std::string& provider,
                         blink::mojom::RpContext context,
                         blink::mojom::RpMode mode,
                         const content::IdentityProviderMetadata& metadata,
                         const Accounts& filtered,
                         DismissCallback dismiss,
                         LoginToIdPCallback login) override {
    Forget(std::exchange(request_, 0));
    if (!tab()) {
      std::move(dismiss).Run(DismissReason::kOther);
      return false;
    }
    dismiss_ = std::move(dismiss);
    request_ = Ask(
        tab(), EngineAskProviderLogin, Site(), provider,
        base::BindOnce(&Chooser::Login, weak_.GetWeakPtr(), std::move(login),
                       metadata.config_url, metadata.idp_login_url));
    return true;
  }

  void Login(LoginToIdPCallback login,
             GURL config,
             GURL page,
             bool yes,
             const std::string&) {
    request_ = 0;
    if (yes) {
      login.Run(config, page);
    } else if (dismiss_) {
      std::move(dismiss_).Run(DismissReason::kCloseButton);
    }
  }

  bool ShowLoadingDialog(const content::RelyingPartyData& site,
                         const std::string& provider,
                         blink::mojom::RpContext context,
                         blink::mojom::RpMode mode,
                         DismissCallback dismiss) override {
    dismiss_ = std::move(dismiss);
    return true;
  }

  bool ShowVerifyingDialog(
      const content::RelyingPartyData& site,
      const scoped_refptr<content::IdentityProviderData>& provider,
      const scoped_refptr<Account>& account,
      Account::SignInMode sign_in,
      blink::mojom::RpMode mode,
      AccountsDisplayedCallback displayed) override {
    std::move(displayed).Run();
    return true;
  }

  content::WebContents* ShowModalDialog(
      const GURL& url,
      blink::mojom::RpMode mode,
      DismissCallback dismiss,
      ShownModalAsyncCallback shown,
      NativeAppResultCallback result) override {
    CloseModalDialog();
    dismiss_ = std::move(dismiss);
    const EngineTab from = tab();
    const EngineTab id =
        from ? Tab::OpenIn(
                   contents_->GetPrimaryMainFrame()
                       ->GetStoragePartition()
                       ->GetConfig(),
                   contents_->GetBrowserContext())
             : 0;
    const EngineOpening how = {EngineInPopup, true, 0, 0, 500, 600};
    if (!id || !Host().opened(from, id, &how) || !Tab::Find(id)) {
      Tab::Close(id);
      if (dismiss_) {
        std::move(dismiss_).Run(DismissReason::kOther);
      }
      return nullptr;
    }
    modal_ = id;
    content::WebContents* opened = Tab::Find(id)->web_contents();
    opened->GetController().LoadURLWithParams(
        content::NavigationController::LoadURLParams(url));
    return opened;
  }

  void CloseModalDialog() override {
    if (modal_) {
      Tab::CloseAndTell(std::exchange(modal_, 0));
    }
  }

  content::WebContents* GetRpWebContents() override { return contents_.get(); }

  base::WeakPtr<content::WebContents> contents_;
  EngineRequest request_ = 0;
  EngineTab modal_ = 0;
  DismissCallback dismiss_;
  base::WeakPtrFactory<Chooser> weak_{this};
};

class Passwords final
    : public content::DocumentService<blink::mojom::CredentialManager> {
 public:
  Passwords(content::RenderFrameHost& frame,
            mojo::PendingReceiver<blink::mojom::CredentialManager> receiver,
            base::SelfDeletingPassKey key)
      : DocumentService(frame, std::move(receiver), key) {}

 private:
  ~Passwords() override { Forget(request_); }

  EngineTab tab() {
    return render_frame_host().IsInPrimaryMainFrame() &&
                   origin().scheme() == "https"
               ? Tab::IdOf(content::WebContents::FromRenderFrameHost(
                     &render_frame_host()))
               : 0;
  }

  void Store(const CredentialInfo& credential,
             StoreCallback callback) override {
    if (tab() && AddonsAllow(kSavesPasswords) &&
        credential.type == CredentialType::CREDENTIAL_TYPE_PASSWORD &&
        credential.id && credential.password &&
        credential.id->size() <= kLongest &&
        credential.password->size() <= kLongest) {
      Forget(std::exchange(saving_, 0));
      saving_ = Ask(tab(), EngineAskSavePassword, origin().Serialize(),
                    Joined({base::UTF16ToUTF8(*credential.id),
                            base::UTF16ToUTF8(*credential.password)}),
                    base::DoNothing());
    }
    std::move(callback).Run();
  }

  void PreventSilentAccess(PreventSilentAccessCallback callback) override {
    quiet_ = false;
    std::move(callback).Run();
  }

  void Get(CredentialMediationRequirement mediation,
           bool passwords,
           const std::vector<GURL>& federations,
           GetCallback callback) override {
    if (request_) {
      std::move(callback).Run(CredentialManagerError::PENDING_REQUEST,
                              std::nullopt);
      return;
    }
    const bool silent = mediation == CredentialMediationRequirement::kSilent;
    if (!passwords || !tab() || (silent && !quiet_) ||
        mediation == CredentialMediationRequirement::kConditional) {
      std::move(callback).Run(CredentialManagerError::SUCCESS, CredentialInfo());
      return;
    }
    callback_ = std::move(callback);
    request_ =
        Ask(tab(), EngineAskPassword, origin().Serialize(),
            silent ? "silent" : "ask",
            base::BindOnce(&Passwords::Answered, weak_.GetWeakPtr()));
  }

  void Answered(bool yes, const std::string& text) {
    request_ = 0;
    const size_t end = text.find('\0');
    CredentialInfo credential;
    if (yes && end != std::string::npos) {
      credential.type = CredentialType::CREDENTIAL_TYPE_PASSWORD;
      credential.id = base::UTF8ToUTF16(text.substr(0, end));
      credential.password = base::UTF8ToUTF16(text.substr(end + 1));
    }
    std::move(callback_).Run(CredentialManagerError::SUCCESS, credential);
  }

  bool quiet_ = true;
  EngineRequest request_ = 0;
  EngineRequest saving_ = 0;
  GetCallback callback_;
  base::WeakPtrFactory<Passwords> weak_{this};
};

}

std::unique_ptr<content::IdentityRequestDialogController> MakeAccounts(
    content::WebContents* contents) {
  return std::make_unique<Chooser>(contents);
}

void BindPasswords(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::CredentialManager> receiver) {
  base::MakeSelfDeleting<Passwords>(*frame, std::move(receiver));
}

}
