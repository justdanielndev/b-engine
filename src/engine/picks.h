#ifndef ENGINE_PICKS_H_
#define ENGINE_PICKS_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "engine/pick.h"
#include "third_party/blink/public/mojom/choosers/color_chooser.mojom-blink.h"
#include "third_party/blink/public/mojom/choosers/date_time_chooser.mojom-blink.h"
#include "third_party/blink/public/mojom/frame/user_activation_notification_type.mojom-blink.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/event_type_names.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/web_frame_widget_impl.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/html/forms/color_chooser.h"
#include "third_party/blink/renderer/core/html/forms/color_chooser_client.h"
#include "third_party/blink/renderer/core/html/forms/date_time_chooser.h"
#include "third_party/blink/renderer/core/html/forms/date_time_chooser_client.h"
#include "third_party/blink/renderer/core/html/forms/html_form_control_element.h"
#include "third_party/blink/renderer/core/html/forms/html_opt_group_element.h"
#include "third_party/blink/renderer/core/html/forms/html_option_element.h"
#include "third_party/blink/renderer/core/html/forms/html_select_element.h"
#include "third_party/blink/renderer/core/html/forms/popup_menu.h"
#include "third_party/blink/renderer/core/html/html_hr_element.h"
#include "third_party/blink/renderer/core/input/event_handler.h"
#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/runtime_enabled_features.h"
#include "third_party/blink/renderer/platform/text/date_components.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"

namespace engine {
PickOpen g_pick = nullptr;
TipShow g_tip = nullptr;
}

namespace blink {
namespace {

class Fields {
 public:
  void Add(const std::string& one) {
    if (!std::exchange(first_, false))
      all_ += '\0';
    for (char sign : one)
      if (sign)
        all_ += sign;
  }
  void Add(const String& one) { Add(one.Utf8()); }
  void Add(const char* one) { Add(std::string(one)); }
  const std::string& all() const { return all_; }

 private:
  bool first_ = true;
  std::string all_;
};

gfx::Rect BoxOf(const Element& element) {
  LocalFrame* frame = element.GetDocument().GetFrame();
  WebFrameWidgetImpl* widget =
      frame ? WebLocalFrameImpl::FromFrame(frame)->LocalRootFrameWidget()
            : nullptr;
  return widget ? widget->BlinkSpaceToEnclosedDIPs(element.BoundsInWidget())
                : gfx::Rect();
}

void Hover(Element& element, bool frozen) {
  if (auto* control = DynamicTo<HTMLFormControlElement>(element))
    control->SetFreezeHoverForOpenPopup(frozen);
}

class OwnMenu final : public PopupMenu {
 public:
  OwnMenu(LocalFrame& frame, HTMLSelectElement& select)
      : frame_(frame), select_(select) {}

  void Trace(Visitor* visitor) const override {
    visitor->Trace(frame_);
    visitor->Trace(select_);
    visitor->Trace(numbers_);
    PopupMenu::Trace(visitor);
  }

  void Show(ShowEventType) override {
    link_.reset();
    numbers_.clear();
    if (!select_)
      return;
    const gfx::Rect box = BoxOf(*select_);
    if (!select_)
      return;
    const std::string detail = Detail();
    if (!detail.empty())
      link_ = engine::g_pick(
          WebLocalFrameImpl::FromFrame(frame_.Get()), engine::kPickList, box,
          detail, BindRepeating(&OwnMenu::Said, WrapWeakPersistent(this)));
    if (!link_)
      Hide();
  }

  void Hide() override {
    link_.reset();
    if (select_)
      select_->PopupDidHide();
  }

  void UpdateFromElement(UpdateReason reason) override {
    if (reason == kByStyleChange || waits_ || !select_)
      return;
    waits_ = true;
    select_->GetDocument()
        .GetTaskRunner(TaskType::kUserInteraction)
        ->PostTask(FROM_HERE, BindOnce(&OwnMenu::Update, WrapPersistent(this)));
  }

  void DisconnectClient() override {
    Hide();
    select_ = nullptr;
  }

 private:
  void Update() {
    waits_ = false;
    if (!link_ || !select_)
      return;
    select_->GetDocument().UpdateStyleAndLayoutTree();
    if (!link_ || !select_)
      return;
    const gfx::Rect box = BoxOf(*select_);
    if (!link_ || !select_)
      return;
    const std::string detail = Detail();
    if (detail.empty())
      Hide();
    else if (link_)
      link_->Change(box, detail);
  }

