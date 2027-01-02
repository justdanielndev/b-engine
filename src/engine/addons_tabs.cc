#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/strings/pattern.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "ui/base/page_transition_types.h"

namespace engine {
namespace {

using content::BrowserContext;
using content::WebContents;
using extensions::Extension;
using Action = Call::Action;

constexpr int kNone = -1;
constexpr int kCurrent = -2;
constexpr base::TimeDelta kPatience = base::Seconds(2);
constexpr char kNoTab[] = "No tab with id: *.";
constexpr char kNoWindow[] = "No window with id: *.";
constexpr char kRefused[] = "The browser refused.";
constexpr char kProtected[] = "This page is protected.";
constexpr char kAddress[] = "This address can't be opened: *.";

struct Window {
  int id = 0;
  bool popup = false;
  bool focused = false;
  EngineWindowState state = EngineWindowNormal;
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  std::vector<EngineTab> tabs;
  size_t pinned = 0;
  EngineTab front = 0;
};

struct Waiting {
  EngineTab tab;
  base::OnceClosure done;
};

struct Model {
  std::map<int, Window> windows;
  std::set<EngineTab> known;
  std::vector<Waiting> waiting;
  int last = kNone;
};

Model& All() {
  static base::NoDestructor<Model> model;
  return *model;
}

std::string Filled(std::string_view text, std::string_view with) {
  std::string out(text);
  out.replace(out.find('*'), 1, with);
  return out;
}

std::string Filled(std::string_view text, int with) {
  return Filled(text, base::NumberToString(with));
}

WebContents* ContentsOf(EngineTab tab) {
  Tab* found = Tab::Find(tab);
  return found ? found->web_contents() : nullptr;
}

BrowserContext* ContextOf(const std::vector<EngineTab>& tabs) {
  for (EngineTab tab : tabs) {
    if (WebContents* contents = ContentsOf(tab)) {
      return contents->GetBrowserContext();
    }
  }
  return Client::Get()->profile(false);
}

Window* WindowNamed(int id) {
  auto found = All().windows.find(id);
  return found == All().windows.end() ? nullptr : &found->second;
}

int PlaceOf(const Window& window, EngineTab tab) {
  auto found = std::ranges::find(window.tabs, tab);
  return found == window.tabs.end()
             ? kNone
             : static_cast<int>(found - window.tabs.begin());
}

const char* StateName(EngineWindowState state) {
  switch (state) {
    case EngineWindowNormal:
      return "normal";
    case EngineWindowSmall:
      return "minimized";
    case EngineWindowLarge:
      return "maximized";
    case EngineWindowFull:
      return "fullscreen";
  }
}

std::optional<EngineWindowState> StateNamed(const std::string& name) {
  for (EngineWindowState state : {EngineWindowNormal, EngineWindowSmall,
                                  EngineWindowLarge, EngineWindowFull}) {
    if (name == StateName(state)) {
      return state;
    }
  }
  return std::nullopt;
}

base::DictValue DescribeWindow(const Window& window,
                               const Extension* reader,
                               bool with_tabs) {
  auto value = base::DictValue()
                   .Set("id", window.id)
                   .Set("focused", window.focused)
                   .Set("top", window.y)
                   .Set("left", window.x)
                   .Set("width", window.width)
                   .Set("height", window.height)
                   .Set("incognito", false)
                   .Set("type", window.popup ? "popup" : "normal")
                   .Set("state", StateName(window.state))
                   .Set("alwaysOnTop", false);
  if (with_tabs) {
    base::ListValue tabs;
    for (EngineTab tab : window.tabs) {
      if (WebContents* contents = ContentsOf(tab)) {
        tabs.Append(DescribeTab(contents, reader));
      }
    }
    value.Set("tabs", std::move(tabs));
  }
  return value;
}

template <typename... Args>
base::ListValue List(Args&&... args) {
  base::ListValue list;
  (list.Append(std::forward<Args>(args)), ...);
  return list;
}

void Changed(WebContents* contents, base::DictValue changes) {
  if (!IsListed(contents) || !All().known.contains(Tab::IdOf(contents))) {
    return;
  }
  TellAddons(contents->GetBrowserContext(), extensions::events::TABS_ON_UPDATED,
             "tabs.onUpdated",
             [&](const Extension& addon) -> std::optional<base::ListValue> {
               base::DictValue seen = changes.Clone();
               if (!MayRead(contents, addon)) {
                 seen.Remove("url");
                 seen.Remove("title");
                 seen.Remove("favIconUrl");
               }
               if (seen.empty()) {
                 return std::nullopt;
               }
               return List(NumberOf(contents), std::move(seen),
                           DescribeTab(contents, &addon));
             });
}

void Tell(BrowserContext* context,
          extensions::events::HistogramValue value,
          const std::string& name,
          const base::ListValue& args) {
  TellAddons(context, value, name,
             [&](const Extension&) { return args.Clone(); });
}

void Served(EngineTab tab) {
  std::vector<base::OnceClosure> ready;
  std::erase_if(All().waiting, [&](Waiting& each) {
    if (each.tab != tab) {
      return false;
    }
    ready.push_back(std::move(each.done));
    return true;
  });
  for (base::OnceClosure& done : ready) {
    std::move(done).Run();
  }
}

void WhenPlaced(EngineTab tab, base::OnceClosure done) {
  if (WindowOf(tab) != kNone) {
    std::move(done).Run();
    return;
  }
  All().waiting.push_back({tab, std::move(done)});
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&Served, tab), kPatience);
}

