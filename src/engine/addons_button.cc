#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/strings/stringprintf.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/color_parser.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/pane.h"
#include "engine/tab.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_icon_factory.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/browser/icon_util.h"
#include "extensions/browser/permissions/active_tab_permission_granter.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest_handlers/icons_handler.h"
#include "extensions/common/manifest_handlers/options_page_info.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/page_transition_types.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace engine {
namespace {

using content::BrowserContext;
using content::WebContents;
using extensions::Extension;
using extensions::ExtensionAction;
using extensions::ExtensionId;
using Action = Call::Action;

constexpr gfx::Size kSmallest(25, 25);
constexpr gfx::Size kLargest(800, 600);
constexpr size_t kLongestBadge = 100;
constexpr base::TimeDelta kIconPatience = base::Seconds(2);

class Popup : public content::WebContentsObserver,
              public content::WebContentsUserData<Popup> {
 public:
  EngineTab from() const { return from_; }

 private:
  friend class content::WebContentsUserData<Popup>;
  Popup(WebContents* contents, EngineTab from)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Popup>(*contents),
        from_(from) {}

  void RenderFrameCreated(content::RenderFrameHost* frame) override {
    if (frame == web_contents()->GetPrimaryMainFrame()) {
      Fit();
    }
  }
  void PrimaryPageChanged(content::Page& page) override { Fit(); }

  void Fit() {
    if (content::RenderWidgetHostView* view =
            web_contents()->GetPrimaryMainFrame()->GetView()) {
      view->EnableAutoResize(kSmallest, kLargest);
    }
  }

  const EngineTab from_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Popup);

bool IsBlank(const SkBitmap& bitmap) {
  for (int y = 0; y < bitmap.height(); ++y) {
    for (int x = 0; x < bitmap.width(); ++x) {
      if (SkColorGetA(bitmap.getColor(x, y)) != SK_AlphaTRANSPARENT) {
        return false;
      }
    }
  }
  return true;
}

class Picture : public extensions::ExtensionActionIconFactory::Observer,
                public extensions::ExtensionRegistryObserver {
 public:
  Picture(BrowserContext* browser,
          const Extension* addon,
          ExtensionAction* button,
          int tab,
          int size,
          void* context,
          EngineImageDone done)
      : id_(addon->id()),
        tab_(tab),
        size_(size),
        context_(context),
        done_(done),
        icons_(addon, button, this) {
    watch_.Observe(extensions::ExtensionRegistry::Get(browser));
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&Picture::Try, weak_.GetWeakPtr(), false));
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Picture::Try, weak_.GetWeakPtr(), true),
        kIconPatience);
  }

 private:
  void OnIconUpdated() override { Try(false); }

  void OnExtensionUnloaded(BrowserContext* browser,
                           const Extension* addon,
                           extensions::UnloadedExtensionReason reason) override {
    if (addon->id() == id_) {
      Gone();
    }
  }

  void OnShutdown(extensions::ExtensionRegistry* registry) override { Gone(); }

  void Gone() {
    done_(context_, {});
    delete this;
  }

  void Try(bool last) {
    const gfx::Image image = icons_.GetIcon(tab_);
    const gfx::ImageSkia* skia =
        image.IsEmpty() ? nullptr : image.ToImageSkia();
    SkBitmap bitmap = skia ? skia->GetRepresentation(static_cast<float>(size_) /
                                                     std::max(1, skia->width()))
                                 .GetBitmap()
                           : SkBitmap();
    if (!last && IsBlank(bitmap)) {
      return;
    }
    if (!bitmap.drawsNothing() && bitmap.width() != size_) {
      bitmap = skia::ImageOperations::Resize(
          bitmap, skia::ImageOperations::RESIZE_BEST, size_, size_);
    }
    const std::vector<uint8_t> png =
        gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, false)
            .value_or(std::vector<uint8_t>());
    done_(context_, Text(base::as_string_view(png)));
    delete this;
  }

  const ExtensionId id_;
  const int tab_;
  const int size_;
  const raw_ptr<void> context_;
  const EngineImageDone done_;
  extensions::ExtensionActionIconFactory icons_;
  base::ScopedObservation<extensions::ExtensionRegistry,
                          extensions::ExtensionRegistryObserver>
      watch_{this};
  base::WeakPtrFactory<Picture> weak_{this};
};

ExtensionAction* ButtonOf(BrowserContext* context, const Extension& addon) {
  return extensions::ExtensionActionManager::Get(context)->GetExtensionAction(
      addon);
}

