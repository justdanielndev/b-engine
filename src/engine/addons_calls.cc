#include "engine/addons_calls.h"

#include <string_view>

#include "base/strings/string_split.h"
#include "engine/addons_inside.h"
#include "engine/host.h"
#include "extensions/browser/api/alarms/alarm_manager.h"
#include "extensions/browser/api/alarms/alarms_api.h"
#include "extensions/browser/api/cookies/cookies_api.h"
#include "extensions/browser/api/declarative/rules_registry_service.h"
#include "extensions/browser/api/declarative_net_request/declarative_net_request_api.h"
#include "extensions/browser/api/declarative_net_request/rules_monitor_service.h"
#include "extensions/browser/api/idle/idle_api.h"
#include "extensions/browser/api/idle/idle_manager_factory.h"
#include "extensions/browser/api/management/management_api.h"
#include "extensions/browser/api/messaging/message_service.h"
#include "extensions/browser/api/offscreen/offscreen_api.h"
#include "extensions/browser/api/offscreen/offscreen_document_manager.h"
#include "extensions/browser/api/permissions/permissions_api.h"
#include "extensions/browser/api/permissions/permissions_event_router_factory.h"
#include "extensions/browser/api/runtime/runtime_api.h"
#include "extensions/browser/api/scripting/scripting_api.h"
#include "extensions/browser/api/storage/session_storage_manager.h"
#include "extensions/browser/api/storage/storage_api.h"
#include "extensions/browser/api/storage/storage_frontend.h"
#include "extensions/browser/api/web_request/web_request_api.h"
#include "extensions/browser/api/web_request/web_request_proxying_url_loader_factory.h"
#include "extensions/browser/api/web_request/web_request_proxying_websocket.h"
#include "extensions/browser/api/web_request/web_request_proxying_webtransport_shutdown_notifier_factory.h"
#include "extensions/browser/api/web_request/web_request_event_router_factory.h"
#include "extensions/browser/app_window/app_window_geometry_cache.h"
#include "extensions/browser/app_window/app_window_registry.h"
#include "extensions/browser/delayed_install_manager_factory.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_function_registry.h"
#include "extensions/browser/extension_navigation_registry.h"
#include "extensions/browser/extension_prefs_factory.h"
#include "extensions/browser/extension_prefs_helper_factory.h"
#include "extensions/browser/extension_protocols.h"
#include "extensions/browser/extension_registrar_factory.h"
#include "extensions/browser/extension_user_activation_service_factory.h"
#include "extensions/browser/image_loader_factory.h"
#include "extensions/browser/message_tracker.h"
#include "extensions/browser/pending_extension_manager_factory.h"
#include "extensions/browser/permissions_manager.h"
#include "extensions/browser/process_manager_factory.h"
#include "extensions/browser/renderer_startup_helper.h"
#include "extensions/browser/service_worker/service_worker_keepalive.h"
#include "extensions/browser/service_worker/service_worker_task_queue_factory.h"
#include "extensions/browser/user_script_world_configuration_manager.h"