void TellMoves(BrowserContext* context,
               int window,
               std::vector<EngineTab> now,
               const std::vector<EngineTab>& wanted) {
  for (size_t i = 0; i < now.size() && i < wanted.size();) {
    if (now[i] == wanted[i]) {
      ++i;
      continue;
    }
    size_t from = std::ranges::find(now, wanted[i]) - now.begin();
    size_t to = i;
    if (i + 1 < now.size() && now[i + 1] == wanted[i]) {
      from = i;
      to = std::ranges::find(wanted, now[i]) - wanted.begin();
    }
    if (from >= now.size() || to >= now.size()) {
      return;
    }
    const EngineTab tab = now[from];
    now.erase(now.begin() + from);
    now.insert(now.begin() + to, tab);
    Tell(context, extensions::events::TABS_ON_MOVED, "tabs.onMoved",
         List(NumberOf(ContentsOf(tab)),
              base::DictValue()
                  .Set("windowId", window)
                  .Set("fromIndex", static_cast<int>(from))
                  .Set("toIndex", static_cast<int>(to))));
  }
}

void TellLeft(BrowserContext* context, EngineTab tab, int window, int place) {
  Tell(context, extensions::events::TABS_ON_DETACHED, "tabs.onDetached",
       List(NumberOf(ContentsOf(tab)), base::DictValue()
                                           .Set("oldWindowId", window)
                                           .Set("oldPosition", place)));
}

void Focus(BrowserContext* context, int window) {
  Tell(context, extensions::events::WINDOWS_ON_FOCUS_CHANGED,
       "windows.onFocusChanged", List(window));
}

void Arrange(const EngineWindow& wanted) {
  Model& model = All();
  Window next;
  next.id = wanted.id;
  next.popup = wanted.popup;
  next.focused = wanted.focused;
  next.state = wanted.state;
  next.x = wanted.x;
  next.y = wanted.y;
  next.width = wanted.width;
  next.height = wanted.height;
  for (size_t i = 0; i < wanted.count; ++i) {
    const EngineTab tab = UNSAFE_BUFFERS(wanted.tabs[i]);
    if (IsListed(ContentsOf(tab)) && !std::ranges::contains(next.tabs, tab)) {
      next.pinned += i < wanted.pinned;
      next.tabs.push_back(tab);
    }
  }
  if (std::ranges::contains(next.tabs, wanted.front)) {
    next.front = wanted.front;
  }
  BrowserContext* context = ContextOf(next.tabs);
  if (wanted.id <= 0 || !Addons::Serves(context) ||
      (wanted.count && next.tabs.empty())) {
    EngineDropWindow(wanted.id);
    return;
  }
  const bool fresh = !model.windows.contains(wanted.id);
  const Window before = std::exchange(model.windows[wanted.id], next);
  const Window& window = model.windows[wanted.id];
  const int focused_before = FocusedWindow();
  std::vector<std::pair<EngineTab, std::pair<int, int>>> left;
  for (EngineTab tab : before.tabs) {
    if (!std::ranges::contains(window.tabs, tab) && ContentsOf(tab)) {
      left.push_back({tab, {window.id, PlaceOf(before, tab)}});
    }
  }
  for (EngineTab tab : window.tabs) {
    for (auto& [id, other] : model.windows) {
      const int place = id == window.id ? kNone : PlaceOf(other, tab);
      if (place != kNone) {
        left.push_back({tab, {id, place}});
        other.pinned -= place < static_cast<int>(other.pinned);
        other.tabs.erase(other.tabs.begin() + place);
        if (other.front == tab) {
          other.front = 0;
        }
      }
    }
    sessions::SessionTabHelper::FromWebContents(ContentsOf(tab))
        ->SetWindowID(SessionID::FromSerializedValue(window.id));
  }
  if (window.focused) {
    for (auto& [id, other] : model.windows) {
      other.focused = id == window.id;
    }
    model.last = window.id;
  } else if (model.last == kNone) {
    model.last = window.id;
  }
  if (fresh) {
    Tell(context, extensions::events::WINDOWS_ON_CREATED, "windows.onCreated",
         List(DescribeWindow(window, nullptr, false)));
  }
  for (const auto& [tab, from] : left) {
    TellLeft(context, tab, from.first, from.second);
  }
  std::vector<EngineTab> stayed;
  for (EngineTab tab : before.tabs) {
    if (std::ranges::contains(window.tabs, tab)) {
      stayed.push_back(tab);
    }
  }
  std::vector<EngineTab> order;
  for (EngineTab tab : window.tabs) {
    if (std::ranges::contains(stayed, tab)) {
      order.push_back(tab);
      continue;
    }
    WebContents* contents = ContentsOf(tab);
    if (model.known.insert(tab).second) {
      TellAddons(context, extensions::events::TABS_ON_CREATED, "tabs.onCreated",
                 [&](const Extension& addon) {
                   return List(DescribeTab(contents, &addon));
                 });
      if (contents->IsLoading()) {
        Changed(contents, base::DictValue().Set("status", "loading"));
      }
    } else {
      Tell(context, extensions::events::TABS_ON_ATTACHED, "tabs.onAttached",
           List(NumberOf(contents),
                base::DictValue()
                    .Set("newWindowId", window.id)
                    .Set("newPosition", PlaceOf(window, tab))));
    }
  }
  TellMoves(context, window.id, stayed, order);
  for (EngineTab tab : stayed) {
    const bool was = PlaceOf(before, tab) < static_cast<int>(before.pinned);
    const bool is = PlaceOf(window, tab) < static_cast<int>(window.pinned);
    if (was != is) {
      Changed(ContentsOf(tab), base::DictValue().Set("pinned", is));
    }
  }
  if (window.front && window.front != before.front) {
    const int tab = NumberOf(ContentsOf(window.front));
    Tell(context, extensions::events::TABS_ON_ACTIVATED, "tabs.onActivated",
         List(base::DictValue().Set("tabId", tab).Set("windowId", window.id)));
    Tell(context, extensions::events::TABS_ON_HIGHLIGHTED, "tabs.onHighlighted",
         List(base::DictValue()
                  .Set("tabIds", List(tab))
                  .Set("windowId", window.id)));
    const base::ListValue old =
        List(tab, base::DictValue().Set("windowId", window.id));
    Tell(context, extensions::events::TABS_ON_ACTIVE_CHANGED,
         "tabs.onActiveChanged", old);
    Tell(context, extensions::events::TABS_ON_SELECTION_CHANGED,
         "tabs.onSelectionChanged", old);
    Tell(context, extensions::events::TABS_ON_HIGHLIGHT_CHANGED,
         "tabs.onHighlightChanged",
         List(base::DictValue()
                  .Set("tabIds", List(tab))
                  .Set("windowId", window.id)));
  }
  if (!fresh &&
      (before.x != window.x || before.y != window.y ||
       before.width != window.width || before.height != window.height)) {
    Tell(context, extensions::events::WINDOWS_ON_BOUNDS_CHANGED,
         "windows.onBoundsChanged",
         List(DescribeWindow(window, nullptr, false)));
  }
  const int focused = FocusedWindow();
  if (focused != (before.focused ? window.id : focused_before)) {
    Focus(context, focused);
  }
  for (EngineTab tab : std::vector<EngineTab>(window.tabs)) {
    Served(tab);
  }
}

