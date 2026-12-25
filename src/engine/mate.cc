#include "engine/mate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string_view>
#include <utility>

#include "base/barrier_callback.h"
#include "base/containers/fixed_flat_map.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/isolated_world_ids.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 2;
constexpr size_t kMostFrames = 26;
constexpr size_t kMostNew = 6000;
constexpr base::TimeDelta kQuiet = base::Milliseconds(1500);
constexpr base::TimeDelta kPatience = base::Seconds(10);
constexpr base::TimeDelta kLongest = base::Seconds(5);
constexpr base::TimeDelta kBeat = base::Milliseconds(120);

constexpr char kStart[] = R"(
const S=self.S||=(()=>{const s={n:0,m:0,of:new WeakMap,el:new Map};
new MutationObserver(()=>s.m++).observe(document,{subtree:true,childList:true,attributes:true,characterData:true});return s})();
const secret=e=>e.type==='password'||/(^|\s)(cc-|current-password|new-password|one-time-code)/.test(e.getAttribute?.('autocomplete')||'')||/^(cvc|cvv|card.?number|cc.?num)/i.test(e.name||'');
const clip=(s,n)=>{s=(s||'').replace(/\s+/g,' ').trim();return s.length>n?s.slice(0,n)+'\u2026':s};
)";

constexpr char kLook[] = R"(
const id=e=>{let i=S.of.get(e);if(!i){i=P+ ++S.n;S.of.set(e,i);S.el.set(i,new WeakRef(e))}return i};
const by=e=>(e.getAttribute('aria-labelledby')||'').split(/\s+/).filter(Boolean).map(i=>e.getRootNode().getElementById?.(i)?.textContent||'').join(' ');
const name=e=>clip(by(e)||e.getAttribute('aria-label')||[...(e.labels||[])].map(l=>e.tagName==='SELECT'?l.innerText.replace(e.innerText,''):l.innerText).join(' ')||(/^(INPUT|SELECT|TEXTAREA)$/.test(e.tagName)?(/^(submit|button|reset)$/.test(e.type)?e.value:''):e.innerText)||e.getAttribute('alt')||e.querySelector?.('img[alt]')?.alt||e.getAttribute('title')||e.getAttribute('placeholder')||e.querySelector?.('svg title')?.textContent||e.getAttribute('name')||'',90);
const ROLE=/^(button|link|checkbox|radio|switch|tab|menuitem|menuitemcheckbox|menuitemradio|option|combobox|textbox|searchbox|slider|spinbutton|treeitem)$/;
const kind=e=>{const r=e.getAttribute('role');if(r&&ROLE.test(r))return r;const t=e.tagName;if(t==='A')return e.hasAttribute('href')?'link':'';if(t==='BUTTON'||t==='SUMMARY')return 'button';if(t==='SELECT')return 'select';if(t==='TEXTAREA')return 'textbox';
if(t==='INPUT')return e.type==='hidden'?'':/^(submit|button|reset|image|file)$/.test(e.type)?(e.type==='file'?'file':'button'):/^(checkbox|radio)$/.test(e.type)?e.type:e.type==='range'?'slider':'textbox';
if(e.isContentEditable&&!e.parentElement?.isContentEditable)return 'textbox';if(e.hasAttribute('onclick')||(e.tabIndex>=0&&e.hasAttribute('tabindex')))return 'button';return ''};
const state=(e,k)=>{let s='';if(k==='link'){try{const u=new URL(e.href);s+=' \u2192 '+clip(u.origin===location.origin?u.pathname+u.search+u.hash:u.host+u.pathname,80)}catch{}}
if(secret(e))s+=e.value?' (filled, hidden)':' (empty, for a person)';else if(k==='textbox')s+=' = "'+clip(e.value??e.innerText,120)+'"';else if(k==='select')s+=' = "'+clip(e.selectedOptions?.[0]?.text,60)+'" of '+[...(e.options||[])].slice(0,20).map(o=>clip(o.text,30)).join(' | ');else if(k==='slider')s+=' = '+(e.value??e.getAttribute('aria-valuenow'));
if(e.checked||e.getAttribute('aria-checked')==='true'||e.getAttribute('aria-selected')==='true')s+=' (on)';if(e.disabled||e.getAttribute('aria-disabled')==='true')s+=' (off limits)';const x=e.getAttribute('aria-expanded');if(x)s+=x==='true'?' (open)':' (closed)';if(e.matches?.(':user-invalid'))s+=' (not valid)';return s};
const out=[];let line='',size=0;const flush=(a='')=>{const t=line.replace(/\s+/g,' ').trim();line='';if(t){out.push(a+t);size+=t.length}};
const walk=(e,pointer)=>{if(size>40000)return;if(e.nodeType===3){line+=e.data;return}if(e.nodeType!==1)return;const t=e.tagName;if(/^(SCRIPT|STYLE|TEMPLATE|NOSCRIPT|HEAD|LINK|META)$/i.test(t)||!e.checkVisibility({opacityProperty:true,visibilityProperty:true}))return;
const c=getComputedStyle(e),block=!/^(inline|contents|none|ruby)/.test(c.display)||t==='BR',k=kind(e)||(c.cursor==='pointer'&&!pointer&&e.childElementCount<8&&clip(e.innerText,2)?'button':'');if(block)flush();
if(k){line+=' ['+id(e)+' '+k+' "'+name(e)+'"'+state(e,k)+'] ';if(!/^(link|button|tab|menuitem|option)$/.test(k)||e.querySelector('input,select,textarea,button,a[href]'))for(const x of e.children)if(kind(x)||x.querySelector('input,select,textarea,button,a[href]'))walk(x,true)}
else if(t==='IMG'){if(e.alt)line+=' (picture: '+clip(e.alt,80)+') '}else if(t==='IFRAME'||t==='VIDEO'||t==='CANVAS')line+=' ('+t.toLowerCase()+(e.title?': '+clip(e.title,60):'')+') ';
else for(const x of (e.shadowRoot||e).childNodes)if(x.tagName==='SLOT')for(const y of x.assignedNodes().length?x.assignedNodes():x.childNodes)walk(y,pointer);else walk(x,pointer);
if(block)flush(/^H[1-6]$/.test(t)?'#'.repeat(+t[1])+' ':t==='LI'?'- ':'')};
walk(document.body||document.documentElement,false);flush();return out;
)";

