#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/flat_set.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/permissions/active_tab_permission_granter.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "third_party/blink/public/mojom/context_menu/context_menu.mojom.h"

namespace engine {
namespace {

using content::BrowserContext;
using content::WebContents;
using extensions::Extension;
using extensions::ExtensionId;
using Action = Call::Action;

constexpr char kKept[] = "engine_menus";
constexpr size_t kMostItems = 1000;
constexpr size_t kLongestSelection = 50;

std::map<ExtensionId, base::ListValue>& Menus() {
  static base::NoDestructor<std::map<ExtensionId, base::ListValue>> menus;
  return *menus;
}

class Asked : public content::WebContentsUserData<Asked> {
 public:
  void Keep(content::RenderFrameHost* frame,
            const content::ContextMenuParams& params) {
    frame_ = frame->GetWeakDocumentPtr();
    params_ = params;
  }

  content::RenderFrameHost* frame() const {
    return frame_.AsRenderFrameHostIfValid();
  }
  const content::ContextMenuParams& params() const { return params_; }

 private:
  friend class content::WebContentsUserData<Asked>;
  explicit Asked(WebContents* contents)
      : content::WebContentsUserData<Asked>(*contents) {}

  content::WeakDocumentPtr frame_;
  content::ContextMenuParams params_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Asked);

bool AreWords(const base::ListValue* list) {
  return !list || std::ranges::all_of(*list, &base::Value::is_string);
}

bool IsItem(const base::Value& each) {
  const base::DictValue* item = each.GetIfDict();
  return item && item->Find("id") && item->FindString("title") &&
         item->FindString("type") && item->FindList("contexts") &&
         AreWords(item->FindList("contexts")) &&
         AreWords(item->FindList("documentUrlPatterns")) &&
         AreWords(item->FindList("targetUrlPatterns"));
}

base::DictValue* ItemNamed(base::ListValue& items, const base::Value& id) {
  for (base::Value& each : items) {
    if (*each.GetDict().Find("id") == id) {
      return &each.GetDict();
    }
  }
  return nullptr;
}

std::string Shown(const base::Value& id) {
  return id.is_string() ? id.GetString()
                        : base::WriteJson(id).value_or(std::string());
}

void Keep(BrowserContext* context, const Extension& addon) {
  if (extensions::BackgroundInfo::HasLazyContext(&addon)) {
    extensions::ExtensionPrefs::Get(context)->UpdateExtensionPref(
        addon.id(), kKept, base::Value(Menus()[addon.id()].Clone()));
  }
}

bool IsRadio(const base::DictValue& item) {
  return *item.FindString("type") == "radio";
}

std::vector<base::DictValue*> RadioGroup(base::ListValue& items,
                                         const base::DictValue& member) {
  std::vector<base::DictValue*> group;
  bool found = false;
  for (base::Value& each : items) {
    base::DictValue& item = each.GetDict();
    const base::Value* parent = item.Find("parentId");
    const base::Value* wanted = member.Find("parentId");
    if ((parent == nullptr) != (wanted == nullptr) ||
        (parent && *parent != *wanted)) {
      continue;
    }
    if (!IsRadio(item)) {
      if (found) {
        break;
      }
      group.clear();
      continue;
    }
    group.push_back(&item);
    found |= &item == &member;
  }
  return found ? group : std::vector<base::DictValue*>();
}

void Settle(base::ListValue& items, base::DictValue& item) {
  if (!IsRadio(item)) {
    return;
  }
  const std::vector<base::DictValue*> group = RadioGroup(items, item);
  const bool on = item.FindBool("checked").value_or(false);
  bool any = false;
  for (base::DictValue* each : group) {
    if (on && each != &item) {
      each->Set("checked", false);
    }
    any |= each->FindBool("checked").value_or(false);
  }
  if (!any && !group.empty()) {
    group.front()->Set("checked", true);
  }
}

std::string Fill(const base::DictValue& wish,
                 base::DictValue& item,
                 base::ListValue& items) {
  for (const char* name : {"checked", "enabled", "visible"}) {
    if (const std::optional<bool> on = wish.FindBool(name)) {
      item.Set(name, *on);
    }
  }
  for (const char* name : {"title", "type"}) {
    if (const std::string* text = wish.FindString(name)) {
      item.Set(name, *text);
    }
  }
  if (const base::ListValue* contexts = wish.FindList("contexts")) {
    item.Set("contexts", contexts->Clone());
  }
  for (const char* name : {"documentUrlPatterns", "targetUrlPatterns"}) {
    if (const base::ListValue* patterns = wish.FindList(name)) {
      extensions::URLPatternSet set;
      std::string problem;
      if (!set.Populate(*patterns, URLPattern::SCHEME_ALL, true, &problem)) {
        return problem;
      }
      item.Set(name, patterns->Clone());
    }
  }
  if (const base::Value* parent = wish.Find("parentId");
      parent && !parent->is_none()) {
    const base::DictValue* found = ItemNamed(items, *parent);
    for (int depth = 0; found && depth < static_cast<int>(kMostItems);
         ++depth) {
      if (item.Find("id") && *found->Find("id") == *item.Find("id")) {
        return "Cannot set an item as its own parent.";
      }
      const base::Value* next = found->Find("parentId");
      found = next ? ItemNamed(items, *next) : nullptr;
    }
    if (!ItemNamed(items, *parent)) {
      return "Cannot find menu item with id " + Shown(*parent);
    }
    item.Set("parentId", parent->Clone());
  }
  if (*item.FindString("type") != "separator" &&
      item.FindString("title")->empty()) {
    return "All menu items except for separators must have a title";
  }
  return std::string();
}

Action Create(Call& call) {
  const base::DictValue* wish = call.Dict(0);
  if (!wish) {
    return call.Bad();
  }
  base::ListValue& items = Menus()[call.extension_id()];
  const base::Value* given = wish->Find("id");
  const base::Value* made = wish->Find("generatedId");
  const base::Value* id = given && !given->is_none() ? given : made;
  if (!id || (!id->is_string() && !id->is_int())) {
    return call.Bad();
  }
  if (!given && extensions::BackgroundInfo::HasLazyContext(call.extension())) {
    return call.Fail(
        "Extensions using event pages or Service Workers must pass an id "
        "parameter to chrome.contextMenus.create");
  }
  if (ItemNamed(items, *id)) {
    return call.Fail("Cannot create item with duplicate id " + Shown(*id));
  }
  if (items.size() >= kMostItems) {
    return call.Fail("Too many menu items.");
  }
  base::ListValue page;
  page.Append("page");
  auto item = base::DictValue()
                  .Set("id", id->Clone())
                  .Set("type", "normal")
                  .Set("title", std::string())
                  .Set("contexts", std::move(page))
                  .Set("checked", false)
                  .Set("enabled", true)
                  .Set("visible", true);
  const std::string problem = Fill(*wish, item, items);
  if (!problem.empty()) {
    return call.Fail(problem);
  }
  items.Append(std::move(item));
  Settle(items, items.back().GetDict());
  Keep(call.browser_context(), *call.extension());
  return call.None();
}

Action Update(Call& call) {
  const base::Value* id = call.Any(0);
  const base::DictValue* wish = call.Dict(1);
  if (!id || !wish) {
    return call.Bad();
  }
  base::ListValue& items = Menus()[call.extension_id()];
  base::DictValue* item = ItemNamed(items, *id);
  if (!item) {
    return call.Fail("Cannot find menu item with id " + Shown(*id));
  }
  base::DictValue changed = item->Clone();
  const std::string problem = Fill(*wish, changed, items);
  if (!problem.empty()) {
    return call.Fail(problem);
  }
  *item = std::move(changed);
  Settle(items, *item);
  Keep(call.browser_context(), *call.extension());
  return call.None();
}

void Erase(base::ListValue& items, const base::Value& id) {
  std::vector<base::Value> children;
  for (const base::Value& each : items) {
    const base::Value* parent = each.GetDict().Find("parentId");
    if (parent && *parent == id) {
      children.push_back(each.GetDict().Find("id")->Clone());
    }
  }
  for (const base::Value& child : children) {
    Erase(items, child);
  }
  items.EraseIf([&](const base::Value& each) {
    return *each.GetDict().Find("id") == id;
  });
}

Action Remove(Call& call) {
  const base::Value* id = call.Any(0);
  base::ListValue& items = Menus()[call.extension_id()];
  if (!id) {
    return call.Bad();
  }
  if (!ItemNamed(items, *id)) {
    return call.Fail("Cannot find menu item with id " + Shown(*id));
  }
  Erase(items, id->Clone());
  Keep(call.browser_context(), *call.extension());
  return call.None();
}

Action RemoveAll(Call& call) {
  Menus()[call.extension_id()].clear();
  Keep(call.browser_context(), *call.extension());
  return call.None();
}

using Contexts = std::set<std::string>;

Contexts ContextsOf(const content::ContextMenuParams& params) {
  using Media = blink::mojom::ContextMenuDataMediaType;
  Contexts contexts;
  if (!params.selection_text.empty()) {
    contexts.insert("selection");
  }
  if (!params.link_url.is_empty()) {
    contexts.insert("link");
  }
  if (params.is_editable) {
    contexts.insert("editable");
  }
  if (params.media_type == Media::kImage) {
    contexts.insert("image");
  } else if (params.media_type == Media::kVideo) {
    contexts.insert("video");
  } else if (params.media_type == Media::kAudio) {
    contexts.insert("audio");
  }
  if (contexts.empty()) {
    contexts.insert("page");
    if (params.is_subframe) {
      contexts.insert("frame");
    }
  }
  return contexts;
}

bool Matches(const base::DictValue& item,
             const char* name,
             const std::vector<GURL>& urls) {
  const base::ListValue* patterns = item.FindList(name);
  if (!patterns || patterns->empty()) {
    return true;
  }
  extensions::URLPatternSet set;
  std::string problem;
  set.Populate(*patterns, URLPattern::SCHEME_ALL, true, &problem);
  return std::ranges::any_of(
      urls, [&](const GURL& url) { return set.MatchesURL(url); });
}

bool Fits(const base::DictValue& item,
          const Contexts& here,
          const content::ContextMenuParams* params) {
  if (!item.FindBool("visible").value_or(true)) {
    return false;
  }
  bool fits = false;
  for (const base::Value& each : *item.FindList("contexts")) {
    if (!each.is_string()) {
      continue;
    }
    const std::string& context = each.GetString();
    fits |= here.contains(context) ||
            (context == "all" && !here.contains("tab") && params);
  }
  if (!fits || !params) {
    return fits;
  }
  std::vector<GURL> targets;
  for (const GURL& url : {params->link_url, params->src_url}) {
    if (!url.is_empty()) {
      targets.push_back(url);
    }
  }
  return Matches(
             item, "documentUrlPatterns",
             {params->is_subframe ? params->frame_url : params->page_url}) &&
         (targets.empty() || Matches(item, "targetUrlPatterns", targets));
}

std::string Selection(const content::ContextMenuParams* params) {
  const std::string whole =
      params ? base::UTF16ToUTF8(params->selection_text) : std::string();
  if (whole.size() <= kLongestSelection) {
    return whole;
  }
  std::string cut;
  base::TruncateUTF8ToByteSize(whole, kLongestSelection, &cut);
  return cut + "\u2026";
}

base::ListValue Branch(const base::ListValue& items,
                       const base::Value* parent,
                       const Contexts& here,
                       const content::ContextMenuParams* params) {
  base::ListValue list;
  for (const base::Value& each : items) {
    const base::DictValue& item = each.GetDict();
    const base::Value* above = item.Find("parentId");
    if ((above == nullptr) != (parent == nullptr) ||
        (above && *above != *parent) || !Fits(item, here, params)) {
      continue;
    }
    std::string title = *item.FindString("title");
    base::ReplaceSubstringsAfterOffset(&title, 0, "%s", Selection(params));
    auto out =
        base::DictValue()
            .Set("item",
                 base::WriteJson(*item.Find("id")).value_or(std::string()))
            .Set("title", title)
            .Set("type", *item.FindString("type"))
            .Set("checked", item.FindBool("checked").value_or(false))
            .Set("enabled", item.FindBool("enabled").value_or(true));
    base::ListValue inside = Branch(items, item.Find("id"), here, params);
    if (!inside.empty()) {
      out.Set("items", std::move(inside));
    }
    list.Append(std::move(out));
  }
  return list;
}

const Contexts& ButtonContexts() {
  static const base::NoDestructor<Contexts> contexts(
      {"action", "browser_action", "page_action"});
  return *contexts;
}

}

void ReadMenus(BrowserContext* context, const Extension& addon) {
  const base::ListValue* list =
      extensions::ExtensionPrefs::Get(context)->ReadPrefAsList(addon.id(),
                                                               kKept);
  base::ListValue kept;
  if (list && extensions::BackgroundInfo::HasLazyContext(&addon)) {
    for (const base::Value& each : *list) {
      if (IsItem(each)) {
        kept.Append(each.Clone());
      }
    }
  }
  Menus().insert_or_assign(addon.id(), std::move(kept));
}

void DropMenus(const ExtensionId& id) {
  Menus().erase(id);
}

std::string MenuFor(content::RenderFrameHost* frame,
                    const content::ContextMenuParams& params) {
  WebContents* contents = WebContents::FromRenderFrameHost(frame);
  if (!IsListed(contents) || IsCovered(frame)) {
    return std::string();
  }
  Asked::CreateForWebContents(contents);
  Asked::FromWebContents(contents)->Keep(frame, params);
  base::ListValue all;
  const Contexts here = ContextsOf(params);
  for (const auto& [id, items] : Menus()) {
    const Extension* addon = AddonNamed(contents->GetBrowserContext(), id);
    base::ListValue list =
        addon ? Branch(items, nullptr, here, &params) : base::ListValue();
    if (!list.empty()) {
      all.Append(base::DictValue()
                     .Set("addon", id)
                     .Set("name", addon->name())
                     .Set("items", std::move(list)));
    }
  }
  return all.empty() ? std::string()
                     : base::WriteJson(all).value_or(std::string());
}

void AddMenuCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&Create>(registry, "contextMenus.create", CONTEXTMENUS_CREATE);
  AddCall<&Update>(registry, "contextMenus.update", CONTEXTMENUS_UPDATE);
  AddCall<&Remove>(registry, "contextMenus.remove", CONTEXTMENUS_REMOVE);
  AddCall<&RemoveAll>(registry, "contextMenus.removeAll",
                      CONTEXTMENUS_REMOVEALL);
}

}

