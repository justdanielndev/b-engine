#include "engine/copies.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "content/public/common/isolated_world_ids.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "engine/fields.mojom.h"
#include "gin/converter.h"
#include "gin/function_template.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_autofill_state.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_form_control_element.h"
#include "third_party/blink/public/web/web_frame.h"
#include "third_party/blink/public/web/web_frame_widget.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_script_source.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/v8.h"

namespace engine {
namespace {

constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 3;
constexpr size_t kMostBoxes = 60;

constexpr char kDescribe[] = R"js(((say, hosts, token, save) => {
const SKIP = new Set(['script', 'style', 'link', 'meta', 'noscript',
    'template', 'img', 'svg', 'video', 'audio', 'canvas', 'object', 'embed',
    'picture', 'source', 'iframe', 'head', 'title']);
const FIELD = 'input,select,textarea,button';
const ids = new WeakMap(), all = new Map(), seen = new WeakSet(),
    secrets = new WeakSet();
let next = 1, last = '', timer = 0, cost = 5, shadows = new Map();
const id = e => {
  let n = ids.get(e);
  if (!n) ids.set(e, n = next++);
  all.set(n, new WeakRef(e));
  return n;
};
const secret = e => {
  if (e.type == 'password' ||
      /password|cc-|one-time/.test(e.autocomplete || '') ||
      /pass|pwd|secret|token|pin$|otp|cvc|cvv/i.test(e.name + ' ' + e.id)) {
    secrets.add(e);
  }
  return secrets.has(e);
};
const clear = e => {
  let all = 1;
  for (let at = e; at && all >= .5; at = up(at)) {
    all *= +getComputedStyle(at).opacity;
  }
  return all >= .5;
};
const told = e => e.localName == 'select' || e.localName == 'input' &&
    ['text', 'email', 'tel', 'search'].includes(e.type) && !secret(e);
const roots = () => {
  const list = [document];
  shadows = new Map();
  for (let at = 0; at < list.length && at < 400; at++) {
    for (const [host, root] of hosts(list[at])) {
      shadows.set(host, root);
      list.push(root);
    }
  }
  return list;
};
const under = e => shadows.has(e) ? shadows.get(e).childNodes :
    e.localName == 'slot' && e.assignedNodes().length ? e.assignedNodes() :
    e.childNodes;
const up = e => e.assignedSlot || e.parentElement ||
    (e.getRootNode() instanceof ShadowRoot ? e.getRootNode().host : null);
let long = new Map();
const isLong = e => {
  let is = long.get(e);
  if (is === undefined) long.set(e, is = e.textContent.length > 2000);
  return is;
};
const block = e => {
  for (let at = e; at; at = up(at)) if (at.localName == 'form') return at;
  if (e.form) return e.form;
  let best = e;
  for (let at = up(e), n = 0; at && at != document.body && n < 8;
       at = up(at), n++) {
    if (isLong(at)) break;
    best = at;
  }
  return best;
};
const describe = () => {
  let nodes = 0, words = 0;
  long = new Map();
  const left = scrollX, top = scrollY;
  const box = e => {
    const r = e.getBoundingClientRect();
    return [r.x + left, r.y + top, r.width, r.height].map(Math.round);
  };
  const shown = e => e.checkVisibility(
      {opacityProperty: true, visibilityProperty: true});
  const tree = e => {
    if (++nodes > 3000) return null;
    const tag = e.localName, one = {n: id(e), t: tag, b: box(e), a: {}, k: []};
    const field = e.matches(FIELD);
    if (field) secret(e);
    if (!shown(e) || field && !clear(e)) one.h = 1;
    for (const {name, value} of e.attributes) {
      if (value.length < 500 &&
          !/^(on.*|style|src.*|nonce|value|integrity|action|formaction|slot)$/i
               .test(name)) {
        one.a[name] = value;
      }
    }
    if (tag == 'form') one.a.action = e.getAttribute('action') || '';
    if (field) {
      if (e.disabled) one.d = 1;
      if (e.readOnly) one.r = 1;
      if (save && told(e)) one.v = e.value.slice(0, 500);
    }
    if (tag == 'select') {
      for (const o of [...e.options].slice(0, 300)) {
        one.k.push({n: id(o), t: 'option', b: [0, 0, 0, 0],
                    a: {value: o.value}, k: [o.text.slice(0, 100)]});
      }
      return one;
    }
    if (tag == 'textarea' || e.isContentEditable) return one;
    for (const child of under(e)) {
      if (child.nodeType == 3) {
        if (one.h) continue;
        const text = child.data.replace(/\s+/g, ' ');
        if (text.trim() && words < 20000) {
          words += text.length;
          one.k.push(text.slice(0, 2000));
        }
      } else if (child.nodeType == 1 && !SKIP.has(child.localName)) {
        const inner = tree(child);
        if (inner) one.k.push(inner);
      }
    }
    return one;
  };
  const blocks = new Set(), frames = [];
  let fields = 0;
  for (const root of roots()) {
    if (!seen.has(root)) {
      seen.add(root);
      watch(root);
    }
    for (const e of root.querySelectorAll('input,select,textarea')) {
      if (e.type == 'hidden') continue;
      fields++;
      blocks.add(block(e));
    }
    for (const e of root.querySelectorAll('iframe')) {
      const b = box(e);
      if (b[2] > 40 && b[3] > 20 && shown(e) && frames.length < 20) {
        frames.push({n: id(e), b, f: token(e)});
      }
    }
  }
  const list = [...blocks].filter(b => {
    for (let at = up(b); at; at = up(at)) if (blocks.has(at)) return false;
    return true;
  });
  let focus = document.activeElement;
  while (focus && shadows.has(focus) && shadows.get(focus).activeElement) {
    focus = shadows.get(focus).activeElement;
  }
  const page = document.documentElement;
  return {
    fields, frames, blocks: list.map(tree).filter(Boolean),
    focus: focus && focus.matches('input,select,textarea') ? id(focus) : 0,
    x: left, y: top, w: page?.scrollWidth || 0, h: page?.scrollHeight || 0,
    lang: page?.lang || '', title: document.title.slice(0, 300)
  };
};
const tell = () => {
  timer = 0;
  const from = performance.now(), text = JSON.stringify(describe());
  cost = performance.now() - from;
  if (text != last) say('drawn', last = text);
};
const soon = () => {
  if (!timer) timer = setTimeout(tell, Math.max(60, cost * 20));
};
const pick = e => e.composedPath()[0];
const give = (how, target, form) => {
  if (!save || !form) return;
  roots();
  const inside = [], look = e => {
    for (const child of under(e)) {
      if (child.nodeType != 1) continue;
      if (child.matches('input,select,textarea') &&
          !['hidden', 'file'].includes(child.type)) inside.push(child);
      look(child);
    }
  };
  look(form);
  const values = {};
  for (const e of inside) {
    values[id(e)] = ['checkbox', 'radio'].includes(e.type) ? e.checked :
                                                             e.value;
  }
  if (inside.some(e => e.value)) {
    tell();
    say('sent', JSON.stringify({how, form: id(form), target: id(target),
                                values}));
  }
};
const watch = root => {
  new MutationObserver(soon).observe(root, {
    childList: true, subtree: true, attributes: true, characterData: true
  });
  root.addEventListener('submit', e => {
    if (e.isTrusted) give('submit', e.submitter || e.target, e.target);
  }, true);
};
for (const name of ['input', 'change', 'focusin', 'focusout', 'load',
                    'transitionend', 'animationend']) {
  addEventListener(name, soon, true);
}
addEventListener('scroll', soon, {capture: true, passive: true});
addEventListener('resize', soon);
addEventListener('keydown', e => {
  const at = pick(e);
  if (e.isTrusted && e.key == 'Enter' && at.localName == 'input') {
    give('enter', at, block(at));
  }
}, true);
addEventListener('click', e => {
  const at = pick(e);
  const one = e.isTrusted && at.closest && at.closest(
      'button,[role=button],input[type=submit],input[type=button]');
  if (!one) return;
  const form = block(one);
  const sends = b => b.type == 'submit';
  if (sends(one) || form.localName != 'form' ||
      ![...form.elements].some(sends)) {
    give('click', one, form);
  }
}, true);
tell();
return {
  again: () => {
    last = '';
    tell();
  },
  field: n => {
    const e = all.get(n) && all.get(n).deref();
    if (!e || !e.isConnected || e.disabled || e.readOnly || !e.checkVisibility(
            {opacityProperty: true, visibilityProperty: true}) || !clear(e)) {
      return null;
    }
    const r = e.getBoundingClientRect(), x = r.x + r.width / 2,
          y = r.y + r.height / 2;
    if (r.width < 8 || r.height < 8 || x + scrollX < 0 || y + scrollY < 0) {
      return null;
    }
    if (x < 0 || y < 0 || x >= innerWidth || y >= innerHeight) return e;
    const hit = e.getRootNode().elementFromPoint(x, y);
    return hit && (hit === e || e.contains(hit) ||
                   [...(e.labels || [])].some(l => l.contains(hit))) ? e : null;
  }
};
}))js";