constexpr char kFind[] = R"(
const e=S.el.get(I)?.deref();if(!e||!e.isConnected)return{gone:true};e.scrollIntoView({block:'center',inline:'center',behavior:'instant'});
const inside=(a,b)=>{for(let n=b;n;n=n.parentNode||n.host)if(n===a)return true;return false};const at=(x,y)=>{let h=document.elementFromPoint(x,y);while(h?.shadowRoot){const d=h.shadowRoot.elementFromPoint(x,y);if(!d||d===h)break;h=d}return h};
let spot,over;for(const r of e.getClientRects()){if(r.width<2||r.height<2)continue;for(const[a,b]of[[.5,.5],[.25,.5],[.75,.5],[.5,.25],[.5,.75],[.1,.5]]){const x=r.left+r.width*a,y=r.top+r.height*b,h=at(x,y);if(h&&(inside(e,h)||inside(h,e)&&!h.contains(e)||[...(e.labels||[])].some(l=>inside(l,h)))){spot=[x,y];break}over=over||h}if(spot)break}
let x=0,y=0,w=self;try{while(w!==w.parent&&w.frameElement){const f=w.frameElement,r=f.getBoundingClientRect(),c=w.parent.getComputedStyle(f);x+=r.left+f.clientLeft+parseFloat(c.paddingLeft);y+=r.top+f.clientTop+parseFloat(c.paddingTop);w=w.parent}}catch{}
const text=/^(INPUT|TEXTAREA)$/.test(e.tagName)||e.isContentEditable;return{x:spot?spot[0]+x:0,y:spot?spot[1]+y:0,hit:!!spot,over:over?clip((over.innerText||over.tagName),60):'',secret:secret(e),text,disabled:!!e.disabled,tag:e.tagName};
)";

constexpr char kSelect[] = R"(
const e=S.el.get(I)?.deref();if(!e)return false;const w=V.toLowerCase(),o=[...(e.options||[])],f=o.find(x=>x.text.trim().toLowerCase()===w||x.value===V)||o.find(x=>x.text.toLowerCase().includes(w));if(!f)return false;
e.focus();e.value=f.value;f.selected=true;e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));return true;
)";

