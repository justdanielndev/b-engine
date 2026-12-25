#ifndef ENGINE_SHIELD_H_
#define ENGINE_SHIELD_H_

#include <string>
#include <string_view>
#include <vector>

#include "content/public/browser/document_user_data.h"

namespace content {
class NavigationHandle;
class RenderFrameHost;
}

namespace engine {

class Shield : public content::DocumentUserData<Shield> {
 public:
  ~Shield() override;

  static std::vector<std::string> Mark(content::NavigationHandle* handle);
  static bool Has(content::RenderFrameHost* frame, std::string_view word);
  static bool HasInside(content::RenderFrameHost* frame,
                        std::string_view word);

 private:
  friend class content::DocumentUserData<Shield>;

  Shield(content::RenderFrameHost* frame, std::vector<std::string> words);

  const std::vector<std::string> words_;

  DOCUMENT_USER_DATA_KEY_DECL();
};

}

#endif