constexpr char kCopy[] = R"js(((say, hosts, paint) => {
const PLAIN = new Set(['form', 'fieldset', 'legend', 'label', 'input',
    'select', 'option', 'textarea', 'button', 'a', 'p', 'span', 'section',
    'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'li', 'table', 'tbody',
    'thead', 'tr', 'td', 'th', 'main', 'header', 'footer', 'article', 'nav',
    'b', 'strong', 'em', 'small', 'i', 'iframe']);
const made = new Map(), mine = new WeakSet(), number = new WeakMap(),
    given = new Map(), wore = new Map();
let quiet = 0, drew = false, still = 0, sheets = null;
const silently = what => {
  quiet++;
  try { return what(); } finally { quiet--; }
};
const checks = e => ['checkbox', 'radio'].includes(e.type);
const now = e => checks(e) ? e.checked : e.value;
const set = (e, value) => {
  given.set(number.get(e), value);
  if (now(e) !== value) {
    if (checks(e)) e.checked = value; else e.value = value;
  }
};
const wear = (n, e, next) => {
  const old = wore.get(n) || {};
  for (const name in old) if (!(name in next)) e.removeAttribute(name);
  for (const name in next) {
    if (old[name] !== next[name]) {
      try { e.setAttribute(name, next[name]); } catch (x) {}
    }
  }
  wore.set(n, next);
};
const place = (e, b, x, y, hidden) => {
  e.style.cssText = 'position:absolute;margin:0;padding:0;border:0;' +
      'outline:0;box-sizing:border-box;background:transparent;' +
      'color:transparent;caret-color:transparent;text-shadow:none;' +
      'white-space:nowrap;list-style:none;' +
      `left:${b[0] - x}px;top:${b[1] - y}px;width:${b[2]}px;` +
      `height:${b[3]}px;` + (hidden ? 'display:none' : '');
};
const settle = (parent, list) => {
  let at = [...parent.childNodes].find(c => mine.has(c)) || null;
  const after = () => {
    do at = at && at.nextSibling; while (at && !mine.has(at));
  };
  for (const one of list) {
    if (one === at) after(); else parent.insertBefore(one, at);
  }
  while (at) {
    const gone = at;
    after();
    gone.remove();
  }
};
const build = (one, x, y, live) => {
  live.add(one.n);
  const tag = PLAIN.has(one.t) ? one.t : 'div';
  let e = made.get(one.n);
  if (!e || e.localName != tag) {
    if (e) e.remove();
    e = document.createElement(tag);
    made.set(one.n, e);
    mine.add(e);
    number.set(e, one.n);
    wore.delete(one.n);
  }
  wear(one.n, e, one.a);
  if (tag != 'option') place(e, one.b, x, y, one.h);
  if ('disabled' in e) e.disabled = !!one.d;
  if ('readOnly' in e) e.readOnly = !!one.r;
  const texts = [...e.childNodes].filter(c => c.nodeType == 3 && mine.has(c));
  settle(e, one.k.map(k => {
    if (typeof k != 'string') return build(k, one.b[0], one.b[1], live);
    const t = texts.shift() || document.createTextNode('');
    mine.add(t);
    if (t.data != k) t.data = k;
    return t;
  }));
  if (e.matches('input,select,textarea')) {
    if (!given.has(one.n)) given.set(one.n, now(e));
    if (one.v !== undefined) set(e, one.v);
  }
  return e;
};
const show = text => silently(() => {
  const sheet = JSON.parse(text), page = document.documentElement;
  const live = new Set();
  page.style.cssText =
      `width:${sheet.w}px;height:${sheet.h}px;background:transparent`;
  document.body.style.cssText = 'margin:0;background:transparent';
  if (sheet.lang) page.lang = sheet.lang;
  if (sheet.title && document.title != sheet.title) {
    document.title = sheet.title;
  }
  if (sheet.path && sheet.path != location.href) {
    try { history.replaceState(null, '', sheet.path); } catch (x) {}
  }
  if (!sheets) {
    sheets = document.createElement('div');
    sheets.setAttribute('aria-hidden', 'true');
    mine.add(sheets);
    document.body.prepend(sheets);
  }
  settle(sheets, sheet.blocks.map(b => build(b, 0, 0, live)).concat(
      sheet.frames.map(f => build(
          {n: f.n + ':' + f.d, t: 'iframe', b: f.b, k: [],
           a: {name: 'part' + f.n, src: f.src}}, 0, 0, live))));
  for (const [n, e] of made) {
    if (!live.has(n)) {
      made.delete(n);
      given.delete(n);
      wore.delete(n);
    }
  }
  scrollTo(sheet.x, sheet.y);
  const e = made.get(sheet.focus), has = document.activeElement;
  if (e && has !== e && (mine.has(has) || has === document.body)) {
    e.focus({preventScroll: true});
  }
  if (!e && mine.has(has) && has !== document.body) has.blur();
});
const look = () => {
  if (quiet) return;
  for (const [n, e] of made) {
    if (e.matches('input,select,textarea') && now(e) !== given.get(n)) {
      given.set(n, now(e));
      if (!checks(e)) say('filled', JSON.stringify([n, now(e)]));
    }
  }
};
const echo = text => silently(() => {
  const what = JSON.parse(text);
  for (const n in what.values) {
    const e = made.get(+n);
    if (e) set(e, what.values[n]);
  }
  const form = made.get(what.form), target = made.get(what.target);
  if (what.how == 'click' && target) target.click();
  if (what.how == 'enter' && target) {
    for (const type of ['keydown', 'keypress', 'keyup']) {
      target.dispatchEvent(new KeyboardEvent(type, {
        key: 'Enter', code: 'Enter', keyCode: 13, which: 13, bubbles: true,
        composed: true, cancelable: true
      }));
    }
  }
  if (what.how == 'submit' && form && form.localName == 'form') {
    form.noValidate = true;
    form.requestSubmit();
  }
});
const drawn = () => {
  const boxes = [];
  let count = 0;
  const gather = e => {
    if (++count > 800) return;
    const r = e.getBoundingClientRect();
    if (r.width > 1 && r.height > 1 &&
        r.width * r.height < .5 * innerWidth * innerHeight &&
        e.checkVisibility({opacityProperty: true, visibilityProperty: true})) {
      boxes.push(e);
    }
    for (const child of e.children) gather(child);
    for (const [host, root] of hosts(e, true)) {
      for (const child of root.children) gather(child);
    }
  };
  const find = e => {
    for (const child of e.children) {
      if (mine.has(child)) find(child);
      else if (!['head', 'script', 'style', 'link'].includes(child.localName)) {
        gather(child);
      }
    }
  };
  find(document.body);
  for (const child of document.documentElement.children) {
    if (child !== document.body && child.localName != 'head') gather(child);
  }
  if (boxes.length || drew) paint(boxes);
  drew = boxes.length > 0;
  still = drew ? 40 : still - 1;
};
const beat = () => {
  drawn();
  if (still > 0) setTimeout(beat, 150); else still = 0;
};
const wake = () => {
  if (still <= 0) {
    still = 40;
    setTimeout(beat, 30);
  }
};
for (const name of ['input', 'change', 'keyup']) {
  addEventListener(name, look, true);
}
addEventListener('submit', e => e.preventDefault());
addEventListener('click', e => {
  const link = e.composedPath().find(x => x.localName == 'a');
  if (link && mine.has(link)) e.preventDefault();
});
new MutationObserver(wake).observe(document, {
  childList: true, subtree: true, attributes: true
});
wake();
return {show, echo};
}))js";