constexpr char kClear[] = R"(
const e=S.el.get(I)?.deref();if(!e)return false;e.focus();if(e.select)e.select();else getSelection().selectAllChildren(e);return true;
)";

struct Press1 {
  const char* code;
  int number;
  const char* text;
};

constexpr auto kKeys = base::MakeFixedFlatMap<std::string_view, Press1>({
    {"Enter", {"Enter", 13, "\r"}},
    {"Tab", {"Tab", 9, ""}},
    {"Escape", {"Escape", 27, ""}},
    {"Backspace", {"Backspace", 8, ""}},
    {"Delete", {"Delete", 46, ""}},
    {"Space", {"Space", 32, " "}},
    {"ArrowUp", {"ArrowUp", 38, ""}},
    {"ArrowDown", {"ArrowDown", 40, ""}},
    {"ArrowLeft", {"ArrowLeft", 37, ""}},
    {"ArrowRight", {"ArrowRight", 39, ""}},
    {"Home", {"Home", 36, ""}},
    {"End", {"End", 35, ""}},
    {"PageUp", {"PageUp", 33, ""}},
    {"PageDown", {"PageDown", 34, ""}},
});

std::string Quoted(const std::string& text) {
  return base::WriteJson(base::Value(text)).value_or("\"\"");
}

std::u16string Code(std::string_view body,
                    const std::string& name,
                    const std::string& value,
                    const std::string& more = std::string()) {
  return base::UTF8ToUTF16(base::StrCat({"(()=>{const ", name, "=",
                                         Quoted(value), more, ";", kStart, body,
                                         "})()"}));
}

std::string Written(const base::DictValue& value) {
  return base::WriteJson(value).value_or("{}");
}

}

bool Mate::Join(content::WebContents* contents, bool on) {
  if (on) {
    Mate::CreateForWebContents(contents);
    return Mate::FromWebContents(contents)->host_ != nullptr;
  }
  contents->RemoveUserData(UserDataKey());
  return true;
}

Mate* Mate::Of(content::WebContents* contents) {
  return Mate::FromWebContents(contents);
}

Mate::Mate(content::WebContents* contents)
    : content::WebContentsObserver(contents),
      content::WebContentsUserData<Mate>(*contents),
      host_(content::DevToolsAgentHost::GetOrCreateFor(contents)),
      awake_(contents->IncrementCapturerCount(gfx::Size(), false, false,
                                              false)) {
  if (!host_->AttachClient(this)) {
    host_.reset();
    return;
  }
  Tell("Emulation.setFocusEmulationEnabled",
       base::DictValue().Set("enabled", true));
}

Mate::~Mate() {
  weak_.InvalidateWeakPtrs();
  if (host_) {
    std::exchange(host_, nullptr)->DetachClient(this);
  }
  for (Task& task : std::exchange(tasks_, {})) {
    std::move(task.done).Run("{\"error\":\"left\"}");
  }
}

void Mate::WebContentsDestroyed() {
  if (host_) {
    std::exchange(host_, nullptr)->DetachClient(this);
  }
}

void Mate::AgentHostClosed(content::DevToolsAgentHost* host) {
  host_.reset();
}

void Mate::DidGetUserInteraction(const blink::WebInputEvent& event) {
  if (event.GetModifiers() & blink::WebInputEvent::kFromDebugger) {
    return;
  }
  const bool told = base::TimeTicks::Now() - touched_ < kQuiet;
  touched_ = base::TimeTicks::Now();
  if (Tab* tab = told ? nullptr : Tab::Find(Tab::IdOf(web_contents()))) {
    tab->Changed(EngineTaken);
  }
}

void Mate::Send(const std::string& method,
                base::DictValue params,
                Heard heard) {
  if (!host_) {
    return;
  }
  const int id = next_++;
  if (heard) {
    waiting_.emplace(id, std::move(heard));
  }
  const std::string text = Written(base::DictValue()
                                       .Set("id", id)
                                       .Set("method", method)
                                       .Set("params", std::move(params)));
  host_->DispatchProtocolMessage(this, base::as_byte_span(text));
}

void Mate::Tell(const std::string& method, base::DictValue params) {
  Send(method, std::move(params), Heard());
}