std::string Shade(SkColor color) {
  return SkColorGetA(color) == SK_AlphaTRANSPARENT
             ? std::string()
             : base::StringPrintf("%02X%02X%02X", SkColorGetR(color),
                                  SkColorGetG(color), SkColorGetB(color));
}

struct Aim {
  raw_ptr<ExtensionAction> button = nullptr;
  int tab = ExtensionAction::kDefaultTabId;
  raw_ptr<const base::DictValue> wish = nullptr;
  std::string problem;
};

Aim AimOf(Call& call) {
  Aim aim;
  aim.button = ButtonOf(call.browser_context(), *call.extension());
  aim.wish = call.Dict(0);
  if (!aim.button) {
    aim.problem = "This extension has no action specified.";
    return aim;
  }
  const std::optional<int> tab =
      aim.wish ? aim.wish->FindInt("tabId") : call.Number(0);
  if (tab) {
    aim.tab = *tab;
    if (!TabNumbered(call.browser_context(), *tab)) {
      aim.problem = "No tab with id: " + base::NumberToString(*tab) + ".";
    }
  }
  return aim;
}

Action Said(Call& call, const Aim& aim) {
  WebContents* contents = TabNumbered(call.browser_context(), aim.tab);
  Host().addon(Text(call.extension_id()), Tab::IdOf(contents));
  return call.None();
}

std::optional<SkColor> ColorOf(const base::Value* value) {
  SkColor color = 0;
  if (value && value->is_string()) {
    return content::ParseCssColorString(value->GetString(), &color)
               ? std::optional<SkColor>(color)
               : std::nullopt;
  }
  const base::ListValue* list = value ? value->GetIfList() : nullptr;
  if (!list || list->size() != 4 ||
      std::ranges::any_of(
          *list, [](const base::Value& each) { return !each.is_int(); })) {
    return std::nullopt;
  }
  return SkColorSetARGB((*list)[3].GetInt(), (*list)[0].GetInt(),
                        (*list)[1].GetInt(), (*list)[2].GetInt());
}

base::Value ColorValue(SkColor color) {
  base::ListValue list;
  list.Append(static_cast<int>(SkColorGetR(color)));
  list.Append(static_cast<int>(SkColorGetG(color)));
  list.Append(static_cast<int>(SkColorGetB(color)));
  list.Append(static_cast<int>(SkColorGetA(color)));
  return base::Value(std::move(list));
}

template <typename Body>
Action With(Call& call, bool needs_wish, Body body) {
  const Aim aim = AimOf(call);
  if (!aim.problem.empty()) {
    return call.Fail(aim.problem);
  }
  return needs_wish && !aim.wish ? call.Bad() : body(aim);
}

Action SetTitle(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    const std::string* title = aim.wish->FindString("title");
    if (!title) {
      return call.Bad();
    }
    aim.button->SetTitle(aim.tab, *title);
    return Said(call, aim);
  });
}

Action GetTitle(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(base::Value(aim.button->GetTitle(aim.tab)));
  });
}

Action SetIcon(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    gfx::ImageSkia icon;
    const base::DictValue* pictures = aim.wish->FindDict("imageData");
    if (!pictures ||
        extensions::ParseIconFromCanvasDictionary(*pictures, &icon) !=
            extensions::IconParseResult::kSuccess ||
        icon.isNull()) {
      return call.Fail("Icon invalid.");
    }
    aim.button->SetIcon(aim.tab, gfx::Image(icon));
    return Said(call, aim);
  });
}

Action SetPopup(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    const std::string* page = aim.wish->FindString("popup");
    if (!page) {
      return call.Bad();
    }
    GURL url;
    if (!page->empty()) {
      url = call.extension()->ResolveExtensionURL(*page);
      if (!url.is_valid() || !url.SchemeIs(extensions::kExtensionScheme) ||
          url.host() != call.extension_id()) {
        return call.Fail("The popup must be a page of the extension.");
      }
    }
    aim.button->SetPopupUrl(aim.tab, url);
    return Said(call, aim);
  });
}

Action GetPopup(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(base::Value(aim.button->GetPopupUrl(aim.tab).spec()));
  });
}

Action SetBadge(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    const std::string* text = aim.wish->FindString("text");
    if (text && text->size() > kLongestBadge) {
      return call.Fail("The badge text is too long.");
    }
    if (text) {
      aim.button->SetBadgeText(aim.tab, *text);
    } else {
      aim.button->ClearBadgeText(aim.tab);
    }
    return Said(call, aim);
  });
}

Action GetBadge(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(base::Value(aim.button->GetDisplayBadgeText(aim.tab)));
  });
}