size_t EngineReadAddonMenu(EngineText id, char* out, size_t room) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto found = engine::Menus().find(std::string(engine::View(id)));
  const std::string text =
      found == engine::Menus().end()
          ? std::string()
          : base::WriteJson(engine::Branch(found->second, nullptr,
                                           engine::ButtonContexts(), nullptr))
                .value_or(std::string());
  if (out && room >= text.size()) {
    std::ranges::copy(text, UNSAFE_BUFFERS(out));
  }
  return text.size();
}

bool EngineAddonMenuDo(EngineTab tab, EngineText id, EngineText item) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  content::WebContents* contents = found ? found->web_contents() : nullptr;
  if (!engine::IsListed(contents) ||
      engine::IsCovered(contents->GetPrimaryMainFrame())) {
    return false;
  }
  content::BrowserContext* context = contents->GetBrowserContext();
  const extensions::Extension* addon =
      engine::AddonNamed(context, std::string(engine::View(id)));
  const std::optional<base::Value> name =
      base::JSONReader::Read(engine::View(item), base::JSON_PARSE_RFC);
  base::DictValue* chosen =
      addon && name ? engine::ItemNamed(engine::Menus()[addon->id()], *name)
                    : nullptr;
  if (!chosen || !chosen->FindBool("enabled").value_or(true)) {
    return false;
  }
  engine::Asked* asked = engine::Asked::FromWebContents(contents);
  auto info = base::DictValue()
                  .Set("menuItemId", chosen->Find("id")->Clone())
                  .Set("editable", false)
                  .Set("pageUrl", contents->GetLastCommittedURL().spec());
  if (const base::Value* parent = chosen->Find("parentId")) {
    info.Set("parentMenuItemId", parent->Clone());
  }
  const base::ListValue& contexts = *chosen->FindList("contexts");
  const bool from_button =
      std::ranges::all_of(contexts, [](const base::Value& each) {
        return engine::ButtonContexts().contains(each.GetString());
      });
  if (asked && asked->frame() && !from_button) {
    using Media = blink::mojom::ContextMenuDataMediaType;
    const content::ContextMenuParams& params = asked->params();
    info.Set("frameId",
             extensions::ExtensionApiFrameIdMap::GetFrameId(asked->frame()));
    info.Set("editable", params.is_editable);
    if (params.is_subframe) {
      info.Set("frameUrl", params.frame_url.spec());
    }
    if (!params.link_url.is_empty()) {
      info.Set("linkUrl", params.unfiltered_link_url.spec());
    }
    if (!params.src_url.is_empty()) {
      info.Set("srcUrl", params.src_url.spec());
    }
    if (!params.selection_text.empty()) {
      info.Set("selectionText", params.selection_text);
    }
    if (params.media_type == Media::kImage) {
      info.Set("mediaType", "image");
    } else if (params.media_type == Media::kVideo) {
      info.Set("mediaType", "video");
    } else if (params.media_type == Media::kAudio) {
      info.Set("mediaType", "audio");
    }
  }
  const std::string& type = *chosen->FindString("type");
  if (type == "checkbox" || type == "radio") {
    const bool was = chosen->FindBool("checked").value_or(false);
    const bool is = type == "radio" || !was;
    chosen->Set("checked", is);
    engine::Settle(engine::Menus()[addon->id()], *chosen);
    engine::Keep(context, *addon);
    info.Set("wasChecked", was);
    info.Set("checked", is);
  }
  if (auto* granter =
          extensions::ActiveTabPermissionGranter::FromWebContents(contents)) {
    granter->GrantIfRequested(addon, base::DoNothing());
  }
  base::ListValue args;
  args.Append(std::move(info));
  args.Append(engine::DescribeTab(contents, addon));
  engine::TellAddon(context, *addon, extensions::events::CONTEXT_MENUS,
                    "contextMenus", args.Clone(), true);
  engine::TellAddon(context, *addon,
                    extensions::events::CONTEXT_MENUS_ON_CLICKED,
                    "contextMenus.onClicked", std::move(args), true);
  return true;
}