void Mate::DispatchProtocolMessage(content::DevToolsAgentHost* host,
                                   base::span<const uint8_t> message) {
  std::optional<base::DictValue> value = base::JSONReader::ReadDict(
      base::as_string_view(message), base::JSON_PARSE_RFC);
  if (!value) {
    return;
  }
  auto node = waiting_.extract(value->FindInt("id").value_or(0));
  if (!node.empty()) {
    std::move(node.mapped()).Run(*std::move(value));
  }
}

content::RenderFrameHost* Mate::Frame(const std::string& on) {
  content::RenderFrameHost* found = nullptr;
  char letter = 'a';
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&](content::RenderFrameHost* frame) {
        if (!on.empty() && letter == on[0]) {
          found = frame;
        }
        letter++;
      });
  return found;
}

void Mate::See(Seen seen) {
  std::vector<content::RenderFrameHost*> frames;
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&](content::RenderFrameHost* frame) {
        if (frames.size() < kMostFrames) {
          frames.push_back(frame);
        }
      });
  using Part = std::pair<size_t, std::vector<std::string>>;
  auto all = base::BarrierCallback<Part>(
      frames.size(),
      base::BindOnce(
          [](Seen seen, std::vector<Part> parts) {
            std::ranges::sort(parts, {}, &Part::first);
            std::vector<std::string> lines;
            for (Part& part : parts) {
              std::ranges::move(part.second, std::back_inserter(lines));
            }
            std::move(seen).Run(std::move(lines));
          },
          std::move(seen)));
  for (size_t i = 0; i < frames.size(); ++i) {
    const std::string site = frames[i]->GetLastCommittedURL().spec();
    if (!frames[i]->IsRenderFrameLive()) {
      all.Run({i, {}});
      continue;
    }
    auto heard = base::BindRepeating(
        [](base::RepeatingCallback<void(Part)> all, size_t i,
           const std::string& site,
           scoped_refptr<base::RefCountedData<bool>> given,
           base::Value value) {
          if (std::exchange(given->data, true)) {
            return;
          }
          std::vector<std::string> lines;
          if (value.is_list()) {
            for (const base::Value& line : value.GetList()) {
              if (line.is_string()) {
                lines.push_back(line.GetString());
              }
            }
          }
          if (i && !lines.empty()) {
            lines.insert(lines.begin(), "--- inside " + site.substr(0, 160));
          }
          all.Run({i, std::move(lines)});
        },
        all, i, site, base::MakeRefCounted<base::RefCountedData<bool>>(false));
    frames[i]->ExecuteJavaScriptInIsolatedWorld(
        Code(kLook, "P", std::string(1, static_cast<char>('a' + i))), heard,
        kWorld);
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(heard, base::Value()), kLongest);
  }
}

void Mate::Look(Done done) {
  See(base::BindOnce(
      [](base::WeakPtr<Mate> self, Done done, std::vector<std::string> lines) {
        if (!self) {
          std::move(done).Run(std::string());
          return;
        }
        const std::string text = base::StrCat(
            {base::UTF16ToUTF8(self->web_contents()->GetTitle()), "\n",
             self->web_contents()->GetVisibleURL().spec(), "\n",
             base::JoinString(lines, "\n")});
        self->before_ = std::move(lines);
        std::move(done).Run(text);
      },
      weak_.GetWeakPtr(), std::move(done)));
}

void Mate::Act(base::DictValue what, Done done) {
  tasks_.push_back({std::move(what), std::move(done)});
  Next();
}

void Mate::Next() {
  if (busy_ || tasks_.empty()) {
    return;
  }
  busy_ = true;
  asked_ = base::TimeTicks::Now();
  Begin();
}

std::string Mate::Text(const char* name) {
  const std::string* text = tasks_.front().what.FindString(name);
  return text ? *text : std::string();
}

void Mate::Finish(base::DictValue result) {
  Done done = std::move(tasks_.front().done);
  tasks_.pop_front();
  busy_ = false;
  if (pointed_) {
    result.Set("at", base::ListValue()
                         .Append(std::round(at_.x()))
                         .Append(std::round(at_.y())));
  }
  base::WeakPtr<Mate> self = weak_.GetWeakPtr();
  std::move(done).Run(Written(result));
  if (self) {
    self->Next();
  }
}