class Copies : public content::RenderFrameObserver,
               public content::RenderFrameObserverTracker<Copies>,
               public mojom::Copies {
 public:
  explicit Copies(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<Copies>(frame) {
    frame->GetAssociatedInterfaceRegistry()->AddInterface<mojom::Copies>(
        base::BindRepeating(&Copies::Bind, base::Unretained(this)));
  }

  void Draw() {
    if (sheet_) {
      if (blink::WebFrameWidget* widget = web()->LocalRoot()->FrameWidget()) {
        widget->SetFocus(true);
      }
      Run(kCopy, true, false);
      Call("show", *sheet_);
    }
  }

 private:
  void Bind(mojo::PendingAssociatedReceiver<mojom::Copies> receiver) {
    receivers_.Add(this, std::move(receiver));
  }

  void OnDestruct() override { delete this; }

  void DidCreateNewDocument() override {
    script_.Reset();
    teller_.reset();
    sheet_.reset();
    if (next_teller_.is_valid()) {
      teller_.Bind(std::move(next_teller_));
      sheet_ = std::exchange(next_sheet_, std::nullopt);
    }
  }

  void WillReleaseScriptContext(v8::Local<v8::Context> context,
                                int32_t world) override {
    if (world == kWorld) {
      script_.Reset();
    }
  }

  void Watch(mojo::PendingAssociatedRemote<mojom::Sheet> teller,
             bool save) override {
    teller_.reset();
    teller_.Bind(std::move(teller));
    if (script_.IsEmpty()) {
      Run(kDescribe, false, save);
    } else {
      Call("again", std::string());
    }
  }

  void Begin(mojo::PendingAssociatedRemote<mojom::Sheet> teller,
             const std::string& sheet) override {
    next_teller_ = std::move(teller);
    next_sheet_ = sheet;
  }

  void Show(const std::string& sheet) override {
    if (sheet_) {
      sheet_ = sheet;
      Call("show", sheet);
    }
  }

  void Echo(const std::string& what) override {
    if (sheet_) {
      Call("echo", what);
    }
  }

  void Fill(int32_t field, const std::string& value) override {
    v8::Isolate* isolate = web()->GetAgentGroupScheduler()->Isolate();
    v8::HandleScope handles(isolate);
    v8::Local<v8::Value> found =
        CallWith("field", v8::Integer::New(isolate, field));
    if (found.IsEmpty() || !found->IsObject()) {
      return;
    }
    const blink::WebElement element =
        blink::WebElement::FromV8Value(isolate, found);
    if (element.IsNull() || !element.IsFormControlElement()) {
      return;
    }
    element.To<blink::WebFormControlElement>().SetAutofillValue(
        blink::WebString::FromUtf8(value), blink::WebAutofillState::kNotFilled);
  }

  blink::WebLocalFrame* web() { return render_frame()->GetWebFrame(); }

  void Run(std::string_view code, bool pane, bool save) {
    v8::Isolate* isolate = web()->GetAgentGroupScheduler()->Isolate();
    v8::HandleScope handles(isolate);
    v8::Local<v8::Value> made =
        web()->ExecuteScriptInIsolatedWorldAndReturnValue(
            kWorld, blink::WebScriptSource(blink::WebString::FromUtf8(code)),
            blink::BackForwardCacheAware::kAllow);
    v8::Local<v8::Context> context =
        web()->GetScriptContextFromWorldId(isolate, kWorld);
    if (made.IsEmpty() || !made->IsFunction() || context.IsEmpty()) {
      return;
    }
    v8::Context::Scope scope(context);
    v8::MicrotasksScope tasks(context,
                              v8::MicrotasksScope::kDoNotRunMicrotasks);
    v8::Local<v8::Value> with[] = {
        Function(context, base::BindRepeating(&Copies::Say,
                                              weak_.GetWeakPtr())),
        Function(context, base::BindRepeating(&Copies::Hosts)),
        pane ? Function(context, base::BindRepeating(&Copies::Paint,
                                                     weak_.GetWeakPtr()))
             : Function(context, base::BindRepeating(&Copies::Token)),
        v8::Boolean::New(isolate, save)};
    v8::Local<v8::Value> script;
    if (web()
            ->CallFunctionEvenIfScriptDisabled(made.As<v8::Function>(),
                                               context->Global(), 4, with)
            .ToLocal(&script) &&
        script->IsObject()) {
      script_.Reset(isolate, script.As<v8::Object>());
    }
  }

  template <typename Callback>
  static v8::Local<v8::Value> Function(v8::Local<v8::Context> context,
                                       Callback callback) {
    return gin::CreateFunctionTemplate(v8::Isolate::GetCurrent(),
                                       std::move(callback))
        ->GetFunction(context)
        .ToLocalChecked();
  }

  void Call(std::string_view name, const std::string& text) {
    v8::Isolate* isolate = web()->GetAgentGroupScheduler()->Isolate();
    v8::HandleScope handles(isolate);
    CallWith(name, gin::StringToV8(isolate, text));
  }

  v8::Local<v8::Value> CallWith(std::string_view name,
                                v8::Local<v8::Value> with) {
    v8::Isolate* isolate = web()->GetAgentGroupScheduler()->Isolate();
    v8::EscapableHandleScope handles(isolate);
    v8::Local<v8::Context> context =
        web()->GetScriptContextFromWorldId(isolate, kWorld);
    if (script_.IsEmpty() || context.IsEmpty()) {
      return {};
    }
    v8::Context::Scope scope(context);
    v8::MicrotasksScope tasks(context,
                              v8::MicrotasksScope::kDoNotRunMicrotasks);
    v8::Local<v8::Object> script = script_.Get(isolate);
    v8::Local<v8::Value> one;
    v8::Local<v8::Value> answer;
    if (!script->Get(context, gin::StringToV8(isolate, name)).ToLocal(&one) ||
        !one->IsFunction() ||
        !web()
             ->CallFunctionEvenIfScriptDisabled(one.As<v8::Function>(), script,
                                                1, &with)
             .ToLocal(&answer)) {
      return {};
    }
    return handles.Escape(answer);
  }

  void Say(const std::string& kind, const std::string& text) {
    if (!teller_.is_bound()) {
      return;
    }
    if (kind == "drawn") {
      teller_->Drawn(text);
    } else if (kind == "sent") {
      teller_->Sent(text);
    } else if (kind == "filled") {
      teller_->Filled(text);
    }
  }

  static v8::Local<v8::Value> Hosts(gin::Arguments* args) {
    v8::Isolate* isolate = args->isolate();
    v8::Local<v8::Context> context = isolate->GetCurrentContext();
    v8::Local<v8::Value> given;
    std::vector<v8::Local<v8::Value>> list;
    bool itself = false;
    if (args->GetNext(&given)) {
      args->GetNext(&itself);
      const blink::WebNode node = blink::WebNode::FromV8Value(isolate, given);
      std::vector<blink::WebElement> all;
      if (!node.IsNull()) {
        if (itself && node.IsElementNode()) {
          all.push_back(node.To<blink::WebElement>());
        } else {
          all = node.QuerySelectorAll(blink::WebString::FromAscii("*"));
        }
      }
      for (blink::WebElement& one : all) {
        blink::WebNode root = one.OpenOrClosedShadowRoot();
        if (!root.IsNull()) {
          v8::Local<v8::Value> pair[] = {one.ToV8Value(isolate),
                                         root.ToV8Value(isolate)};
          list.push_back(v8::Array::New(isolate, pair, 2));
        }
      }
    }
    return v8::Array::New(isolate, list.data(), list.size());
  }

  static std::string Token(v8::Isolate* isolate, v8::Local<v8::Value> given) {
    const blink::WebElement element =
        blink::WebElement::FromV8Value(isolate, given);
    const blink::WebFrame* inner =
        element.IsNull() ? nullptr
                         : blink::WebFrame::FromFrameOwnerElement(element);
    return inner ? base::StrCat({inner->IsWebLocalFrame() ? "L" : "R",
                                 inner->GetFrameToken().ToString()})
                 : std::string();
  }

  void Paint(v8::Isolate* isolate,
             const std::vector<v8::Local<v8::Value>>& given) {
    blink::WebFrameWidget* widget = web()->LocalRoot()->FrameWidget();
    if (!teller_.is_bound() || !widget) {
      return;
    }
    std::vector<gfx::Rect> boxes;
    for (const v8::Local<v8::Value>& one : given) {
      const blink::WebElement element =
          blink::WebElement::FromV8Value(isolate, one);
      if (element.IsNull() || boxes.size() >= kMostBoxes) {
        continue;
      }
      const gfx::Rect box =
          widget->BlinkSpaceToEnclosedDIPs(element.BoundsInWidget());
      const bool inside = std::ranges::any_of(
          boxes, [&box](const gfx::Rect& each) { return each.Contains(box); });
      if (!box.IsEmpty() && !inside) {
        boxes.push_back(box);
      }
    }
    teller_->Painted(boxes);
  }

  v8::Global<v8::Object> script_;
  mojo::AssociatedReceiverSet<mojom::Copies> receivers_;
  mojo::AssociatedRemote<mojom::Sheet> teller_;
  mojo::PendingAssociatedRemote<mojom::Sheet> next_teller_;
  std::optional<std::string> sheet_;
  std::optional<std::string> next_sheet_;
  base::WeakPtrFactory<Copies> weak_{this};
};

}

void AddCopies(content::RenderFrame* frame) {
  new Copies(frame);
}

void DrawCopies(content::RenderFrame* frame) {
  if (Copies* copies = Copies::Get(frame)) {
    copies->Draw();
  }
}

}
