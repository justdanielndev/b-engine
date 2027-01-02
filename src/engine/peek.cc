#include "engine/peek.h"

#include <algorithm>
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
#include "content/public/renderer/render_frame_observer_tracker.h"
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
#include "third_party/blink/public/web/web_node.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"

namespace engine {
namespace {

constexpr size_t kMostCovers = 500;
constexpr size_t kMostEdits = 20;
constexpr size_t kMostWords = 200;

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

bool IsCardNumber(std::string_view value) {
  int digits = 0;
  int sum = 0;
  for (size_t at = value.size(); at > 0; --at) {
    const char one = value[at - 1];
    if (one == ' ' || one == '-') {
      continue;
    }
    if (!base::IsAsciiDigit(one)) {
      return false;
    }
    const int digit = (one - '0') * (digits % 2 + 1);
    sum += digit / 10 + digit % 10;
    ++digits;
  }
  return digits >= 13 && digits <= 19 && sum && sum % 10 == 0;
}

bool IsDelicate(const blink::WebFormControlElement& field) {
  static constexpr std::string_view kParts[] = {
      "accesskey",    "apikey",         "cardno",      "cardnumber",
      "ccnum",        "contrase",       "contrasinal", "creditcard",
      "cvc",          "cvv",            "onetime",     "passcode",
      "passphrase",   "passwd",         "password",    "privatekey",
      "recoverycode", "recoveryphrase", "secret",      "securitycode",
      "seedphrase",   "socialsecurity", "tarjeta",     "token",
      "verificationcode"};
  static constexpr auto kWords = base::MakeFixedFlatSet<std::string_view>(
      {"2fa", "csc", "iban", "mfa", "otp", "pan", "pin", "pwd", "ssn",
       "totp"});
  for (const char* name : {"name", "id", "placeholder", "aria-label"}) {
    const std::string said = base::ToLowerASCII(
        field.GetAttribute(blink::WebString::FromAscii(name)).Utf8());
    std::string whole;
    for (std::string_view one : base::SplitStringPiece(
             said, " \t\r\n-_.:/[]()*", base::TRIM_WHITESPACE,
             base::SPLIT_WANT_NONEMPTY)) {
      if (kWords.contains(one)) {
        return true;
      }
      whole.append(one);
    }
    for (std::string_view one : kParts) {
      if (whole.find(one) != std::string::npos) {
        return true;
      }
    }
  }
  return IsCardNumber(field.Value().Utf8());
}

bool HasText(const blink::WebElement& one) {
  return !one.IsNull() && one.IsConnected() &&
         !base::TrimWhitespaceASCII(one.TextContentAbridged(kMostWords).Utf8(),
                                    base::TRIM_ALL)
              .empty();
}

class Peek : public content::RenderFrameObserver,
             public content::RenderFrameObserverTracker<Peek>,
             public mojom::Peek {
 public:
  explicit Peek(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<Peek>(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Peek>(
        base::BindRepeating(&Peek::Bind, base::Unretained(this)));
  }

  void Press(const blink::WebNode& node) {
    pressed_.clear();
    for (blink::WebNode at = node; !at.IsNull(); at = at.ParentOrShadowHostNode()) {
      if (at.IsLink() && at.IsElementNode()) {
        std::string words;
        base::TruncateUTF8ToByteSize(
            base::CollapseWhitespaceASCII(
                at.To<blink::WebElement>().TextContentAbridged(kMostWords).Utf8(), true),
            kMostWords, &words);
        pressed_ = std::move(words);
        return;
      }
    }
  }

  void Edit(const blink::WebElement& element) {
    if (std::ranges::contains(edits_, element)) {
      return;
    }
    if (edits_.size() >= kMostEdits) {
      std::erase_if(edits_, [](const blink::WebElement& one) {
        return !HasText(one);
      });
    }
    edits_.push_back(element);
  }

 private:
  void DidCreateNewDocument() override {
    pressed_.clear();
    edits_.clear();
  }

  void Pressed(PressedCallback done) override {
    std::move(done).Run(pressed_);
  }

  void Bind(mojo::PendingAssociatedReceiver<mojom::Peek> receiver) {
    receivers_.Add(this, std::move(receiver));
  }

  void OnDestruct() override { delete this; }

  void Look(LookCallback done) override {
    blink::WebLocalFrame* web = render_frame()->GetWebFrame();
    blink::WebFrameWidget* widget = web->LocalRoot()->FrameWidget();
    const blink::WebDocument page = web->GetDocument();
    if (page.IsNull() || !widget) {
      std::move(done).Run(nullptr);
      return;
    }
    auto seen = mojom::Seen::New();
    std::vector<blink::WebFormControlElement> fields =
        page.UnassociatedFormControls();
    for (const blink::WebFormElement& form : page.GetOutermostForms()) {
      for (const blink::WebFormControlElement& one :
           form.GetFormControlElements()) {
        fields.push_back(one);
      }
    }
    std::vector<gfx::Rect>& covers = seen->covers;
    const auto add = [&](const blink::WebElement& one,
                         std::vector<gfx::Rect>& to) {
      const gfx::Rect box =
          widget->BlinkSpaceToEnclosedDIPs(one.VisibleBoundsInWidget());
      if (!box.IsEmpty()) {
        to.push_back(box);
      }
    };
    for (const blink::WebFormControlElement& one : fields) {
      if (one.UserHasEditedTheField() && !one.Value().IsEmpty() &&
          (TakesText(one) || IsSecret(one))) {
        seen->typed = true;
      }
      if (one.Value().IsEmpty()) {
        continue;
      }
      if (IsSecret(one) || (TakesText(one) && IsDelicate(one))) {
        add(one, covers);
      }
    }
    for (const blink::WebElement& one : edits_) {
      if (HasText(one)) {
        seen->typed = true;
      }
    }
    std::vector<blink::WebNode> roots = {page};
    for (size_t at = 0; at < roots.size() && seen->films.size() < kMostCovers;
         ++at) {
      for (const blink::WebElement& one : roots[at].QuerySelectorAll(
               blink::WebString::FromAscii("*"))) {
        if (one.HasHTMLTagName("video")) {
          add(one, seen->films);
        }
        if (const blink::WebNode inner = one.OpenOrClosedShadowRoot();
            !inner.IsNull()) {
          roots.push_back(inner);
        }
      }
    }
    seen->secret |= covers.size() >= kMostCovers;
    seen->at =
        widget->BlinkSpaceToDIPs(gfx::RectF(web->GetScrollOffset(), gfx::SizeF()))
            .origin();
    std::move(done).Run(std::move(seen));
  }

  std::string pressed_;
  std::vector<blink::WebElement> edits_;
  mojo::AssociatedReceiverSet<mojom::Peek> receivers_;
};

}

void AddPeek(content::RenderFrame* frame) {
  new Peek(frame);
}

void NotePress(content::RenderFrame* frame, const blink::WebNode& node) {
  if (Peek* peek = Peek::Get(frame)) {
    peek->Press(node);
  }
}

void NoteEdit(content::RenderFrame* frame, const blink::WebElement& element) {
  if (Peek* peek = Peek::Get(frame)) {
    peek->Edit(element);
  }
}

}
