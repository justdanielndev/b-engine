#include "engine/peek.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "engine/fields.mojom.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/mojom/forms/form_control_type.mojom-shared.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_form_control_element.h"
#include "third_party/blink/public/web/web_form_element.h"
#include "third_party/blink/public/web/web_frame_widget.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "ui/gfx/geometry/rect.h"

namespace engine {
namespace {

constexpr size_t kMostCovers = 500;

bool IsSecret(const blink::WebFormControlElement& field) {
  if (field.FormControlTypeForAutofill() ==
      blink::mojom::FormControlType::kInputPassword) {
    return true;
  }
  static constexpr auto kSecrets = base::MakeFixedFlatSet<std::string_view>(
      {"cc-csc", "cc-exp", "cc-exp-month", "cc-exp-year", "cc-name",
       "cc-number", "current-password", "new-password", "one-time-code"});
  const std::string kinds = base::ToLowerASCII(
      field.GetAttribute(blink::WebString::FromAscii("autocomplete")).Utf8());
  for (std::string_view one :
       base::SplitStringPiece(kinds, base::kWhitespaceASCII,
                              base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    if (kSecrets.contains(one)) {
      return true;
    }
  }
  return false;
}

bool TakesText(const blink::WebFormControlElement& field) {
  using Type = blink::mojom::FormControlType;
  switch (field.FormControlType()) {
    case Type::kInputEmail:
    case Type::kInputNumber:
    case Type::kInputSearch:
    case Type::kInputTelephone:
    case Type::kInputText:
    case Type::kInputUrl:
    case Type::kTextArea:
      return true;
    default:
      return false;
  }
}

class Peek : public content::RenderFrameObserver, public mojom::Peek {
 public:
  explicit Peek(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Peek>(
        base::BindRepeating(&Peek::Bind, base::Unretained(this)));
  }

 private:
  void Bind(mojo::PendingAssociatedReceiver<mojom::Peek> receiver) {
    receivers_.Add(this, std::move(receiver));
  }

  void OnDestruct() override { delete this; }

  void Look(LookCallback done) override {
    blink::WebLocalFrame* web = render_frame()->GetWebFrame();
    blink::WebFrameWidget* widget = web->LocalRoot()->FrameWidget();
    const blink::WebDocument page = web->GetDocument();
    if (page.IsNull() || !widget) {
      std::move(done).Run(true, {}, {});
      return;
    }
    std::vector<blink::WebFormControlElement> fields =
        page.UnassociatedFormControls();
    for (const blink::WebFormElement& form : page.GetOutermostForms()) {
      for (const blink::WebFormControlElement& one :
           form.GetFormControlElements()) {
        fields.push_back(one);
      }
    }
    std::vector<gfx::Rect> covers;
    const auto cover = [&](const blink::WebElement& one) {
      const gfx::Rect box =
          widget->BlinkSpaceToEnclosedDIPs(one.VisibleBoundsInWidget());
      if (!box.IsEmpty()) {
        covers.push_back(box);
      }
    };
    const blink::WebElement focused = page.FocusedElement();
    for (const blink::WebFormControlElement& one : fields) {
      if (one.VisibleBoundsInWidget().IsEmpty()) {
        continue;
      }
      if (IsSecret(one)) {
        std::move(done).Run(true, {}, {});
        return;
      }
      if (TakesText(one) &&
          (one.UserHasEditedTheField() || one == focused)) {
        cover(one);
      }
    }
    if (!focused.IsNull() && focused.IsEditable() &&
        !focused.IsFormControlElement()) {
      cover(focused);
    }
    std::vector<blink::WebNode> roots = {page};
    for (size_t at = 0; at < roots.size() && covers.size() < kMostCovers;
         ++at) {
      for (const blink::WebElement& one : roots[at].QuerySelectorAll(
               blink::WebString::FromAscii("*"))) {
        if (one.HasHTMLTagName("video")) {
          cover(one);
        }
        if (const blink::WebNode inner = one.OpenOrClosedShadowRoot();
            !inner.IsNull()) {
          roots.push_back(inner);
        }
      }
    }
    std::move(done).Run(covers.size() >= kMostCovers, std::move(covers),
                        web->GetScrollOffset());
  }

  mojo::AssociatedReceiverSet<mojom::Peek> receivers_;
};

}

void AddPeek(content::RenderFrame* frame) {
  new Peek(frame);
}

}
