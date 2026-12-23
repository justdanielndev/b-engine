#ifndef ENGINE_PRINT_H_
#define ENGINE_PRINT_H_

#include "base/memory/read_only_shared_memory_region.h"
#include "base/memory/weak_ptr.h"
#include "components/printing/browser/print_manager.h"
#include "components/services/print_compositor/public/mojom/print_compositor.mojom.h"
#include "content/public/browser/web_contents_user_data.h"

namespace engine {

class Printer : public printing::PrintManager,
                public content::WebContentsUserData<Printer> {
 public:
  static void Attach(content::WebContents* contents);
  static void Bind(
      content::RenderFrameHost* frame,
      mojo::PendingAssociatedReceiver<printing::mojom::PrintManagerHost>
          receiver);

  ~Printer() override;

  void Print();

 private:
  friend class content::WebContentsUserData<Printer>;

  explicit Printer(content::WebContents* contents);

  void GetDefaultPrintSettings(
      GetDefaultPrintSettingsCallback callback) override;
  void ScriptedPrint(printing::mojom::ScriptedPrintParamsPtr params,
                     ScriptedPrintCallback callback) override;
  void DidPrintDocument(printing::mojom::DidPrintDocumentParamsPtr params,
                        DidPrintDocumentCallback callback) override;
  void GetPrintPreviewParams(GetPrintPreviewParamsCallback callback) override;
  void SetupScriptedPrintPreview(
      SetupScriptedPrintPreviewCallback callback) override;
  void ShowScriptedPrintPreview() override;
  void RequestPrintPreview(
      printing::mojom::RequestPrintPreviewParamsPtr params) override;
  void CheckForCancel(const base::UnguessableToken& preview,
                      int32_t request,
                      CheckForCancelCallback callback) override;
  void SetAccessibilityTree(int32_t cookie,
                            const ui::AXTreeUpdate& tree) override;

  void Done(DidPrintDocumentCallback callback,
            printing::mojom::PrintCompositor::Status status,
            base::ReadOnlySharedMemoryRegion region);

  base::WeakPtrFactory<Printer> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
