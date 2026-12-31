#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "engine/addons.h"
#include "engine/addons_inside.h"
#include "engine/client.h"
#include "engine/danger.h"
#include "engine/host.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/process_map.h"
#include "extensions/browser/script_injection_tracker.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/permissions/permissions_data.h"

namespace engine {
namespace {

using content::BrowserContext;
using extensions::Extension;
using extensions::ExtensionId;
using Action = Call::Action;

constexpr char kKept[] = "engine_privacy";
constexpr char kWarns[] = "safeBrowsingEnabled";

struct Hold {
  ExtensionId addon;
  base::DictValue values;
};

std::vector<Hold>& Holds() {
  static base::NoDestructor<std::vector<Hold>> holds;
  return *holds;
}

const base::DictValue& Fixed() {
  static const base::NoDestructor<base::DictValue> fixed(
      base::DictValue()
          .Set("alternateErrorPagesEnabled", false)
          .Set("autofillEnabled", false)
          .Set("autofillAddressEnabled", false)
          .Set("autofillCreditCardEnabled", false)
          .Set("safeBrowsingExtendedReportingEnabled", false)
          .Set("searchSuggestEnabled", false)
          .Set("spellingServiceEnabled", false)
          .Set("translationServiceEnabled", false)
          .Set("topicsEnabled", false)
          .Set("fledgeEnabled", false)
          .Set("adMeasurementEnabled", false)
          .Set("referrersEnabled", true)
          .Set("doNotTrackEnabled", false)
          .Set("protectedContentEnabled", true));
  return *fixed;
}

bool IsHeld(const std::string& name) {
  return name == kSavesPasswords || name == kLooksAhead ||
         name == kOthersCookies || name == kTellsClicks || name == kCallPaths;
}

const Hold* HolderOf(const std::string& name) {
  const Hold* found = nullptr;
  for (const Hold& hold : Holds()) {
    if (hold.values.contains(name)) {
      found = &hold;
    }
  }
  return found;
}

base::Value Current(const std::string& name) {
  if (const Hold* hold = HolderOf(name)) {
    return hold->values.Find(name)->Clone();
  }
  if (name == kCallPaths) {
    return base::Value("default");
  }
  if (name == kLooksAhead || name == kOthersCookies) {
    return base::Value(Client::Get()->Chosen(name));
  }
  return base::Value(true);
}

const char* LevelFor(const std::string& name, const ExtensionId& id) {
  if (!IsHeld(name)) {
    return "not_controllable";
  }
  const Hold* hold = HolderOf(name);
  return !hold               ? "controllable_by_this_extension"
         : hold->addon == id ? "controlled_by_this_extension"
                             : "controlled_by_other_extensions";
}

base::DictValue Report(const std::string& name, const ExtensionId& id) {
  base::DictValue report;
  if (IsHeld(name)) {
    report.Set("value", Current(name));
  } else if (name == kWarns) {
    report.Set("value", KnowsDanger());
  } else if (const base::Value* value = Fixed().Find(name)) {
    report.Set("value", value->Clone());
  }
  report.Set("levelOfControl", LevelFor(name, id));
  return report;
}

void Tell(BrowserContext* context, const std::string& name) {
  TellAddons(context, extensions::events::TYPES_CHROME_SETTING_ON_CHANGE,
             "types.ChromeSetting." + name + ".onChange",
             [&](const Extension& addon) -> std::optional<base::ListValue> {
               if (!addon.permissions_data()->HasAPIPermission(
                       extensions::mojom::APIPermissionID::kPrivacy)) {
                 return std::nullopt;
               }
               base::ListValue args;
               args.Append(Report(name, addon.id()));
               return args;
             });
  Client::Get()->Rein();
}

const std::string* NameOf(Call& call) {
  const base::Value* name = call.Any(0);
  return name && name->is_string() &&
                 (IsHeld(name->GetString()) ||
                  Fixed().contains(name->GetString()) ||
                  name->GetString() == kWarns ||
                  name->GetString() == "autofillSettings") &&
                 call.extension()->permissions_data()->HasAPIPermission(
                     extensions::mojom::APIPermissionID::kPrivacy)
             ? &name->GetString()
             : nullptr;
}

bool Fits(const std::string& name, const base::Value& value) {
  if (name != kCallPaths) {
    return value.is_bool();
  }
  return value.is_string() &&
         (value.GetString() == "default" ||
          value.GetString() == "default_public_and_private_interfaces" ||
          value.GetString() == "default_public_interface_only" ||
          value.GetString() == "disable_non_proxied_udp");
}

void Keep(BrowserContext* context, const Hold& hold) {
  extensions::ExtensionPrefs::Get(context)->UpdateExtensionPref(
      hold.addon, kKept, base::Value(hold.values.Clone()));
}

Hold& Mine(const ExtensionId& id) {
  for (Hold& hold : Holds()) {
    if (hold.addon == id) {
      return hold;
    }
  }
  Holds().push_back({id, {}});
  return Holds().back();
}

Action Get(Call& call) {
  const std::string* name = NameOf(call);
  return name ? call.Give(base::Value(Report(*name, call.extension_id())))
              : call.Fail("This setting is not known.");
}

Action Set(Call& call) {
  const std::string* name = NameOf(call);
  const base::DictValue* wish = call.Dict(1);
  if (!name || !wish || !wish->Find("value")) {
    return call.Fail("This setting is not known.");
  }
  const std::string* scope = wish->FindString("scope");
  if (scope && scope->starts_with("incognito")) {
    return call.Fail("Private tabs can't be controlled by extensions.");
  }
  if (!IsHeld(*name)) {
    return call.Fail("'" + *name + "' can't be controlled here.");
  }
  if (!Fits(*name, *wish->Find("value"))) {
    return call.Fail("The value does not fit.");
  }
  Hold& hold = Mine(call.extension_id());
  hold.values.Set(*name, wish->Find("value")->Clone());
  Keep(call.browser_context(), hold);
  Tell(call.browser_context(), *name);
  return call.None();
}

Action Clear(Call& call) {
  const std::string* name = NameOf(call);
  if (!name) {
    return call.Fail("This setting is not known.");
  }
  Hold& hold = Mine(call.extension_id());
  if (hold.values.Remove(*name)) {
    Keep(call.browser_context(), hold);
    Tell(call.browser_context(), *name);
  }
  return call.None();
}

}

bool MayPaste(content::RenderFrameHost* frame) {
  content::BrowserContext* context = frame->GetBrowserContext();
  if (!Addons::Serves(context)) {
    return false;
  }
  const url::Origin& page = frame->GetMainFrame()->GetLastCommittedOrigin();
  content::RenderProcessHost* process = frame->GetProcess();
  const std::set<std::string> ran =
      extensions::ScriptInjectionTracker::
          GetExtensionsThatRanContentScriptsInProcess(*process);
  for (const auto& addon : extensions::ExtensionRegistry::Get(context)
                               ->enabled_extensions()) {
    if (addon->permissions_data()->HasAPIPermission(
            extensions::mojom::APIPermissionID::kClipboardRead) &&
        (ran.contains(addon->id()) ||
         (addon->origin() == page &&
          extensions::ProcessMap::Get(context)->Contains(
              addon->id(), process->GetID())))) {
      return true;
    }
  }
  return false;
}

bool AddonsAllow(std::string_view name) {
  const Hold* hold = HolderOf(std::string(name));
  return !hold || hold->values.FindBool(name).value_or(true);
}

std::string CallPaths() {
  const Hold* hold = HolderOf(kCallPaths);
  return hold ? *hold->values.FindString(kCallPaths) : "default";
}

base::DictValue HeldBy(const ExtensionId& id) {
  for (const Hold& hold : Holds()) {
    if (hold.addon == id) {
      return hold.values.Clone();
    }
  }
  return {};
}

void ReadHolds(BrowserContext* context, const Extension& addon) {
  DropHolds(addon.id());
  const base::DictValue* kept =
      extensions::ExtensionPrefs::Get(context)->ReadPrefAsDict(addon.id(),
                                                               kKept);
  if (kept && !kept->empty() &&
      addon.permissions_data()->HasAPIPermission(
          extensions::mojom::APIPermissionID::kPrivacy)) {
    Holds().push_back({addon.id(), kept->Clone()});
    Client::Get()->Rein();
  }
}

void DropHolds(const ExtensionId& id) {
  if (std::erase_if(Holds(),
                    [&](const Hold& hold) { return hold.addon == id; })) {
    Client::Get()->Rein();
  }
}

void AddPrivacyCalls(ExtensionFunctionRegistry* registry) {
  using namespace extensions::functions;
  AddCall<&Get>(registry, "types.ChromeSetting.get", TYPES_CHROMESETTING_GET);
  AddCall<&Set>(registry, "types.ChromeSetting.set", TYPES_CHROMESETTING_SET);
  AddCall<&Clear>(registry, "types.ChromeSetting.clear",
                  TYPES_CHROMESETTING_CLEAR);
}

}