Action SetColor(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    const std::optional<SkColor> color = ColorOf(aim.wish->Find("color"));
    if (!color) {
      return call.Fail("The color specification could not be parsed.");
    }
    aim.button->SetBadgeBackgroundColor(aim.tab, *color);
    return Said(call, aim);
  });
}

Action GetColor(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(ColorValue(aim.button->GetBadgeBackgroundColor(aim.tab)));
  });
}

Action SetTextColor(Call& call) {
  return With(call, true, [&](const Aim& aim) {
    const std::optional<SkColor> color = ColorOf(aim.wish->Find("color"));
    if (!color || SkColorGetA(*color) == SK_AlphaTRANSPARENT) {
      return call.Fail("The color specification could not be parsed.");
    }
    aim.button->SetBadgeTextColor(aim.tab, *color);
    return Said(call, aim);
  });
}

Action GetTextColor(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(ColorValue(aim.button->GetBadgeTextColor(aim.tab)));
  });
}

Action Enable(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    aim.button->SetIsVisible(aim.tab, true);
    return Said(call, aim);
  });
}

Action Disable(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    aim.button->SetIsVisible(aim.tab, false);
    return Said(call, aim);
  });
}

Action IsEnabled(Call& call) {
  return With(call, false, [&](const Aim& aim) {
    return call.Give(base::Value(aim.button->GetIsVisible(aim.tab)));
  });
}

Action GetUserSettings(Call& call) {
  return call.Give(base::Value(base::DictValue().Set("isOnToolbar", true)));
}

Action OpenPopup(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  const int window = wish ? wish->FindInt("windowId").value_or(FocusedWindow())
                          : FocusedWindow();
  WebContents* contents = FrontTab(window);
  if (!contents) {
    return call.Fail("Could not find an active browser window.");
  }
  return Press(contents, *call.extension(), call.user_gesture(), true)
             ? call.None()
             : call.Fail("Extension does not have a popup on the active tab.");
}

bool OpenPopupPage(WebContents* contents, const GURL& url, bool clicked) {
  BrowserContext* context = contents->GetBrowserContext();
  WebContents::CreateParams params(
      context, content::SiteInstance::CreateForURL(context, url));
  params.initially_hidden = true;
  std::unique_ptr<WebContents> page = WebContents::Create(params);
  extensions::SetViewType(page.get(),
                          extensions::mojom::ViewType::kExtensionPopup);
  const EngineTab from = Tab::IdOf(contents);
  Popup::CreateForWebContents(page.get(), from);
  const EngineTab tab = Tab::Adopt(std::move(page));
  const EngineOpening how = {EngineInAddon, clicked, 0, 0, 0, 0};
  if (!Host().opened(from, tab, &how) || !Tab::Find(tab)) {
    Tab::Close(tab);
    return false;
  }
  content::NavigationController::LoadURLParams load(url);
  load.transition_type = ui::PAGE_TRANSITION_LINK;
  Tab::Find(tab)->web_contents()->GetController().LoadURLWithParams(load);
  return true;
}

std::string Written(const base::ValueView value) {
  return base::WriteJson(value).value_or(std::string());
}

size_t Copied(const std::string& text, char* out, size_t room) {
  if (out && room >= text.size()) {
    std::ranges::copy(text, UNSAFE_BUFFERS(out));
  }
  return text.size();
}

const Extension* Named(EngineText id) {
  return AddonNamed(Client::Get()->profile(false), std::string(View(id)));
}

}

EngineTab OpenerOf(WebContents* contents) {
  const Popup* popup = contents ? Popup::FromWebContents(contents) : nullptr;
  return popup ? popup->from() : 0;
}

bool Press(WebContents* contents,
           const Extension& addon,
           bool clicked,
           bool only_popup) {
  if (!IsListed(contents)) {
    return false;
  }
  BrowserContext* context = contents->GetBrowserContext();
  if (IsPaned(addon.id())) {
    StartPane(contents->GetPrimaryMainFrame());
  }
  ExtensionAction* button = ButtonOf(context, addon);
  const int tab = NumberOf(contents);
  if (!button || !button->GetIsVisible(tab)) {
    return false;
  }
  const bool popup = button->HasPopup(tab);
  if (only_popup && !popup) {
    return false;
  }
  auto* granter =
      extensions::ActiveTabPermissionGranter::FromWebContents(contents);
  if (clicked && !only_popup && granter &&
      !IsCovered(contents->GetPrimaryMainFrame())) {
    granter->GrantIfRequested(&addon, base::DoNothing());
  }
  if (popup) {
    return OpenPopupPage(contents, button->GetPopupUrl(tab), clicked);
  }
  base::ListValue args;
  args.Append(DescribeTab(contents, &addon));
  switch (button->action_type()) {
    case extensions::ActionInfo::Type::kAction:
      TellAddon(context, addon, extensions::events::ACTION_ON_CLICKED,
                "action.onClicked", std::move(args), true);
      break;
    case extensions::ActionInfo::Type::kBrowser:
      TellAddon(context, addon, extensions::events::BROWSER_ACTION_ON_CLICKED,
                "browserAction.onClicked", std::move(args), true);
      break;
    case extensions::ActionInfo::Type::kPage:
      TellAddon(context, addon, extensions::events::PAGE_ACTION_ON_CLICKED,
                "pageAction.onClicked", std::move(args), true);
      break;
  }
  return true;
}