  std::string Detail() {
    Fields all;
    const ComputedStyle* style = select_->GetComputedStyle();
    if (!style)
      return std::string();
    all.Add(select_->IsMultiple() ? "many" : "one");
    all.Add(style->Direction() == TextDirection::kRtl ? "rtl" : "ltr");
    bool any = false;
    for (const auto& item : select_->GetListItems()) {
      if (select_->ItemIsDisplayNone(*item, true))
        continue;
      const bool line = IsA<HTMLHRElement>(*item),
                 group = IsA<HTMLOptGroupElement>(*item);
      std::string what = line ? "line" : group ? "group" : "option";
      if (auto* option = DynamicTo<HTMLOptionElement>(*item)) {
        if (option->Selected())
          what += " chosen";
        if (option->NearestAncestorOptgroup())
          what += " inside";
      }
      if (!line && item->IsDisabledFormControl())
        what += " off";
      if (const ComputedStyle* own = select_->ItemComputedStyle(*item);
          own && own->Direction() != style->Direction())
        what += own->Direction() == TextDirection::kRtl ? " rtl" : " ltr";
      const auto number = numbers_.insert(item.Get(), next_);
      if (number.is_new_entry)
        ++next_;
      all.Add(what);
      all.Add(base::NumberToString(number.stored_value->value));
      if (auto* option = DynamicTo<HTMLOptionElement>(*item))
        all.Add(option->DisplayLabel());
      else
        all.Add(select_->ItemText(*item));
      all.Add(String(item->title()));
      any = true;
    }
    return any ? all.all() : std::string();
  }

  void Said(bool good, bool over, const std::string& text) {
    if (!select_ || !link_)
      return;
    link_.reset();
    HTMLSelectElement* select = select_;
    if (!good)
      return select->PopupDidHide();
    frame_->NotifyUserActivation(
        mojom::blink::UserActivationNotificationType::kInteraction);
    select->PopupDidHide();
    std::vector<int> wanted;
    for (const auto& one : base::SplitStringPiece(
             text, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      int number = 0;
      if (!base::StringToInt(one, &number))
        return;
      wanted.push_back(number);
    }
    Vector<int> found;
    int place = 0;
    for (const auto& item : select->GetListItems()) {
      const auto at = numbers_.find(item.Get());
      if (at != numbers_.end() && std::ranges::contains(wanted, at->value) &&
          IsA<HTMLOptionElement>(*item) && !item->IsDisabledFormControl() &&
          !select->ItemIsDisplayNone(*item, true))
        found.push_back(place);
      ++place;
    }
    if (select->IsMultiple()) {
      select->SelectMultipleOptions(found);
    } else if (found.size() == 1) {
      select->SelectOptionByPopup(found[0]);
    } else {
      return;
    }
    LocalFrame* frame = select->GetDocument().GetFrame();
    if (!RuntimeEnabledFeatures::ExternalPopupMenuClickEventEnabled() || !frame)
      return;
    WebMouseEvent event;
    event.SetFrameScale(1);
    const PhysicalRect box = select->BoundingBox();
    event.SetPositionInWidget(box.X(), box.Y());
    event.SetTimeStamp(base::TimeTicks::Now());
    frame->GetEventHandler().HandleTargetedMouseEvent(
        select, event, event_type_names::kClick, Vector<WebMouseEvent>(),
        Vector<WebMouseEvent>());
  }

  Member<LocalFrame> frame_;
  Member<HTMLSelectElement> select_;
  HeapHashMap<WeakMember<HTMLElement>, int> numbers_;
  int next_ = 0;
  bool waits_ = false;
  std::unique_ptr<engine::PickLink> link_;
};

class OwnColor final : public GarbageCollected<OwnColor>, public ColorChooser {
 public:
  OwnColor(LocalFrame* frame, ColorChooserClient* client) : client_(client) {
    link_ = engine::g_pick(
        WebLocalFrameImpl::FromFrame(frame), engine::kPickColor,
        BoxOf(client->OwnerElement()), Detail(),
        BindRepeating(&OwnColor::Said, WrapWeakPersistent(this)));
    if (link_)
      Hover(client->OwnerElement(), true);
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(client_);
    ColorChooser::Trace(visitor);
  }

  void SetSelectedColor(const Color&) override {
    if (!link_ || !client_ || saying_)
      return;
    const gfx::Rect box = BoxOf(client_->OwnerElement());
    if (!link_ || !client_)
      return;
    const std::string detail = Detail();
    if (link_)
      link_->Change(box, detail);
  }

  void EndChooser() override {
    link_.reset();
    ColorChooserClient* client = client_;
    client_ = nullptr;
    if (!client)
      return;
    Hover(client->OwnerElement(), false);
    client->DidEndChooser();
  }

  AXObject* RootAXObject(Element*) override { return nullptr; }
  bool IsPickerVisible() const override { return !!link_; }