class Listed : public content::WebContentsObserver,
               public content::WebContentsUserData<Listed> {
 private:
  friend class content::WebContentsUserData<Listed>;
  explicit Listed(WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Listed>(*contents) {}

  void DidStartLoading() override {
    Changed(web_contents(), base::DictValue().Set("status", "loading"));
  }
  void DidStopLoading() override {
    Changed(web_contents(), base::DictValue().Set("status", "complete"));
  }
  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted()) {
      return;
    }
    if (!handle->IsSameDocument()) {
      ForgetButton(web_contents()->GetBrowserContext(),
                   NumberOf(web_contents()));
    }
    const std::string url = web_contents()->GetLastCommittedURL().spec();
    if (std::exchange(url_, url) != url) {
      Changed(web_contents(), base::DictValue().Set("url", url));
    }
  }
  void TitleWasSet(content::NavigationEntry* entry) override {
    const std::string title = base::UTF16ToUTF8(web_contents()->GetTitle());
    if (std::exchange(title_, title) != title) {
      Changed(web_contents(), base::DictValue().Set("title", title));
    }
  }
  void DidUpdateFaviconURL(
      content::RenderFrameHost* frame,
      const std::vector<blink::mojom::FaviconURLPtr>& candidates,
      blink::mojom::FaviconUpdateReason reason) override {
    Tab* tab = Tab::Find(Tab::IdOf(web_contents()));
    const std::string icon = tab ? tab->Read(EngineIcon) : std::string();
    if (std::exchange(icon_, icon) != icon) {
      Changed(web_contents(), base::DictValue().Set("favIconUrl", icon));
    }
  }
  void OnAudioStateChanged(bool audible) override {
    Changed(web_contents(), base::DictValue().Set("audible", audible));
  }
  void DidUpdateAudioMutingState(bool muted) override {
    Changed(web_contents(),
            base::DictValue().Set("mutedInfo",
                                  base::DictValue().Set("muted", muted)));
  }
  void WasDiscarded() override {
    Changed(web_contents(),
            base::DictValue().Set("discarded", true).Set("status", "unloaded"));
  }

  std::string url_;
  std::string title_;
  std::string icon_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Listed);

bool Wants(Call& call, EngineWant want) {
  want.addon = Text(call.extension_id());
  return Host().want(&want);
}

std::optional<GURL> Address(Call& call, const std::string& text) {
  GURL url(text);
  if (!url.is_valid() || !url.has_scheme()) {
    url = call.extension()->ResolveExtensionURL(text);
  }
  const bool own = url.SchemeIs(extensions::kExtensionScheme) &&
                   url.host() == call.extension_id();
  return url.is_valid() &&
                 (own || url.SchemeIsHTTPOrHTTPS() || url.IsAboutBlank())
             ? std::optional<GURL>(url)
             : std::nullopt;
}

void Travel(WebContents* contents, const GURL& url) {
  content::NavigationController::LoadURLParams params(url);
  params.transition_type = ui::PAGE_TRANSITION_LINK;
  contents->GetController().LoadURLWithParams(params);
}

WebContents* Target(Call& call, std::optional<int> id) {
  return id ? TabNumbered(call.browser_context(), *id)
            : FrontTab(WindowFor(call));
}

std::string Missing(std::optional<int> id) {
  return id ? Filled(kNoTab, *id) : "No active tab.";
}

std::optional<int> WindowGiven(Call& call, std::optional<int> id) {
  if (!id || *id == kCurrent) {
    const int current = WindowFor(call);
    return current == kNone ? std::nullopt : std::optional<int>(current);
  }
  return WindowNamed(*id) ? id : std::nullopt;
}

std::vector<int> Numbers(const base::Value* value) {
  std::vector<int> list;
  if (value && value->is_int()) {
    list.push_back(value->GetInt());
  } else if (value && value->is_list()) {
    for (const base::Value& each : value->GetList()) {
      if (each.is_int()) {
        list.push_back(each.GetInt());
      }
    }
  }
  return list;
}

Action TabsGet(Call& call) {
  WebContents* contents =
      TabNumbered(call.browser_context(), call.Number(0).value_or(kNone));
  return contents
             ? call.Give(base::Value(DescribeTab(contents, call.extension())))
             : call.Fail(Filled(kNoTab, call.Number(0).value_or(kNone)));
}