void Mate::Refuse(const std::string& why) {
  Finish(base::DictValue().Set("error", why));
}

void Mate::Begin() {
  const base::TimeTicks now = base::TimeTicks::Now();
  if (!host_) {
    Refuse("closed");
    return;
  }
  if (now - touched_ < kQuiet) {
    if (now - asked_ > kPatience) {
      Finish(base::DictValue().Set("needs", "turn"));
      return;
    }
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Mate::Begin, weak_.GetWeakPtr()), kBeat);
    return;
  }
  pointed_ = false;
  const std::string verb = Text("do");
  if (verb == "go") {
    Tab* tab = Tab::Find(Tab::IdOf(web_contents()));
    if (!tab || !tab->Load(Text("to"))) {
      Refuse("address");
      return;
    }
  } else if (verb == "back" || verb == "forward") {
    content::NavigationController& history = web_contents()->GetController();
    if (verb == "back" ? !history.CanGoBack() : !history.CanGoForward()) {
      Refuse("nowhere");
      return;
    }
    verb == "back" ? history.GoBack() : history.GoForward();
  } else if (verb == "key") {
    Key(Text("key"));
  } else if (verb == "scroll" && Text("on").empty()) {
    const gfx::Size size =
        web_contents()->GetRenderWidgetHostView()
            ? web_contents()->GetRenderWidgetHostView()->GetViewBounds().size()
            : gfx::Size();
    Tell("Input.dispatchMouseEvent",
         base::DictValue()
             .Set("type", "mouseWheel")
             .Set("x", size.width() / 2)
             .Set("y", size.height() / 2)
             .Set("deltaX", 0)
             .Set("deltaY",
                  tasks_.front().what.FindDouble("by").value_or(1) *
                      size.height() * 0.85));
  } else if (verb != "wait") {
    static constexpr auto kVerbs = std::to_array<std::string_view>(
        {"click", "double", "right", "hover", "type", "select", "scroll"});
    if (!std::ranges::contains(kVerbs, verb)) {
      Refuse("verb");
      return;
    }
    Find(false);
    return;
  }
  Settle(-1, base::TimeTicks::Now());
}

void Mate::Find(bool again) {
  content::RenderFrameHost* frame = Frame(Text("on"));
  if (!frame || !frame->IsRenderFrameLive()) {
    Refuse("gone");
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      Code(kFind, "I", Text("on")),
      base::BindOnce(&Mate::Found, weak_.GetWeakPtr(), again), kWorld);
}

void Mate::Found(bool again, base::Value value) {
  if (!value.is_dict() || value.GetDict().contains("gone")) {
    Refuse("gone");
    return;
  }
  if (!again) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&Mate::Find, weak_.GetWeakPtr(), true),
        kBeat);
    return;
  }
  Reach(std::move(value).TakeDict());
}