namespace engine {
namespace {

using namespace extensions;

template <typename... Each>
void Register(ExtensionFunctionRegistry* registry) {
  (registry->RegisterFunction<Each>(), ...);
}

Call::Action TongueList(Call& call) {
  base::ListValue list;
  for (std::string_view one :
       base::SplitStringPiece(Languages(), ",", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    list.Append(one.substr(0, one.find(';')));
  }
  return call.Give(base::Value(std::move(list)));
}

}

void Calls::RegisterExtensionFunctions(ExtensionFunctionRegistry* registry) {
  Register<AlarmsCreateFunction,
           AlarmsGetFunction,
           AlarmsGetAllFunction,
           AlarmsClearFunction,
           AlarmsClearAllFunction,
           CookiesGetFunction,
           CookiesGetAllFunction,
           CookiesSetFunction,
           CookiesRemoveFunction,
           CookiesGetAllCookieStoresFunction,
           CookiesGetPartitionKeyFunction,
           DeclarativeNetRequestUpdateDynamicRulesFunction,
           DeclarativeNetRequestGetDynamicRulesFunction,
           DeclarativeNetRequestUpdateSessionRulesFunction,
           DeclarativeNetRequestGetSessionRulesFunction,
           DeclarativeNetRequestUpdateEnabledRulesetsFunction,
           DeclarativeNetRequestGetEnabledRulesetsFunction,
           DeclarativeNetRequestUpdateStaticRulesFunction,
           DeclarativeNetRequestGetDisabledRuleIdsFunction,
           DeclarativeNetRequestGetMatchedRulesFunction,
           DeclarativeNetRequestSetExtensionActionOptionsFunction,
           DeclarativeNetRequestIsRegexSupportedFunction,
           DeclarativeNetRequestGetAvailableStaticRuleCountFunction,
           DeclarativeNetRequestTestMatchOutcomeFunction,
           IdleQueryStateFunction,
           IdleSetDetectionIntervalFunction,
           IdleGetAutoLockDelayFunction,
           ManagementGetSelfFunction,
           ManagementUninstallSelfFunction,
           OffscreenCreateDocumentFunction,
           OffscreenCloseDocumentFunction,
           OffscreenHasDocumentFunction,
           PermissionsGetAllFunction,
           PermissionsContainsFunction,
           PermissionsRequestFunction,
           PermissionsRemoveFunction,
           RuntimeGetBackgroundPageFunction,
           RuntimeOpenOptionsPageFunction,
           RuntimeMarkListenerRegistrationCompleteFunction,
           RuntimeSetUninstallURLFunction,
           RuntimeReloadFunction,
           RuntimeRequestUpdateCheckFunction,
           RuntimeGetPlatformInfoFunction,
           RuntimeGetContextsFunction,
           ScriptingExecuteScriptFunction,
           ScriptingInsertCSSFunction,
           ScriptingRemoveCSSFunction,
           ScriptingRegisterContentScriptsFunction,
           ScriptingGetRegisteredContentScriptsFunction,
           ScriptingUnregisterContentScriptsFunction,
           ScriptingUpdateContentScriptsFunction,
           StorageStorageAreaGetFunction,
           StorageStorageAreaGetKeysFunction,
           StorageStorageAreaGetBytesInUseFunction,
           StorageStorageAreaSetFunction,
           StorageStorageAreaRemoveFunction,
           StorageStorageAreaClearFunction,
           StorageStorageAreaSetAccessLevelFunction,
           WebRequestInternalAddEventListenerFunction,
           WebRequestInternalEventHandledFunction,
           WebRequestHandlerBehaviorChangedFunction>(registry);
  AddCall<&TongueList>(registry, "i18n.getAcceptLanguages",
                       functions::I18N_GETACCEPTLANGUAGES);
  AddTabCalls(registry);
  AddButtonCalls(registry);
  AddOldCalls(registry);
  AddWebCalls(registry);
  AddMenuCalls(registry);
  AddKeyCalls(registry);
  AddNoticeCalls(registry);
  AddPrivacyCalls(registry);
}

void SetUpServices() {
  AppWindowGeometryCache::Factory::GetInstance();
  AppWindowRegistry::Factory::GetInstance();
  DelayedInstallManagerFactory::GetInstance();
  EnsureExtensionURLLoaderFactoryShutdownNotifierFactoryBuilt();
  EventRouterFactory::GetInstance();
  ExtensionActionManager::GetFactory();
  ExtensionFunction::EnsureShutdownNotifierFactoryBuilt();
  ExtensionNavigationRegistry::GetFactoryInstance();
  ExtensionPrefsFactory::GetInstance();
  ExtensionPrefsHelperFactory::GetInstance();
  ExtensionRegistrarFactory::GetInstance();
  ExtensionUserActivationServiceFactory::GetInstance();
  ImageLoaderFactory::GetInstance();
  MessageTracker::GetFactory();
  PendingExtensionManagerFactory::GetInstance();
  PermissionsManager::GetFactory();
  ProcessManagerFactory::GetInstance();
  RendererStartupHelperFactory::GetInstance();
  ServiceWorkerKeepalive::EnsureShutdownNotifierFactoryBuilt();
  ServiceWorkerTaskQueueFactory::GetInstance();
  UserScriptWorldConfigurationManager::GetFactory();
  WebRequestEventRouterFactory::GetInstance();
  AlarmManager::GetFactoryInstance();
  CookiesAPI::GetFactoryInstance();
  declarative_net_request::RulesMonitorService::GetFactoryInstance();
  IdleManagerFactory::GetInstance();
  ManagementAPI::GetFactoryInstance();
  MessageService::GetFactoryInstance();
  OffscreenDocumentManager::GetFactory();
  PermissionsEventRouterFactory::GetInstance();
  RulesRegistryService::GetFactoryInstance();
  RuntimeAPI::GetFactoryInstance();
  SessionStorageManager::GetFactory();
  StorageFrontend::GetFactoryInstance();
  WebRequestAPI::GetFactoryInstance();
  WebRequestProxyingURLLoaderFactory::EnsureAssociatedFactoryBuilt();
  WebRequestProxyingWebSocket::EnsureAssociatedFactoryBuilt();
  WebRequestProxyingWebTransportShutdownNotifierFactory::GetInstance();
}

}