Action TabsGetCurrent(Call& call) {
  WebContents* contents = call.GetSenderWebContents();
  return IsListed(contents)
             ? call.Give(base::Value(DescribeTab(contents, call.extension())))
             : call.None();
}

Action TabsQuery(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  if (!wish) {
    return call.Bad();
  }
  extensions::URLPatternSet addresses;
  if (const base::Value* url = wish->Find("url")) {
    base::ListValue list;
    if (url->is_list()) {
      list = url->GetList().Clone();
    } else {
      list.Append(url->Clone());
    }
    std::string problem;
    if (!addresses.Populate(list, URLPattern::SCHEME_ALL, true, &problem)) {
      return call.Fail(problem);
    }
  }
  const auto same = [&](const base::DictValue& tab, const char* name) {
    const std::optional<bool> wanted = wish->FindBool(name);
    return !wanted || tab.FindBool(name) == wanted;
  };
  const std::string* title = wish->FindString("title");
  const std::string* status = wish->FindString("status");
  const std::string* type = wish->FindString("windowType");
  std::optional<int> id = wish->FindInt("windowId");
  if (id == kCurrent) {
    id = WindowFor(call);
  }
  base::ListValue found;
  for (const auto& [number, window] : All().windows) {
    const std::optional<bool> current = wish->FindBool("currentWindow");
    const std::optional<bool> last = wish->FindBool("lastFocusedWindow");
    if ((id && *id != number) ||
        (current && *current != (number == WindowFor(call))) ||
        (last && *last != (number == LastWindow())) ||
        (type && *type != (window.popup ? "popup" : "normal"))) {
      continue;
    }
    for (EngineTab each : window.tabs) {
      WebContents* contents = ContentsOf(each);
      if (!contents) {
        continue;
      }
      base::DictValue tab = DescribeTab(contents, call.extension());
      const std::string* name = tab.FindString("title");
      const std::string* url = tab.FindString("url");
      const std::optional<int> index = wish->FindInt("index");
      const std::optional<int> group = wish->FindInt("groupId");
      const std::optional<bool> muted = wish->FindBool("muted");
      if (!same(tab, "active") || !same(tab, "pinned") ||
          !same(tab, "audible") || !same(tab, "highlighted") ||
          !same(tab, "discarded") || !same(tab, "autoDiscardable") ||
          !same(tab, "frozen") || (index && index != tab.FindInt("index")) ||
          (group && *group != kNone) ||
          (muted && *muted != contents->IsAudioMuted()) ||
          (status && *status != *tab.FindString("status")) ||
          (title && (!name || !base::MatchPattern(*name, *title))) ||
          (!addresses.is_empty() &&
           (!url || !addresses.MatchesURL(GURL(*url))))) {
        continue;
      }
      found.Append(std::move(tab));
    }
  }
  return call.Give(base::Value(std::move(found)));
}

void GiveTab(scoped_refptr<Call> call, EngineTab tab) {
  if (WebContents* contents = ContentsOf(tab)) {
    call->Finish(base::Value(DescribeTab(contents, call->extension())));
  } else {
    call->Lose(kRefused);
  }
}

Action TabsCreate(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  if (!wish) {
    return call.Bad();
  }
  const std::string* text = wish->FindString("url");
  const std::optional<GURL> url =
      text ? Address(call, *text) : GURL(url::kAboutBlankURL);
  if (!url) {
    return call.Fail(Filled(kAddress, *text));
  }
  const std::optional<int> window = wish->FindInt("windowId");
  const std::optional<int> given = WindowGiven(call, window);
  if (window && !given) {
    return call.Fail(Filled(kNoWindow, *window));
  }
  const bool front = wish->FindBool("active").value_or(
      wish->FindBool("selected").value_or(true));
  const EngineOpening how = {
      front ? EngineInFront : EngineBehind, call.user_gesture(), 0, 0, 0, 0};
  WebContents* from = TabNumbered(call.browser_context(),
                                  wish->FindInt("openerTabId").value_or(kNone));
  const EngineTab tab =
      OpenFor(call.browser_context(), *url, Tab::IdOf(from), how);
  if (!tab) {
    return call.Fail(kRefused);
  }
  const std::optional<int> index = wish->FindInt("index");
  if (index || (window && WindowOf(tab) != *given)) {
    Wants(call, {.what = EngineWantMove,
                 .tab = tab,
                 .window = given.value_or(0),
                 .index = index.value_or(kNone)});
  }
  if (wish->FindBool("pinned").value_or(false)) {
    Wants(call, {.what = EngineWantPin, .tab = tab});
  }
  WhenPlaced(tab, base::BindOnce(&GiveTab, base::WrapRefCounted(&call), tab));
  return call.Later();
}

Action TabsDuplicate(Call& call) {
  WebContents* contents = Target(call, call.Number(0));
  if (!contents) {
    return call.Fail(Missing(call.Number(0)));
  }
  if (contents->GetPictureInPictureOptions()) {
    return call.Fail(kRefused);
  }
  const EngineTab tab = Tab::Adopt(contents->Clone());
  const EngineOpening how = {EngineInFront, call.user_gesture(), 0, 0, 0, 0};
  if (!Host().opened(Tab::IdOf(contents), tab, &how) || !Tab::Find(tab)) {
    Tab::Close(tab);
    return call.Fail(kRefused);
  }
  WhenPlaced(tab, base::BindOnce(&GiveTab, base::WrapRefCounted(&call), tab));
  return call.Later();
}