void Mate::Reach(base::DictValue at) {
  const std::string verb = Text("do");
  const std::string on = Text("on");
  if (at.FindBool("disabled").value_or(false)) {
    Refuse("disabled");
    return;
  }
  if (verb == "type" && at.FindBool("secret").value_or(false) &&
      !tasks_.front().what.FindBool("person").value_or(false)) {
    Finish(base::DictValue().Set("needs", "person").Set("on", on));
    return;
  }
  content::RenderFrameHost* frame = Frame(on);
  if (!frame || !frame->GetView()) {
    Refuse("gone");
    return;
  }
  if (verb == "select") {
    frame->ExecuteJavaScriptInIsolatedWorld(
        Code(kSelect, "I", on, ",V=" + Quoted(Text("text"))),
        base::BindOnce(
            [](base::WeakPtr<Mate> self, base::Value value) {
              if (!self) {
                return;
              }
              if (value.GetIfBool().value_or(false)) {
                self->Settle(-1, base::TimeTicks::Now());
              } else {
                self->Refuse("option");
              }
            },
            weak_.GetWeakPtr()),
        kWorld);
    return;
  }
  if (verb == "scroll") {
    Settle(-1, base::TimeTicks::Now());
    return;
  }
  if (!at.FindBool("hit").value_or(false)) {
    Finish(base::DictValue()
               .Set("error", "covered")
               .Set("by", at.FindString("over") ? *at.FindString("over")
                                                : std::string()));
    return;
  }
  const double zoom = blink::ZoomLevelToZoomFactor(
      content::HostZoomMap::GetZoomLevel(web_contents()));
  at_ = frame->GetView()->TransformPointToRootCoordSpaceF(
      gfx::PointF(at.FindDouble("x").value_or(0) * zoom,
                  at.FindDouble("y").value_or(0) * zoom));
  pointed_ = true;
  Tell("Input.dispatchMouseEvent", base::DictValue()
                                       .Set("type", "mouseMoved")
                                       .Set("x", at_.x())
                                       .Set("y", at_.y()));
  if (verb == "hover") {
    Settle(-1, base::TimeTicks::Now());
  } else if (verb == "type") {
    if (!at.FindBool("text").value_or(false)) {
      Refuse("not text");
      return;
    }
    Press("left", 1);
    if (tasks_.front().what.FindBool("add").value_or(false)) {
      Type();
      return;
    }
    frame->ExecuteJavaScriptInIsolatedWorld(
        Code(kClear, "I", on),
        base::BindOnce(
            [](base::WeakPtr<Mate> self, base::Value value) {
              if (self) {
                self->Type();
              }
            },
            weak_.GetWeakPtr()),
        kWorld);
  } else {
    Press(verb == "right" ? "right" : "left", 1);
    if (verb == "double") {
      Press("left", 2);
    }
    Settle(-1, base::TimeTicks::Now());
  }
}

void Mate::Press(const std::string& button, int count) {
  for (const char* type : {"mousePressed", "mouseReleased"}) {
    Tell("Input.dispatchMouseEvent", base::DictValue()
                                         .Set("type", type)
                                         .Set("x", at_.x())
                                         .Set("y", at_.y())
                                         .Set("button", button)
                                         .Set("clickCount", count));
  }
}

void Mate::Type() {
  const std::string text = Text("text");
  const std::u16string wide = base::UTF8ToUTF16(text);
  if (text.empty()) {
    Key("Backspace");
  } else if (wide.size() > 200 || !base::IsStringASCII(text)) {
    Tell("Input.insertText", base::DictValue().Set("text", text));
  } else {
    for (char one : text) {
      const std::string letter(1, one == '\n' ? '\r' : one);
      const int number = one == '\n' ? 13 : base::ToUpperASCII(one);
      Tell("Input.dispatchKeyEvent",
           base::DictValue()
               .Set("type", "keyDown")
               .Set("text", letter)
               .Set("key", one == '\n' ? "Enter" : letter)
               .Set("windowsVirtualKeyCode",
                    base::IsAsciiAlphaNumeric(one) || one == ' ' || one == '\n'
                        ? number
                        : 0));
      Tell("Input.dispatchKeyEvent",
           base::DictValue()
               .Set("type", "keyUp")
               .Set("key", one == '\n' ? "Enter" : letter));
    }
  }
  if (tasks_.front().what.FindBool("enter").value_or(false)) {
    Key("Enter");
  }
  Settle(-1, base::TimeTicks::Now());
}

