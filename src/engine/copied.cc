#include "engine/copied.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/strings/string_util.h"
#include "base/json/string_escape.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "content/public/browser/clipboard_types.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/isolated_world_ids.h"
#include "engine/engine.h"
#include "engine/tab.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr size_t kLongest = 20000;
constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 7;

constexpr char kUnseen[] = R"js((text => {
const tidy = s => s.normalize('NFKC').replace(/\s+/g, '').toLowerCase();
const lines = text.split(/[\r\n]+/).map(s => s.trim())
    .filter(s => tidy(s).length > 5 && !/^(https?:\/\/|mailto:|tel:)\S+$/i.test(s));
if (!lines.length || !document.body) return '';
const known = new Map();
const seen = e => {
  if (!e) return true;
  if (known.has(e)) return known.get(e);
  const r = e.getBoundingClientRect(), s = getComputedStyle(e);
  const ok = s.display == 'contents' ||
      e.checkVisibility({opacityProperty: true, visibilityProperty: true}) &&
      r.width > 3 && r.height > 3 && r.right + scrollX > 0 &&
      r.bottom + scrollY > 0 && parseFloat(s.fontSize) > 5;
  known.set(e, ok);
  return ok;
};
let all = '', left = 200000;
const walk = root => {
  const w = document.createTreeWalker(root, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT);
  for (let n = w.currentNode; n && left > 0; n = w.nextNode()) {
    left--;
    if (n.nodeType == 3) {
      if (n.parentElement ? seen(n.parentElement) : true) all += n.data;
    } else if (n.nodeType == 1) {
      if (n.shadowRoot) walk(n.shadowRoot);
      if (/^(input|textarea|select)$/.test(n.localName) && n.type != 'password' && seen(n)) {
        all += n.localName == 'select' ? n.selectedOptions[0]?.text || '' : n.value;
      }
    }
  }
};
walk(document.body);
all = tidy(all);
return lines.filter(s => !all.includes(tidy(s))).join('\n').slice(0, 2000);
}))js";

void Told(base::WeakPtr<content::WebContents> contents,
          std::string site,
          bool clicked,
          base::Value found) {
  Tab* tab = contents ? Tab::Find(Tab::IdOf(contents.get())) : nullptr;
  if (!tab || !found.is_string() || found.GetString().empty()) {
    return;
  }
  std::string words;
  base::TruncateUTF8ToByteSize(found.GetString(), 8000, &words);
  tab->Copied(base::WriteJson(base::DictValue()
                                  .Set("clicked", clicked)
                                  .Set("site", std::move(site))
                                  .Set("words", std::move(words)))
                  .value_or(std::string()));
}

}

void LookAtCopy(const content::ClipboardEndpoint& source,
                const content::ClipboardPasteData& data) {
  content::RenderFrameHost* frame = source.render_frame_host();
  content::WebContents* contents = source.web_contents();
  if (!frame || !contents || data.text.empty() || !Tab::IdOf(contents) ||
      !frame->IsRenderFrameLive() ||
      !frame->GetLastCommittedOrigin().GetURL().SchemeIsHTTPOrHTTPS()) {
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      base::StrCat({base::UTF8ToUTF16(std::string_view(kUnseen)), u"(",
                    base::UTF8ToUTF16(base::GetQuotedJSONString(
                        std::u16string_view(data.text).substr(0, kLongest))),
                    u")"}),
      base::BindOnce(&Told, contents->GetWeakPtr(),
                     frame->GetLastCommittedOrigin().Serialize(),
                     frame->HasTransientUserActivation()),
      kWorld);
}

}
