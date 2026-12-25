#ifndef ENGINE_ADDONS_CALLS_H_
#define ENGINE_ADDONS_CALLS_H_

#include "extensions/browser/extensions_browser_api_provider.h"

namespace engine {

class Calls : public extensions::ExtensionsBrowserAPIProvider {
 public:
  void RegisterExtensionFunctions(ExtensionFunctionRegistry* registry) override;
};

void SetUpServices();

}

#endif