void Mate::Key(const std::string& name) {
  int held = 0;
  std::vector<std::string> parts = base::SplitString(
      name, "+", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (parts.empty()) {
    return;
  }
  for (size_t i = 0; i + 1 < parts.size(); ++i) {
    held |= parts[i] == "Alt"     ? 1
            : parts[i] == "Ctrl"  ? 2
            : parts[i] == "Cmd"   ? 4
            : parts[i] == "Shift" ? 8
                                  : 0;
  }
  const std::string key = parts.back();
  auto known = kKeys.find(key);
  base::DictValue down;
  down.Set("modifiers", held);
  if (known != kKeys.end()) {
    down.Set("key", key == "Space" ? " " : key);
    down.Set("code", known->second.code);
    down.Set("windowsVirtualKeyCode", known->second.number);
    if (*known->second.text && !(held & 7)) {
      down.Set("text", known->second.text);
    }
  } else {
    down.Set("key", key);
    down.Set("windowsVirtualKeyCode",
             key.size() == 1 ? base::ToUpperASCII(key[0]) : 0);
    if (key.size() == 1 && !(held & 7)) {
      down.Set("text", key);
    }
  }
  base::DictValue up = down.Clone();
  up.Remove("text");
  Tell("Input.dispatchKeyEvent",
       std::move(down).Set("type", up.size() && known == kKeys.end() &&
                                            key.size() != 1
                                       ? "rawKeyDown"
                                       : "keyDown"));
  Tell("Input.dispatchKeyEvent", std::move(up).Set("type", "keyUp"));
}

void Mate::Settle(int last, base::TimeTicks since) {
  const base::TimeDelta spent = base::TimeTicks::Now() - since;
  const double wanted =
      std::clamp(tasks_.front().what.FindDouble("wait").value_or(0), 0.0, 20.0);
  if (spent > kLongest + base::Seconds(wanted)) {
    See(base::BindOnce(&Mate::Settled, weak_.GetWeakPtr()));
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<Mate> self, int last, base::TimeTicks since,
             double wanted) {
            if (!self) {
              return;
            }
            content::RenderFrameHost* frame =
                self->web_contents()->GetPrimaryMainFrame();
            const base::TimeDelta spent = base::TimeTicks::Now() - since;
            if (self->web_contents()->IsLoading() ||
                !frame->IsRenderFrameLive() || spent < base::Seconds(wanted)) {
              self->Settle(-1, since);
              return;
            }
            frame->ExecuteJavaScriptInIsolatedWorld(
                Code("return S.m;", "I", std::string()),
                base::BindOnce(
                    [](base::WeakPtr<Mate> self, int last,
                       base::TimeTicks since, base::Value value) {
                      if (!self) {
                        return;
                      }
                      const int now = value.GetIfInt().value_or(-1);
                      if (now >= 0 && now == last) {
                        self->See(base::BindOnce(&Mate::Settled,
                                                 self->weak_.GetWeakPtr()));
                      } else {
                        self->Settle(now, since);
                      }
                    },
                    self, last, since),
                kWorld);
          },
          weak_.GetWeakPtr(), last, since, wanted),
      kBeat);
}

void Mate::Settled(std::vector<std::string> lines) {
  std::multiset<std::string> old(before_.begin(), before_.end());
  base::ListValue fresh;
  size_t size = 0;
  int more = 0;
  for (const std::string& line : lines) {
    if (auto found = old.find(line); found != old.end()) {
      old.erase(found);
    } else if (size < kMostNew) {
      size += line.size();
      fresh.Append(line);
    } else {
      more++;
    }
  }
  base::DictValue result;
  result.Set("ok", true);
  result.Set("address", web_contents()->GetVisibleURL().spec());
  result.Set("title", web_contents()->GetTitle());
  result.Set("new", std::move(fresh));
  result.Set("gone", static_cast<int>(old.size()));
  if (more) {
    result.Set("more", more);
  }
  before_ = std::move(lines);
  Finish(std::move(result));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Mate);

}

bool EngineJoin(EngineTab tab, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  return found && (!on || !found->locked()) &&
         engine::Mate::Join(found->web_contents(), on);
}

void EngineLook(EngineTab tab, void* context, EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  engine::Mate* mate =
      found ? engine::Mate::Of(found->web_contents()) : nullptr;
  if (!mate) {
    done(context, {});
    return;
  }
  mate->Look(base::BindOnce(
      [](void* context, EngineTextDone done, const std::string& text) {
        done(context, engine::Text(text));
      },
      base::Unretained(context), base::Unretained(done)));
}

void EngineAct(EngineTab tab,
               EngineText what,
               void* context,
               EngineTextDone done) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  engine::Mate* mate =
      found ? engine::Mate::Of(found->web_contents()) : nullptr;
  std::optional<base::DictValue> parsed = base::JSONReader::ReadDict(
      engine::View(what), base::JSON_PARSE_RFC);
  if (!mate || !parsed) {
    const std::string why = mate ? "{\"error\":\"words\"}"
                                 : "{\"error\":\"not joined\"}";
    done(context, engine::Text(why));
    return;
  }
  mate->Act(*std::move(parsed),
            base::BindOnce(
                [](void* context, EngineTextDone done,
                   const std::string& text) {
                  done(context, engine::Text(text));
                },
                base::Unretained(context), base::Unretained(done)));
}
