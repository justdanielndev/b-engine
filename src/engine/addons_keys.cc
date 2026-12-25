#include <algorithm>
#include <map>
#include <string>
#include <utility>

#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/web_contents.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "extensions/browser/permissions/active_tab_permission_granter.h"
#include "extensions/common/api/commands/commands_handler.h"
#include "extensions/common/command.h"
#include "extensions/common/extension.h"
#include "ui/base/accelerators/command.h"

namespace engine {
namespace {

using extensions::CommandsInfo;
using extensions::Extension;

std::map<extensions::ExtensionId, std::map<std::string, std::string>>&
Pressed() {
  static base::NoDestructor<
      std::map<extensions::ExtensionId, std::map<std::string, std::string>>>
      all;
  return *all;
}

void ForEachKey(const Extension& addon,
                base::FunctionRef<void(const ui::Command&)> tell) {
  for (const extensions::Command* one :
       {CommandsInfo::GetActionCommand(&addon),
        CommandsInfo::GetBrowserActionCommand(&addon),
        CommandsInfo::GetPageActionCommand(&addon)}) {
    if (one) {
      tell(*one);
    }
  }
  if (const ui::CommandMap* named = CommandsInfo::GetNamedCommands(&addon)) {
    for (const auto& [name, one] : *named) {
      tell(one);
    }
  }
}

bool HasKey(const Extension& addon, const std::string& name) {
  bool found = false;
  ForEachKey(addon, [&](const ui::Command& one) {
    found |= one.command_name() == name;
  });
  return found;
}

Call::Action GetAll(Call& call) {
  const auto& mine = Pressed()[call.extension_id()];
  base::ListValue list;
  ForEachKey(*call.extension(), [&](const ui::Command& one) {
    const auto found = mine.find(one.command_name());
    list.Append(
        base::DictValue()
            .Set("name", one.command_name())
            .Set("description", base::UTF16ToUTF8(one.description()))
            .Set("shortcut", found == mine.end() ? "" : found->second));
  });
  return call.Give(base::Value(std::move(list)));
}

}

base::ListValue KeysOf(const Extension& addon) {
  base::ListValue list;
  ForEachKey(addon, [&](const ui::Command& one) {
    list.Append(
        base::DictValue()
            .Set("name", one.command_name())
            .Set("title", base::UTF16ToUTF8(one.description()))
            .Set("wish",
                 one.accelerator().key_code() == ui::VKEY_UNKNOWN
                     ? std::string()
                     : ui::Command::AcceleratorToString(one.accelerator())));
  });
  return list;
}

void DropKeys(const extensions::ExtensionId& id) {
  Pressed().erase(id);
}

void AddKeyCalls(ExtensionFunctionRegistry* registry) {
  AddCall<&GetAll>(registry, "commands.getAll",
                   extensions::functions::COMMANDS_GETALL);
}

}

bool EngineAddonKey(EngineText id, EngineText name, EngineText shown) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const extensions::Extension* addon = engine::AddonNamed(
      engine::Client::Get()->profile(false), std::string(engine::View(id)));
  const std::string key(engine::View(name));
  if (!addon || !engine::HasKey(*addon, key)) {
    return false;
  }
  engine::Pressed()[addon->id()].insert_or_assign(
      key, std::string(engine::View(shown)));
  return true;
}

bool EngineAddonKeyDo(EngineTab tab, EngineText id, EngineText name) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::BrowserContext* context = engine::Client::Get()->profile(false);
  const extensions::Extension* addon =
      engine::AddonNamed(context, std::string(engine::View(id)));
  const std::string key(engine::View(name));
  engine::Tab* found = engine::Tab::Find(tab);
  content::WebContents* contents = found ? found->web_contents() : nullptr;
  if (!addon || !engine::IsListed(contents) || !engine::HasKey(*addon, key)) {
    return false;
  }
  if (extensions::Command::IsActionRelatedCommand(key)) {
    return engine::Press(contents, *addon, true, false);
  }
  if (auto* granter =
          extensions::ActiveTabPermissionGranter::FromWebContents(contents);
      granter && !engine::IsCovered(contents->GetPrimaryMainFrame())) {
    granter->GrantIfRequested(addon, base::DoNothing());
  }
  base::ListValue args;
  args.Append(key);
  args.Append(engine::DescribeTab(contents, addon));
  engine::TellAddon(context, *addon, extensions::events::COMMANDS_ON_COMMAND,
                    "commands.onCommand", std::move(args), true);
  return true;
}