Action TabsUpdate(Call& call) {
  const base::DictValue* wish = call.Dict(1);
  if (!wish) {
    return call.Bad();
  }
  WebContents* contents = Target(call, call.Number(0));
  if (!contents) {
    return call.Fail(Missing(call.Number(0)));
  }
  const EngineTab tab = Tab::IdOf(contents);
  if (const std::string* text = wish->FindString("url")) {
    const std::optional<GURL> url = Address(call, *text);
    if (!url) {
      return call.Fail(Filled(kAddress, *text));
    }
    if (IsCovered(contents->GetPrimaryMainFrame())) {
      return call.Fail(kProtected);
    }
    Travel(contents, *url);
  }
  if (const std::optional<bool> muted = wish->FindBool("muted")) {
    contents->SetAudioMuted(*muted);
  }
  bool done = true;
  if (wish->FindBool("active").value_or(false) ||
      wish->FindBool("selected").value_or(false) ||
      wish->FindBool("highlighted").value_or(false)) {
    done &= Wants(call, {.what = EngineWantFront, .tab = tab});
  }
  if (const std::optional<bool> pinned = wish->FindBool("pinned")) {
    done &= Wants(
        call, {.what = *pinned ? EngineWantPin : EngineWantUnpin, .tab = tab});
  }
  if (!done) {
    return call.Fail(kRefused);
  }
  contents = ContentsOf(tab);
  return contents
             ? call.Give(base::Value(DescribeTab(contents, call.extension())))
             : call.None();
}

Action TabsMove(Call& call) {
  const base::DictValue* wish = call.Dict(1);
  const base::Value* which = call.Any(0);
  if (!wish || !which || !wish->FindInt("index")) {
    return call.Bad();
  }
  const std::optional<int> window = wish->FindInt("windowId");
  const std::optional<int> given = WindowGiven(call, window);
  if (window && !given) {
    return call.Fail(Filled(kNoWindow, *window));
  }
  int index = *wish->FindInt("index");
  base::ListValue moved;
  for (int id : Numbers(which)) {
    WebContents* contents = TabNumbered(call.browser_context(), id);
    if (!contents) {
      return call.Fail(Filled(kNoTab, id));
    }
    const EngineTab tab = Tab::IdOf(contents);
    if (!Wants(call, {.what = EngineWantMove,
                      .tab = tab,
                      .window = window ? *given : WindowOf(tab),
                      .index = index})) {
      return call.Fail(kRefused);
    }
    index += index != kNone;
    if ((contents = ContentsOf(tab))) {
      moved.Append(DescribeTab(contents, call.extension()));
    }
  }
  if (which->is_int() && moved.size() == 1) {
    return call.Give(std::move(moved[0]));
  }
  return call.Give(base::Value(std::move(moved)));
}

Action TabsReload(Call& call) {
  WebContents* contents = Target(call, call.Number(0));
  if (!contents) {
    return call.Fail(Missing(call.Number(0)));
  }
  if (IsCovered(contents->GetPrimaryMainFrame())) {
    return call.Fail(kProtected);
  }
  const base::DictValue* wish = call.Dict(1);
  contents->GetController().Reload(
      wish && wish->FindBool("bypassCache").value_or(false)
          ? content::ReloadType::BYPASSING_CACHE
          : content::ReloadType::NORMAL,
      true);
  return call.None();
}

Action TabsRemove(Call& call) {
  const std::vector<int> ids = Numbers(call.Any(0));
  for (int id : ids) {
    if (!TabNumbered(call.browser_context(), id)) {
      return call.Fail(Filled(kNoTab, id));
    }
  }
  for (int id : ids) {
    if (Tab* tab =
            Tab::Find(Tab::IdOf(TabNumbered(call.browser_context(), id)))) {
      tab->Do(EngineLeave);
    }
  }
  return call.None();
}

Action TabsHighlight(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  if (!wish) {
    return call.Bad();
  }
  const std::optional<int> given = WindowGiven(call, wish->FindInt("windowId"));
  const std::vector<int> list = Numbers(wish->Find("tabs"));
  const Window* window = given ? WindowNamed(*given) : nullptr;
  if (!window || list.empty() || list[0] < 0 ||
      static_cast<size_t>(list[0]) >= window->tabs.size()) {
    return call.Fail("No tab at this place.");
  }
  if (!Wants(call, {.what = EngineWantFront, .tab = window->tabs[list[0]]})) {
    return call.Fail(kRefused);
  }
  window = WindowNamed(*given);
  return window ? call.Give(base::Value(
                      DescribeWindow(*window, call.extension(), true)))
                : call.None();
}

Action Act(Call& call, EngineAction action) {
  WebContents* contents = Target(call, call.Number(0));
  if (!contents) {
    return call.Fail(Missing(call.Number(0)));
  }
  if (IsCovered(contents->GetPrimaryMainFrame())) {
    return call.Fail(kProtected);
  }
  if ((action == EngineBack && !contents->GetController().CanGoBack()) ||
      (action == EngineForward && !contents->GetController().CanGoForward())) {
    return call.Fail("Cannot find a next page in history.");
  }
  Tab::Find(Tab::IdOf(contents))->Do(action);
  return call.None();
}

Action TabsGoBack(Call& call) {
  return Act(call, EngineBack);
}

Action TabsGoForward(Call& call) {
  return Act(call, EngineForward);
}

Action TabsDiscard(Call& call) {
  WebContents* contents =
      TabNumbered(call.browser_context(), call.Number(0).value_or(kNone));
  if (!contents) {
    return call.Fail(Missing(call.Number(0)));
  }
  Tab* tab = Tab::Find(Tab::IdOf(contents));
  tab->Do(EngineUnload);
  return call.Give(base::Value(DescribeTab(contents, call.extension())));
}

bool WithTabs(Call& call, size_t at) {
  const base::DictValue* wish = call.Dict(at);
  return wish && wish->FindBool("populate").value_or(false);
}

bool Kind(Call& call, size_t at, const Window& window) {
  const base::DictValue* wish = call.Dict(at);
  const base::ListValue* kinds = wish ? wish->FindList("windowTypes") : nullptr;
  return !kinds || kinds->contains(window.popup ? "popup" : "normal");
}

