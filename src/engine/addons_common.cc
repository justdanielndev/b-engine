#include "engine/addons_common.h"

#include <memory>
#include <set>
#include <string>
#include <string_view>

#include "base/no_destructor.h"
#include "engine/addons_features.h"
#include "engine/addons_permissions.h"
#include "engine/generated_schemas.h"
#include "extensions/common/alias.h"
#include "extensions/common/core_extensions_api_provider.h"
#include "extensions/common/extensions_api_provider.h"
#include "extensions/common/extensions_client.h"
#include "extensions/common/features/feature_provider.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/permissions/api_permission.h"
#include "extensions/common/permissions/permission_message_provider.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_info.h"
#include "extensions/common/url_pattern_set.h"
#include "url/gurl.h"

namespace engine {
namespace {

class Silent : public extensions::PermissionMessageProvider {
 public:
  extensions::PermissionMessages GetPermissionMessages(
      const extensions::PermissionIDSet& permissions) const override {
    extensions::PermissionMessages messages;
    if (!permissions.empty()) {
      messages.emplace_back(u"permissions", permissions);
    }
    return messages;
  }
  bool IsPrivilegeIncrease(const extensions::PermissionSet& granted,
                           const extensions::PermissionSet& requested,
                           extensions::Manifest::Type type) const override {
    return !granted.Contains(requested);
  }
  extensions::PermissionIDSet GetAllPermissionIDs(
      const extensions::PermissionSet& permissions,
      extensions::Manifest::Type type) const override {
    extensions::PermissionIDSet ids;
    for (const extensions::APIPermission* each : permissions.apis()) {
      ids.insert(each->id());
    }
    if (!permissions.effective_hosts().is_empty()) {
      ids.insert(extensions::mojom::APIPermissionID::kHostsAll);
    }
    return ids;
  }
};

class Ours : public extensions::ExtensionsAPIProvider {
 public:
  extensions::StaticFeatureTable GetAPIFeatures() const override {
    return extensions::GetAddonFeatures();
  }
  extensions::StaticFeatureTable GetManifestFeatures() const override {
    return {};
  }
  extensions::StaticFeatureTable GetPermissionFeatures() const override {
    return extensions::GetAddonPermissions();
  }
  extensions::StaticFeatureTable GetBehaviorFeatures() const override {
    return {};
  }
  void AddAPIJSONSources(
      extensions::JSONFeatureProviderSource* source) override {}
  bool IsAPISchemaGenerated(const std::string& name) override {
    return extensions::api::AddonGeneratedSchemas::IsGenerated(name);
  }
  std::string_view GetAPISchema(const std::string& name) override {
    return extensions::api::AddonGeneratedSchemas::Get(name);
  }
  void RegisterPermissions(extensions::PermissionsInfo* info) override {
    static constexpr extensions::APIPermissionInfo::InitInfo kList[] = {
        {extensions::mojom::APIPermissionID::kScripting, "scripting"},
        {extensions::mojom::APIPermissionID::kTab, "tabs"},
        {extensions::mojom::APIPermissionID::kContextMenus, "contextMenus"},
        {extensions::mojom::APIPermissionID::kNotifications, "notifications"},
        {extensions::mojom::APIPermissionID::kPrivacy, "privacy"},
        {extensions::mojom::APIPermissionID::kWebNavigation, "webNavigation"},
    };
    info->RegisterPermissions(kList, {});
  }
  void RegisterManifestHandlers(
      extensions::ManifestHandlerRegistry* registry) override {}
};

class Common : public extensions::ExtensionsClient {
 public:
  Common() {
    AddAPIProvider(std::make_unique<extensions::CoreExtensionsAPIProvider>());
    AddAPIProvider(std::make_unique<Ours>());
  }

  void Initialize() override {}
  void InitializeWebStoreUrls(base::CommandLine* line) override {}
  const extensions::PermissionMessageProvider& GetPermissionMessageProvider()
      const override {
    return messages_;
  }
  const std::string GetProductName() override { return "Engine"; }
  void FilterHostPermissions(
      const extensions::URLPatternSet& hosts,
      extensions::URLPatternSet* kept,
      extensions::PermissionIDSet* permissions) const override {
    for (const URLPattern& host : hosts) {
      kept->AddPattern(host);
    }
  }
  void SetScriptingAllowlist(const ScriptingAllowlist& list) override {}
  const ScriptingAllowlist& GetScriptingAllowlist() const override {
    return none_;
  }
  extensions::URLPatternSet GetPermittedChromeSchemeHosts(
      const extensions::Extension* addon,
      const extensions::APIPermissionSet& permissions) const override {
    return {};
  }
  bool IsScriptableURL(const GURL& url, std::string* error) const override {
    return true;
  }
  const GURL& GetWebstoreBaseURL() const override { return nowhere_; }
  const GURL& GetNewWebstoreBaseURL() const override { return nowhere_; }
  const GURL& GetWebstoreUpdateURL() const override { return nowhere_; }
  bool IsBlocklistUpdateURL(const GURL& url) const override { return false; }

 private:
  const Silent messages_;
  const ScriptingAllowlist none_;
  const GURL nowhere_;
};

}

void SetUpAddons() {
  static base::NoDestructor<Common> common;
  static const bool done = [] {
    extensions::ExtensionsClient::Set(common.get());
    return true;
  }();
  CHECK(done);
}

}