void CountActions(BrowserContext* context,
                  const Extension& addon,
                  int tab,
                  int count,
                  bool clear) {
  ExtensionAction* button = ButtonOf(context, addon);
  if (!button) {
    return;
  }
  if (tab == ExtensionAction::kDefaultTabId) {
    button->ClearDNRActionCountForAllTabs();
  } else {
    button->SetDNRActionCount(tab, count);
    if (clear) {
      button->ClearBadgeText(tab);
    }
  }
  Host().addon(Text(addon.id()), Tab::IdOf(TabNumbered(context, tab)));
}

void ForgetButton(BrowserContext* context, int tab) {
  if (!Addons::Serves(context) || tab < 0) {
    return;
  }
  for (const scoped_refptr<const Extension>& addon :
       extensions::ExtensionRegistry::Get(context)->enabled_extensions()) {
    if (ExtensionAction* button = ButtonOf(context, *addon)) {
      button->ClearAllValuesForTab(tab);
      if (const EngineTab known = Tab::IdOf(TabNumbered(context, tab))) {
        Host().addon(Text(addon->id()), known);
      }
    }
  }
}

void AddButtonCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&SetTitle>(registry, "action.setTitle", ACTION_SETTITLE);
  AddCall<&GetTitle>(registry, "action.getTitle", ACTION_GETTITLE);
  AddCall<&SetIcon>(registry, "action.setIcon", ACTION_SETICON);
  AddCall<&SetPopup>(registry, "action.setPopup", ACTION_SETPOPUP);
  AddCall<&GetPopup>(registry, "action.getPopup", ACTION_GETPOPUP);
  AddCall<&SetBadge>(registry, "action.setBadgeText", ACTION_SETBADGETEXT);
  AddCall<&GetBadge>(registry, "action.getBadgeText", ACTION_GETBADGETEXT);
  AddCall<&SetColor>(registry, "action.setBadgeBackgroundColor",
                     ACTION_SETBADGEBACKGROUNDCOLOR);
  AddCall<&GetColor>(registry, "action.getBadgeBackgroundColor",
                     ACTION_GETBADGEBACKGROUNDCOLOR);
  AddCall<&SetTextColor>(registry, "action.setBadgeTextColor",
                         ACTION_SETBADGETEXTCOLOR);
  AddCall<&GetTextColor>(registry, "action.getBadgeTextColor",
                         ACTION_GETBADGETEXTCOLOR);
  AddCall<&Enable>(registry, "action.enable", ACTION_ENABLE);
  AddCall<&Disable>(registry, "action.disable", ACTION_DISABLE);
  AddCall<&IsEnabled>(registry, "action.isEnabled", ACTION_ISENABLED);
  AddCall<&GetUserSettings>(registry, "action.getUserSettings",
                            ACTION_GETUSERSETTINGS);
  AddCall<&Patient<&OpenPopup>>(registry, "action.openPopup", ACTION_OPENPOPUP);
  AddCall<&SetTitle>(registry, "browserAction.setTitle",
                     BROWSERACTION_SETTITLE);
  AddCall<&GetTitle>(registry, "browserAction.getTitle",
                     BROWSERACTION_GETTITLE);
  AddCall<&SetIcon>(registry, "browserAction.setIcon", BROWSERACTION_SETICON);
  AddCall<&SetPopup>(registry, "browserAction.setPopup",
                     BROWSERACTION_SETPOPUP);
  AddCall<&GetPopup>(registry, "browserAction.getPopup",
                     BROWSERACTION_GETPOPUP);
  AddCall<&SetBadge>(registry, "browserAction.setBadgeText",
                     BROWSERACTION_SETBADGETEXT);
  AddCall<&GetBadge>(registry, "browserAction.getBadgeText",
                     BROWSERACTION_GETBADGETEXT);
  AddCall<&SetColor>(registry, "browserAction.setBadgeBackgroundColor",
                     BROWSERACTION_SETBADGEBACKGROUNDCOLOR);
  AddCall<&GetColor>(registry, "browserAction.getBadgeBackgroundColor",
                     BROWSERACTION_GETBADGEBACKGROUNDCOLOR);
  AddCall<&Enable>(registry, "browserAction.enable", BROWSERACTION_ENABLE);
  AddCall<&Disable>(registry, "browserAction.disable", BROWSERACTION_DISABLE);
  AddCall<&Enable>(registry, "pageAction.show", PAGEACTION_SHOW);
  AddCall<&Disable>(registry, "pageAction.hide", PAGEACTION_HIDE);
  AddCall<&SetTitle>(registry, "pageAction.setTitle", PAGEACTION_SETTITLE);
  AddCall<&GetTitle>(registry, "pageAction.getTitle", PAGEACTION_GETTITLE);
  AddCall<&SetIcon>(registry, "pageAction.setIcon", PAGEACTION_SETICON);
  AddCall<&SetPopup>(registry, "pageAction.setPopup", PAGEACTION_SETPOPUP);
  AddCall<&GetPopup>(registry, "pageAction.getPopup", PAGEACTION_GETPOPUP);
}

}