Action GiveWindow(Call& call, std::optional<int> id, size_t at) {
  const Window* window = id ? WindowNamed(*id) : nullptr;
  return window && Kind(call, at, *window)
             ? call.Give(base::Value(DescribeWindow(*window, call.extension(),
                                                    WithTabs(call, at))))
             : call.Fail(id ? Filled(kNoWindow, *id) : "No current window");
}

Action WindowsGet(Call& call) {
  const std::optional<int> id = WindowGiven(call, call.Number(0));
  return id ? GiveWindow(call, id, 1)
            : call.Fail(Filled(kNoWindow, call.Number(0).value_or(kNone)));
}

Action WindowsGetCurrent(Call& call) {
  return GiveWindow(call, WindowGiven(call, std::nullopt), 0);
}

Action WindowsGetLastFocused(Call& call) {
  const int last = LastWindow();
  return GiveWindow(call, last == kNone ? std::nullopt : std::optional(last),
                    0);
}

Action WindowsGetAll(Call& call) {
  base::ListValue list;
  for (const auto& [id, window] : All().windows) {
    if (Kind(call, 0, window)) {
      list.Append(DescribeWindow(window, call.extension(), WithTabs(call, 0)));
    }
  }
  return call.Give(base::Value(std::move(list)));
}

void FillOther(scoped_refptr<Call> call,
               EngineTab first,
               std::vector<GURL> others) {
  const int window = WindowOf(first);
  for (const GURL& url : others) {
    const EngineOpening how = {EngineBehind, call->user_gesture(), 0, 0, 0, 0};
    const EngineTab tab =
        window == kNone ? 0 : OpenFor(call->browser_context(), url, first, how);
    if (tab && WindowOf(tab) != window) {
      Wants(*call, {.what = EngineWantMove,
                    .tab = tab,
                    .window = window,
                    .index = kNone});
    }
  }
  if (const Window* found = WindowNamed(window)) {
    call->Finish(base::Value(DescribeWindow(*found, call->extension(), true)));
  } else {
    call->Lose(kRefused);
  }
}

Action WindowsCreate(Call& call) {
  const base::DictValue none;
  const base::DictValue* wish = call.Dict(0) ? call.Dict(0) : &none;
  if (wish->FindBool("incognito").value_or(false)) {
    return call.Fail("Private windows are not available.");
  }
  std::vector<GURL> list;
  const base::Value* given = wish->Find("url");
  const auto add = [&](const base::Value& each) {
    const std::optional<GURL> url =
        each.is_string() ? Address(call, each.GetString()) : std::nullopt;
    if (url) {
      list.push_back(*url);
    }
    return url.has_value();
  };
  if (given && given->is_list()) {
    for (const base::Value& each : given->GetList()) {
      if (!add(each)) {
        return call.Fail("An address can't be opened.");
      }
    }
  } else if (given && !given->is_none() && !add(*given)) {
    return call.Fail("The address can't be opened.");
  }
  EngineTab first = 0;
  if (const std::optional<int> id = wish->FindInt("tabId")) {
    WebContents* contents = TabNumbered(call.browser_context(), *id);
    if (!contents) {
      return call.Fail(Filled(kNoTab, *id));
    }
    first = Tab::IdOf(contents);
    const int before = WindowOf(first);
    if (!Wants(call, {.what = EngineWantMove, .tab = first}) ||
        WindowOf(first) == before) {
      return call.Fail(kRefused);
    }
  } else {
    if (list.empty()) {
      list.emplace_back(url::kAboutBlankURL);
    }
    const std::string* type = wish->FindString("type");
    const EngineOpening how = {
        type && *type != "normal" ? EngineInPopup : EngineInWindow,
        call.user_gesture(),
        wish->FindInt("left").value_or(0),
        wish->FindInt("top").value_or(0),
        wish->FindInt("width").value_or(0),
        wish->FindInt("height").value_or(0)};
    first = OpenFor(call.browser_context(), list[0], 0, how);
    if (!first) {
      return call.Fail(kRefused);
    }
    list.erase(list.begin());
  }
  WhenPlaced(first, base::BindOnce(&FillOther, base::WrapRefCounted(&call),
                                   first, std::move(list)));
  return call.Later();
}

Action WindowsUpdate(Call& call) {
  const base::DictValue* wish = call.Dict(1);
  if (!wish) {
    return call.Bad();
  }
  const std::optional<int> id = WindowGiven(call, call.Number(0));
  if (!id) {
    return call.Fail(Filled(kNoWindow, call.Number(0).value_or(kNone)));
  }
  const Window& now = *WindowNamed(*id);
  EngineWant want = {.what = EngineWantWindow,
                     .window = *id,
                     .focused = now.focused,
                     .state = now.state,
                     .x = wish->FindInt("left").value_or(now.x),
                     .y = wish->FindInt("top").value_or(now.y),
                     .width = wish->FindInt("width").value_or(now.width),
                     .height = wish->FindInt("height").value_or(now.height)};
  if (const std::optional<bool> focused = wish->FindBool("focused")) {
    want.focused = *focused;
    want.set |= EngineSetsFocus;
  }
  if (const std::string* state = wish->FindString("state")) {
    if (const std::optional<EngineWindowState> named = StateNamed(*state)) {
      want.state = *named;
      want.set |= EngineSetsState;
    }
  }
  if (wish->contains("left") || wish->contains("top")) {
    want.set |= EngineSetsPlace;
  }
  if (wish->contains("width") || wish->contains("height")) {
    want.set |= EngineSetsSize;
  }
  if (want.set && !Wants(call, want)) {
    return call.Fail(kRefused);
  }
  return GiveWindow(call, id, 2);
}

