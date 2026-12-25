#include "engine/shield.h"

#include <algorithm>
#include <utility>

#include "base/strings/string_split.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "net/http/http_response_headers.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace engine {

Shield::Shield(content::RenderFrameHost* frame, std::vector<std::string> words)
    : content::DocumentUserData<Shield>(frame), words_(std::move(words)) {}

Shield::~Shield() = default;

std::vector<std::string> Shield::Mark(content::NavigationHandle* handle) {
  const net::HttpResponseHeaders* headers = handle->GetResponseHeaders();
  std::vector<std::string> words;
  if (!headers || !handle->HasCommitted() || handle->IsSameDocument() ||
      !handle->GetURL().SchemeIs(url::kHttpsScheme)) {
    return words;
  }
  for (std::string& one : base::SplitString(
           headers->GetNormalizedHeader("Page-Shield").value_or(std::string()),
           ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    if ((one == "capture" || one == "tools" || one == "agents" ||
         one == "addons") &&
        !std::ranges::contains(words, one)) {
      words.push_back(std::move(one));
    }
  }
  if (!words.empty()) {
    content::RenderFrameHost* frame = handle->GetRenderFrameHost();
    if (GetForCurrentDocument(frame)) {
      DeleteForCurrentDocument(frame);
    }
    CreateForCurrentDocument(frame, words);
  }
  return words;
}

bool Shield::Has(content::RenderFrameHost* frame, std::string_view word) {
  for (; frame; frame = frame->GetParent()) {
    const Shield* shield = GetForCurrentDocument(frame);
    if (shield && std::ranges::contains(shield->words_, word)) {
      return true;
    }
  }
  return false;
}

bool Shield::HasInside(content::RenderFrameHost* frame,
                       std::string_view word) {
  bool found = false;
  frame->ForEachRenderFrameHost([&](content::RenderFrameHost* one) {
    const Shield* shield = GetForCurrentDocument(one);
    found |= shield && std::ranges::contains(shield->words_, word);
  });
  return found;
}

DOCUMENT_USER_DATA_KEY_IMPL(Shield);

}
