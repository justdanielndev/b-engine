#include "engine/print.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "components/embedder_support/user_agent_utils.h"
#include "components/printing/browser/print_composite_client.h"
#include "components/printing/browser/print_manager_utils.h"
#include "components/printing/browser/print_to_pdf/pdf_print_utils.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "ui/accessibility/ax_tree_update.h"
#include "url/gurl.h"

namespace engine {
namespace {

std::optional<Paper>& Chosen() {
  static std::optional<Paper> paper;
  return paper;
}

printing::mojom::PrintPagesParamsPtr Settings() {
  const Paper paper = Chosen() ? *Chosen() : GetPaper();
  auto settings = print_to_pdf::GetPrintPagesParams(
      GURL(), false, false, false, 1.0, paper.width / 72, paper.height / 72,
      paper.top / 72, paper.bottom / 72, paper.left / 72, paper.right / 72,
      std::nullopt, std::nullopt, true, false, false);
  auto* found = std::get_if<printing::mojom::PrintPagesParamsPtr>(&settings);
  return found ? std::move(*found) : nullptr;
}

}

void Printer::Attach(content::WebContents* contents) {
  printing::CreateCompositeClientIfNeeded(contents,
                                          embedder_support::GetUserAgent());
  CreateForWebContents(contents);
}

void Printer::Bind(
    content::RenderFrameHost* frame,
    mojo::PendingAssociatedReceiver<printing::mojom::PrintManagerHost>
        receiver) {
  Printer* printer =
      FromWebContents(content::WebContents::FromRenderFrameHost(frame));
  if (printer) {
    printer->BindReceiver(std::move(receiver), frame);
  }
}

Printer::Printer(content::WebContents* contents)
    : printing::PrintManager(contents),
      content::WebContentsUserData<Printer>(*contents) {}

Printer::~Printer() = default;

void Printer::Print() {
  content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
  if (frame->IsRenderFrameLive()) {
    GetPrintRenderFrame(frame)->PrintRequestedPages();
  }
}

void Printer::GetDefaultPrintSettings(
    GetDefaultPrintSettingsCallback callback) {
  printing::mojom::PrintPagesParamsPtr settings = Settings();
  std::move(callback).Run(settings ? std::move(settings->params) : nullptr);
}

void Printer::ScriptedPrint(printing::mojom::ScriptedPrintParamsPtr params,
                            ScriptedPrintCallback callback) {
  printing::mojom::PrintPagesParamsPtr settings;
  if (CurrentTargetFrame().IsActive() &&
      web_contents()->GetVisibility() == content::Visibility::VISIBLE) {
    settings = Settings();
  }
  set_cookie(settings ? settings->params->document_cookie : 0);
  std::move(callback).Run(std::move(settings));
}

void Printer::DidPrintDocument(
    printing::mojom::DidPrintDocumentParamsPtr params,
    DidPrintDocumentCallback callback) {
  const printing::mojom::DidPrintContentParams& content = *params->content;
  if (!IsValidCookie(params->document_cookie) ||
      !content.metafile_data_region.IsValid()) {
    std::move(callback).Run(false);
    return;
  }
  set_cookie(0);
  auto* client =
      printing::PrintCompositeClient::FromWebContents(web_contents());
  if (!client) {
    Done(std::move(callback),
         printing::mojom::PrintCompositor::Status::kSuccess,
         content.metafile_data_region.Duplicate());
    return;
  }
  client->CompositeDocument(
      params->document_cookie, CurrentTargetFrame(), content, false,
      ui::AXTreeUpdate(), printing::mojom::GenerateDocumentOutline::kNone,
      base::BindOnce(&Printer::Done, weak_.GetWeakPtr(), std::move(callback)));
}

void Printer::GetPrintPreviewParams(GetPrintPreviewParamsCallback callback) {
  std::move(callback).Run(nullptr);
}

void Printer::SetupScriptedPrintPreview(
    SetupScriptedPrintPreviewCallback callback) {
  std::move(callback).Run();
}

void Printer::ShowScriptedPrintPreview() {}

void Printer::RequestPrintPreview(
    printing::mojom::RequestPrintPreviewParamsPtr params) {}

void Printer::CheckForCancel(const base::UnguessableToken& preview,
                             int32_t request,
                             CheckForCancelCallback callback) {
  std::move(callback).Run(true);
}

void Printer::SetAccessibilityTree(int32_t cookie,
                                   const ui::AXTreeUpdate& tree) {}

void Printer::Done(DidPrintDocumentCallback callback,
                   printing::mojom::PrintCompositor::Status status,
                   base::ReadOnlySharedMemoryRegion region) {
  base::ReadOnlySharedMemoryMapping pdf = region.Map();
  const bool ok =
      status == printing::mojom::PrintCompositor::Status::kSuccess &&
      pdf.IsValid();
  std::move(callback).Run(ok);
  const EngineTab tab = Tab::IdOf(web_contents());
  if (ok && tab) {
    const std::string title =
        base::UTF16ToUTF8(web_contents()->GetTitle());
    Host().printed(
        tab, Text(title),
        Text(base::as_string_view(pdf.GetMemoryAsSpan<const uint8_t>())));
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Printer);

}

void EnginePaper(double width, double height, double margin) {
  if (width < 72 || height < 72 || margin < 0 ||
      margin * 2 > std::min(width, height) - 36) {
    engine::Chosen().reset();
    return;
  }
  engine::Chosen() =
      engine::Paper{width, height, margin, margin, margin, margin};
}