Action WindowsRemove(Call& call) {
  const std::optional<int> id = WindowGiven(call, call.Number(0));
  if (!id) {
    return call.Fail(Filled(kNoWindow, call.Number(0).value_or(kNone)));
  }
  return Wants(call, {.what = EngineWantClose, .window = *id})
             ? call.None()
             : call.Fail(kRefused);
}

Action No(Call& call) {
  return call.Give(base::Value(false));
}

}

void TellAddon(BrowserContext* context,
               const Extension& addon,
               extensions::events::HistogramValue value,
               const std::string& name,
               base::ListValue args,
               bool clicked,
               const GURL& url) {
  auto event = std::make_unique<extensions::Event>(
      value, name, base::MakeRefCounted<extensions::EventArgs>(std::move(args)),
      context);
  if (clicked) {
    event->user_gesture = extensions::EventRouter::UserGestureState::kEnabled;
  }
  if (!url.is_empty()) {
    event->filter_info = extensions::mojom::EventFilteringInfo::New();
    event->filter_info->url = url;
  }
  extensions::EventRouter::Get(context)->DispatchEventToExtension(
      addon.id(), std::move(event));
}

void TellAddons(BrowserContext* context,
                extensions::events::HistogramValue value,
                const std::string& name,
                ArgsFor args,
                const GURL& url) {
  if (!Addons::Serves(context)) {
    return;
  }
  const extensions::ExtensionSet& addons =
      extensions::ExtensionRegistry::Get(context)->enabled_extensions();
  for (const scoped_refptr<const Extension>& addon : addons) {
    if (extensions::EventRouter::Get(context)->ExtensionHasEventListener(
            addon->id(), name)) {
      if (std::optional<base::ListValue> list = args(*addon)) {
        TellAddon(context, *addon, value, name, std::move(*list), false, url);
      }
    }
  }
}

const Extension* AddonNamed(BrowserContext* context,
                            const extensions::ExtensionId& id) {
  return Addons::Serves(context) ? extensions::ExtensionRegistry::Get(context)
                                       ->enabled_extensions()
                                       .GetByID(id)
                                 : nullptr;
}

bool IsListed(WebContents* contents) {
  return contents && Listed::FromWebContents(contents);
}

int NumberOf(WebContents* contents) {
  return IsListed(contents)
             ? sessions::SessionTabHelper::IdForTab(contents).id()
             : kNone;
}

WebContents* TabNumbered(BrowserContext* context, int id) {
  WebContents* found = nullptr;
  if (id != kNone) {
    Tab::ForEach(base::BindRepeating(
        [](BrowserContext* context, int id, WebContents** found,
           WebContents* contents) {
          if (contents->GetBrowserContext() == context &&
              NumberOf(contents) == id) {
            *found = contents;
          }
        },
        context, id, &found));
  }
  return found;
}

bool MayRead(WebContents* contents, const Extension& addon) {
  if (IsCovered(contents->GetPrimaryMainFrame())) {
    return false;
  }
  const extensions::PermissionsData* allowed = addon.permissions_data();
  return allowed->HasAPIPermissionForTab(
             NumberOf(contents), extensions::mojom::APIPermissionID::kTab) ||
         allowed->HasHostPermission(contents->GetLastCommittedURL()) ||
         addon.origin().IsSameOriginWith(contents->GetLastCommittedURL());
}

base::DictValue DescribeTab(WebContents* contents, const Extension* reader) {
  const EngineTab tab = Tab::IdOf(contents);
  const Window* window = WindowNamed(WindowOf(tab));
  const int place = window ? PlaceOf(*window, tab) : kNone;
  const bool front = window && window->front == tab;
  const gfx::Size size = contents->GetSize();
  auto value =
      base::DictValue()
          .Set("id", NumberOf(contents))
          .Set("index", place)
          .Set("windowId", window ? window->id : kNone)
          .Set("groupId", kNone)
          .Set("active", front)
          .Set("highlighted", front)
          .Set("selected", front)
          .Set("pinned", window && place < static_cast<int>(window->pinned))
          .Set("audible", contents->IsCurrentlyAudible())
          .Set("discarded", contents->WasDiscarded())
          .Set("frozen", false)
          .Set("autoDiscardable", true)
          .Set("mutedInfo",
               base::DictValue().Set("muted", contents->IsAudioMuted()))
          .Set("incognito", false)
          .Set("width", size.width())
          .Set("height", size.height())
          .Set("lastAccessed",
               contents->GetLastActiveTime().InMillisecondsFSinceUnixEpoch())
          .Set("status", contents->WasDiscarded() ? "unloaded"
                         : contents->IsLoading()  ? "loading"
                                                  : "complete");
  if (reader && MayRead(contents, *reader)) {
    value.Set("url", contents->GetLastCommittedURL().spec());
    value.Set("title", contents->GetTitle());
    if (content::NavigationEntry* next =
            contents->GetController().GetPendingEntry();
        next &&
        (reader->permissions_data()->HasAPIPermissionForTab(
             NumberOf(contents), extensions::mojom::APIPermissionID::kTab) ||
         reader->permissions_data()->HasHostPermission(
             next->GetVirtualURL()))) {
      value.Set("pendingUrl", next->GetVirtualURL().spec());
    }
    if (Tab* found = Tab::Find(tab)) {
      const std::string icon = found->Read(EngineIcon);
      if (!icon.empty()) {
        value.Set("favIconUrl", icon);
      }
    }
  }
  return value;
}

int WindowOf(EngineTab tab) {
  for (const auto& [id, window] : All().windows) {
    if (PlaceOf(window, tab) != kNone) {
      return id;
    }
  }
  return kNone;
}

WebContents* FrontTab(int id) {
  const Window* window = WindowNamed(id);
  return window ? ContentsOf(window->front) : nullptr;
}