size_t EngineAddons(char* out, size_t room) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* context = engine::Client::Get()->profile(false);
  base::ListValue list;
  if (engine::Addons::Serves(context)) {
    for (const scoped_refptr<const extensions::Extension>& addon :
         extensions::ExtensionRegistry::Get(context)->enabled_extensions()) {
      list.Append(
          base::DictValue()
              .Set("id", addon->id())
              .Set("name", addon->name())
              .Set("version", addon->VersionString())
              .Set("button", engine::ButtonOf(context, *addon) != nullptr)
              .Set("holds", engine::HeldBy(addon->id()))
              .Set("keys", engine::KeysOf(*addon))
              .Set("options",
                   extensions::OptionsPageInfo::HasOptionsPage(addon.get())));
    }
  }
  return engine::Copied(engine::Written(list), out, room);
}

size_t EngineReadAddon(EngineText id, EngineTab tab, char* out, size_t room) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const extensions::Extension* addon = engine::Named(id);
  engine::Tab* found = engine::Tab::Find(tab);
  extensions::ExtensionAction* button =
      addon ? engine::ButtonOf(engine::Client::Get()->profile(false), *addon)
            : nullptr;
  if (!button) {
    return 0;
  }
  const int number = found ? engine::NumberOf(found->web_contents())
                           : extensions::ExtensionAction::kDefaultTabId;
  return engine::Copied(
      engine::Written(
          base::DictValue()
              .Set("title", button->GetTitle(number))
              .Set("badge", button->GetDisplayBadgeText(number))
              .Set("color",
                   engine::Shade(button->GetBadgeBackgroundColor(number)))
              .Set("ink", engine::Shade(button->GetBadgeTextColor(number)))
              .Set("enabled", button->GetIsVisible(number))
              .Set("popup", button->HasPopup(number))),
      out, room);
}

void EngineAddonIcon(EngineText id,
                     EngineTab tab,
                     int32_t size,
                     void* context,
                     EngineImageDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const extensions::Extension* addon = engine::Named(id);
  engine::Tab* found = engine::Tab::Find(tab);
  extensions::ExtensionAction* button =
      addon ? engine::ButtonOf(engine::Client::Get()->profile(false), *addon)
            : nullptr;
  if (!button || size <= 0 || size > 1024) {
    done(context, {});
    return;
  }
  new engine::Picture(engine::Client::Get()->profile(false), addon, button,
                      found ? engine::NumberOf(found->web_contents())
                            : extensions::ExtensionAction::kDefaultTabId,
                      size, context, done);
}

bool EnginePressAddon(EngineText id, EngineTab tab) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const extensions::Extension* addon = engine::Named(id);
  engine::Tab* found = engine::Tab::Find(tab);
  return addon && found &&
         engine::Press(found->web_contents(), *addon, true, false);
}

EngineTab EngineOpenAddonOptions(EngineText id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const extensions::Extension* addon = engine::Named(id);
  if (!addon || !extensions::OptionsPageInfo::HasOptionsPage(addon)) {
    return 0;
  }
  return engine::OpenFor(engine::Client::Get()->profile(false),
                         extensions::OptionsPageInfo::GetOptionsPage(addon), 0,
                         {EngineInFront, true, 0, 0, 0, 0});
}
