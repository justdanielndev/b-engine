#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/uuid.h"
#include "content/public/browser/browser_context.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/host.h"
#include "extensions/common/extension.h"

namespace engine {
namespace {

using extensions::Extension;
using extensions::ExtensionId;

constexpr std::string_view kMark = "addon/";
constexpr size_t kLongestName = 500;

using Shown = std::map<std::string, base::DictValue>;

std::map<ExtensionId, Shown>& All() {
  static base::NoDestructor<std::map<ExtensionId, Shown>> all;
  return *all;
}

std::string NameFor(const ExtensionId& id, const std::string& name) {
  return base::StrCat({kMark, id, "/", name});
}

void Show(const Extension& addon,
          const std::string& name,
          const base::DictValue& what) {
  const auto text = [&](std::string_view key) {
    const std::string* found = what.FindString(key);
    return found ? *found : std::string();
  };
  const std::string id = NameFor(addon.id(), name);
  const std::string site = addon.origin().Serialize();
  const std::string title = text("title");
  std::string body = text("message");
  if (const base::ListValue* items = what.FindList("items")) {
    for (const base::Value& item : *items) {
      const base::DictValue* one = item.GetIfDict();
      const std::string* head = one ? one->FindString("title") : nullptr;
      const std::string* rest = one ? one->FindString("message") : nullptr;
      if (head && rest) {
        body += base::StrCat({body.empty() ? "" : "\n", *head, " ", *rest});
      }
    }
  }
  std::string icon = text("iconUrl");
  if (!base::StartsWith(icon, "data:")) {
    icon.clear();
  }
  const EngineNotice notice = {Text(id),
                               Text(site),
                               Text(title),
                               Text(body),
                               Text(icon),
                               what.FindBool("silent").value_or(false),
                               true};
  Host().notice(&notice);
}

bool Hide(const Extension& addon, const std::string& name) {
  auto found = All().find(addon.id());
  if (found == All().end() || !found->second.erase(name)) {
    return false;
  }
  const std::string id = NameFor(addon.id(), name);
  Host().unnotice(Text(id));
  return true;
}

void Closed(content::BrowserContext* context,
            const Extension& addon,
            const std::string& name,
            bool by_person) {
  base::ListValue args;
  args.Append(name);
  args.Append(by_person);
  TellAddon(context, addon, extensions::events::NOTIFICATIONS_ON_CLOSED,
            "notifications.onClosed", std::move(args), by_person);
}

Call::Action Create(Call& call) {
  const base::Value* first = call.Any(0);
  const base::DictValue* what = call.Dict(1);
  if (!what) {
    return call.Bad();
  }
  for (std::string_view key : {"type", "iconUrl", "title", "message"}) {
    if (!what->FindString(key)) {
      return call.Fail(
          "Some of the required properties are missing: type, iconUrl, title "
          "and message.");
    }
  }
  std::string name = first && first->is_string() ? first->GetString() : "";
  if (name.empty()) {
    name = base::Uuid::GenerateRandomV4().AsLowercaseString();
  }
  if (name.size() > kLongestName) {
    return call.Fail("The notification's ID should be 500 characters or less");
  }
  All()[call.extension_id()].insert_or_assign(name, what->Clone());
  Show(*call.extension(), name, *what);
  return call.Give(base::Value(name));
}

Call::Action Update(Call& call) {
  const base::Value* name = call.Any(0);
  const base::DictValue* what = call.Dict(1);
  if (!name || !name->is_string() || !what) {
    return call.Bad();
  }
  Shown& mine = All()[call.extension_id()];
  auto found = mine.find(name->GetString());
  if (found == mine.end()) {
    return call.Give(base::Value(false));
  }
  found->second.Merge(what->Clone());
  Show(*call.extension(), found->first, found->second);
  return call.Give(base::Value(true));
}

Call::Action Clear(Call& call) {
  const base::Value* name = call.Any(0);
  if (!name || !name->is_string()) {
    return call.Bad();
  }
  const bool was = Hide(*call.extension(), name->GetString());
  if (was) {
    Closed(call.browser_context(), *call.extension(), name->GetString(), false);
  }
  return call.Give(base::Value(was));
}

Call::Action GetAll(Call& call) {
  base::DictValue list;
  for (const auto& [name, what] : All()[call.extension_id()]) {
    list.Set(name, true);
  }
  return call.Give(base::Value(std::move(list)));
}

Call::Action GetLevel(Call& call) {
  return call.Give(base::Value("granted"));
}

}

bool AddonNoticed(content::BrowserContext* context,
                  std::string_view id,
                  bool clicked) {
  if (!id.starts_with(kMark)) {
    return false;
  }
  id.remove_prefix(kMark.size());
  const size_t end = id.find('/');
  if (end == std::string_view::npos) {
    return true;
  }
  const std::string name(id.substr(end + 1));
  const Extension* addon =
      AddonNamed(context, std::string(id.substr(0, end)));
  auto found = addon ? All().find(addon->id()) : All().end();
  if (found == All().end() || !found->second.contains(name)) {
    return true;
  }
  if (clicked) {
    base::ListValue args;
    args.Append(name);
    TellAddon(context, *addon, extensions::events::NOTIFICATIONS_ON_CLICKED,
              "notifications.onClicked", std::move(args), true);
  } else {
    found->second.erase(name);
    Closed(context, *addon, name, true);
  }
  return true;
}

void DropNotices(const ExtensionId& id) {
  auto found = All().find(id);
  if (found == All().end()) {
    return;
  }
  const Shown gone = std::move(found->second);
  All().erase(found);
  for (const auto& [name, what] : gone) {
    const std::string full = NameFor(id, name);
    Host().unnotice(Text(full));
  }
}

void AddNoticeCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&Create>(registry, "notifications.create", NOTIFICATIONS_CREATE);
  AddCall<&Update>(registry, "notifications.update", NOTIFICATIONS_UPDATE);
  AddCall<&Clear>(registry, "notifications.clear", NOTIFICATIONS_CLEAR);
  AddCall<&GetAll>(registry, "notifications.getAll", NOTIFICATIONS_GET_ALL);
  AddCall<&GetLevel>(registry, "notifications.getPermissionLevel",
                     NOTIFICATIONS_GETPERMISSIONLEVEL);
}

}