int FocusedWindow() {
  for (const auto& [id, window] : All().windows) {
    if (window.focused) {
      return id;
    }
  }
  return kNone;
}

int LastWindow() {
  return All().last;
}

int WindowFor(Call& call) {
  return WindowForSender(call.GetSenderWebContents());
}

std::vector<EngineTab> TabsIn(int id) {
  const Window* window = WindowNamed(id);
  return window ? window->tabs : std::vector<EngineTab>();
}

int WindowForSender(WebContents* sender) {
  const EngineTab from =
      IsListed(sender) ? Tab::IdOf(sender) : OpenerOf(sender);
  const int own = from ? WindowOf(from) : kNone;
  return own == kNone ? LastWindow() : own;
}

void WatchTab(WebContents* contents) {
  Listed::CreateForWebContents(contents);
  WatchPaths(contents);
}

void UnwatchTab(WebContents* contents) {
  UnwatchPaths(contents);
  contents->RemoveUserData(Listed::UserDataKey());
}

void Addons::Closed(WebContents* contents, EngineTab tab) {
  if (!IsListed(contents)) {
    return;
  }
  const int number = NumberOf(contents);
  All().known.erase(tab);
  Served(tab);
  const int id = WindowOf(tab);
  if (id == kNone) {
    return;
  }
  Window& window = *WindowNamed(id);
  const int place = PlaceOf(window, tab);
  window.pinned -= place < static_cast<int>(window.pinned);
  window.tabs.erase(window.tabs.begin() + place);
  if (window.front == tab) {
    window.front = 0;
  }
  ForgetButton(contents->GetBrowserContext(), number);
  Tell(contents->GetBrowserContext(), extensions::events::TABS_ON_REMOVED,
       "tabs.onRemoved",
       List(number, base::DictValue()
                        .Set("windowId", id)
                        .Set("isWindowClosing", window.tabs.empty())));
}

EngineTab OpenFor(BrowserContext* context,
                  const GURL& url,
                  EngineTab from,
                  const EngineOpening& how) {
  const EngineTab tab = Tab::Open(context);
  if (!Host().opened(from, tab, &how) || !Tab::Find(tab)) {
    Tab::Close(tab);
    return 0;
  }
  Travel(ContentsOf(tab), url);
  return tab;
}

void AddTabCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&TabsGet>(registry, "tabs.get", TABS_GET);
  AddCall<&TabsGetCurrent>(registry, "tabs.getCurrent", TABS_GETCURRENT);
  AddCall<&TabsQuery>(registry, "tabs.query", TABS_QUERY);
  AddCall<&Patient<&TabsCreate>>(registry, "tabs.create", TABS_CREATE);
  AddCall<&TabsDuplicate>(registry, "tabs.duplicate", TABS_DUPLICATE);
  AddCall<&TabsUpdate>(registry, "tabs.update", TABS_UPDATE);
  AddCall<&TabsMove>(registry, "tabs.move", TABS_MOVE);
  AddCall<&TabsReload>(registry, "tabs.reload", TABS_RELOAD);
  AddCall<&TabsRemove>(registry, "tabs.remove", TABS_REMOVE);
  AddCall<&TabsHighlight>(registry, "tabs.highlight", TABS_HIGHLIGHT);
  AddCall<&TabsDiscard>(registry, "tabs.discard", TABS_DISCARD);
  AddCall<&TabsGoBack>(registry, "tabs.goBack", TABS_GOBACK);
  AddCall<&TabsGoForward>(registry, "tabs.goForward", TABS_GOFORWARD);
  AddCall<&WindowsGet>(registry, "windows.get", WINDOWS_GET);
  AddCall<&WindowsGetCurrent>(registry, "windows.getCurrent",
                              WINDOWS_GETCURRENT);
  AddCall<&WindowsGetLastFocused>(registry, "windows.getLastFocused",
                                  WINDOWS_GETLASTFOCUSED);
  AddCall<&WindowsGetAll>(registry, "windows.getAll", WINDOWS_GETALL);
  AddCall<&Patient<&WindowsCreate>>(registry, "windows.create", WINDOWS_CREATE);
  AddCall<&WindowsUpdate>(registry, "windows.update", WINDOWS_UPDATE);
  AddCall<&WindowsRemove>(registry, "windows.remove", WINDOWS_REMOVE);
  AddCall<&No>(registry, "extension.isAllowedIncognitoAccess",
               EXTENSION_ISALLOWEDINCOGNITOACCESS);
  AddCall<&No>(registry, "extension.isAllowedFileSchemeAccess",
               EXTENSION_ISALLOWEDFILESCHEMEACCESS);
}

}

void EngineArrange(const EngineWindow* window) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (window) {
    engine::Arrange(*window);
  }
}

void EngineDropWindow(int32_t id) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto& model = engine::All();
  auto node = model.windows.extract(id);
  if (node.empty()) {
    return;
  }
  content::BrowserContext* context = engine::ContextOf(node.mapped().tabs);
  if (model.last == id) {
    model.last =
        model.windows.empty() ? engine::kNone : model.windows.rbegin()->first;
  }
  for (EngineTab tab : node.mapped().tabs) {
    model.known.erase(tab);
    if (content::WebContents* contents = engine::ContentsOf(tab)) {
      engine::Tell(context, extensions::events::TABS_ON_REMOVED,
                   "tabs.onRemoved",
                   engine::List(engine::NumberOf(contents),
                                base::DictValue()
                                    .Set("windowId", id)
                                    .Set("isWindowClosing", true)));
    }
  }
  engine::Tell(context, extensions::events::WINDOWS_ON_REMOVED,
               "windows.onRemoved", engine::List(id));
  if (node.mapped().focused) {
    engine::Focus(context, engine::kNone);
  }
}