 private:
  static String Written(const Color& color, bool alpha) {
    static constexpr char kSigns[] = "0123456789abcdef";
    const uint32_t bits = color.Rgb();
    std::string out = "#";
    for (int shift = 20; shift >= 0; shift -= 4)
      out += kSigns[(bits >> shift) & 15];
    if (alpha) {
      out += kSigns[bits >> 28];
      out += kSigns[(bits >> 24) & 15];
    }
    return String::FromUtf8(out);
  }

  std::string Detail() {
    Fields all;
    const bool alpha = client_->ShouldShowAlpha();
    all.Add(Written(client_->CurrentColor(), alpha));
    all.Add(alpha ? "alpha" : "");
    if (client_->ShouldShowSuggestions()) {
      for (const auto& one : client_->Suggestions()) {
        all.Add(Written(Color::FromRGBA32(one->color), alpha));
        all.Add(one->label);
      }
    }
    return all.all();
  }

  void Said(bool good, bool over, const std::string& text) {
    if (!client_ || !link_)
      return;
    Color color;
    if (good && text.starts_with('#') &&
        Color::ParseHexColor(String::FromUtf8(text.substr(1)), color)) {
      saying_ = true;
      client_->DidChooseColor(client_->ShouldShowAlpha() ? color
                                                         : color.MakeOpaque());
      saying_ = false;
    }
    if (over)
      EndChooser();
  }

  Member<ColorChooserClient> client_;
  bool saying_ = false;
  std::unique_ptr<engine::PickLink> link_;
};

String Written(double value, InputType::Type type) {
  DateComponents parts;
  switch (type) {
    case InputType::Type::kDate:
      parts.SetMillisecondsSinceEpochForDate(value);
      break;
    case InputType::Type::kDateTimeLocal:
      parts.SetMillisecondsSinceEpochForDateTimeLocal(value);
      break;
    case InputType::Type::kMonth:
      parts.SetMonthsSinceEpoch(value);
      break;
    case InputType::Type::kTime:
      parts.SetMillisecondsSinceMidnight(value);
      break;
    case InputType::Type::kWeek:
      parts.SetMillisecondsSinceEpochForWeek(value);
      break;
    default:
      break;
  }
  return parts.GetType() == DateComponents::kInvalid ? String("")
                                                     : parts.ToString();
}

class OwnDate final : public DateTimeChooser {
 public:
  OwnDate(LocalFrame* frame,
          DateTimeChooserClient* client,
          const DateTimeChooserParameters& asked)
      : client_(client) {
    Fields all;
    all.Add(InputType::TypeToString(asked.type).GetString());
    all.Add(Written(asked.double_value, asked.type));
    all.Add(Written(asked.minimum, asked.type));
    all.Add(Written(asked.maximum, asked.type));
    all.Add(base::NumberToString(asked.step));
    all.Add(base::NumberToString(asked.step_base));
    all.Add(asked.required ? "required" : "");
    all.Add(asked.has_millisecond ? "thousandths"
            : asked.has_second    ? "seconds"
                                  : "");
    all.Add(asked.locale.GetString());
    for (const auto& one : asked.suggestions) {
      all.Add(Written(one->value, asked.type));
      all.Add(one->localized_value);
      all.Add(one->label);
    }
    link_ =
        engine::g_pick(WebLocalFrameImpl::FromFrame(frame), engine::kPickDate,
                       BoxOf(client->OwnerElement()), all.all(),
                       BindRepeating(&OwnDate::Said, WrapWeakPersistent(this)));
    if (link_)
      Hover(client->OwnerElement(), true);
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(client_);
    DateTimeChooser::Trace(visitor);
  }

  void EndChooser() override {
    link_.reset();
    DateTimeChooserClient* client = client_;
    client_ = nullptr;
    if (!client)
      return;
    if (client->HasOwnerElement())
      Hover(client->OwnerElement(), false);
    client->DidEndChooser();
  }

  AXObject* RootAXObject(Element*) override { return nullptr; }
  bool IsPickerVisible() const override { return !!link_; }

 private:
  void Said(bool good, bool over, const std::string& text) {
    if (!client_ || !link_)
      return;
    if (good && client_->HasOwnerElement())
      client_->DidChooseValue(String::FromUtf8(text));
    if (over)
      EndChooser();
  }

  Member<DateTimeChooserClient> client_;
  std::unique_ptr<engine::PickLink> link_;
};

void ShowTip(LocalFrame& frame, const String& text, TextDirection direction) {
  Element* at =
      frame.GetDocument() ? frame.GetDocument()->HoverElement() : nullptr;
  for (Element* one = at; one; one = one->ParentOrShadowHostElement())
    if (one->title() == text) {
      at = one;
      break;
    }
  engine::g_tip(WebLocalFrameImpl::FromFrame(frame),
                at ? BoxOf(*at) : gfx::Rect(), text.Utf8(),
                direction == TextDirection::kRtl);
}

}
}

#endif
