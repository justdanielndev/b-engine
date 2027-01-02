#include "engine/mate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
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
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/isolated_world_ids.h"
#include "engine/addons.h"
#include "engine/host.h"
#include "engine/shield.h"
#include "engine/tab.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr int kWorld = content::ISOLATED_WORLD_ID_CONTENT_END + 2;
constexpr size_t kMostFrames = 26;
constexpr size_t kMostNew = 6000;
constexpr size_t kLongestTitle = 200;
constexpr size_t kMostWords = 1 << 20;
constexpr base::TimeDelta kLate = base::Seconds(90);
constexpr base::TimeDelta kQuiet = base::Milliseconds(1500);
constexpr base::TimeDelta kPatience = base::Seconds(10);
constexpr base::TimeDelta kLongest = base::Seconds(5);
constexpr base::TimeDelta kBeat = base::Milliseconds(120);

constexpr char kStart[] = R"(
const S=self.S||=(()=>{const s={n:0,m:0,of:new WeakMap,el:new Map};
new MutationObserver(()=>s.m++).observe(document,{subtree:true,childList:true,attributes:true,characterData:true});return s})();
const secret=e=>e.type==='password'||/(^|\s)(cc-|current-password|new-password|one-time-code)/.test(e.getAttribute?.('autocomplete')||'')||/^(cvc|cvv|card.?number|cc.?num)/i.test(e.name||'');
const plain=s=>(s||'').replace(/(?![\u200c\u200d])\p{Cf}|[\ufe00-\ufe0e\u{e0100}-\u{e01ef}\u115f\u1160\u3164\uffa0]/gu,'').replace(/\s+/g,' ');
const calm=s=>s.replace(/[\[\uff3b]/g,'(').replace(/[\]\uff3d]/g,')').replace(/[\x22\uff02]/g,'\u201d');
const clip=(s,n)=>{s=calm(plain(s)).trim();return s.length>n?s.slice(0,n)+'\u2026':s};
)";

constexpr char kLook[] = R"(
const up=n=>{if(n.assignedSlot)return n.assignedSlot;const p=n.parentNode;return !p||p.nodeType===9?null:p.nodeType===11?p.host||null:p};
const tones=new Map;let pen;
const tone=s=>{let v=tones.get(s);if(v)return v;const m=/^rgba?\(([^)]+)\)$/.exec(s);if(m){const q=m[1].split(/[ ,\/]+/).map(Number);v=[q[0],q[1],q[2],q[3]??1]}
else{pen||=new OffscreenCanvas(1,1).getContext('2d',{willReadFrequently:true});pen.clearRect(0,0,1,1);pen.fillStyle='#000';pen.fillStyle=s;pen.fillRect(0,0,1,1);const d=pen.getImageData(0,0,1,1).data;v=[d[0],d[1],d[2],d[3]/255]}
tones.set(s,v);return v};
const stops=s=>[...s.matchAll(/(?:rgba?|color|oklch|oklab|lab|lch|hsla?)\([^()]*\)/g)].slice(0,12).map(m=>tone(m[0]));
const mix=(a,b)=>[0,1,2].map(i=>a[i]*a[3]+b[i]*(1-a[3]));
const bright=c=>{const f=x=>{x/=255;return x<=.04045?x/12.92:((x+.055)/1.055)**2.4};return .2126*f(c[0])+.7152*f(c[1])+.0722*f(c[2])};
const apart=(a,b)=>{const x=bright(a),y=bright(b);return(Math.max(x,y)+.05)/(Math.min(x,y)+.05)>=1.2||[0,1,2].some(i=>Math.abs(a[i]-b[i])>=60)};
const blends={multiply:(a,b)=>a*b/255,screen:(a,b)=>255-(255-a)*(255-b)/255,darken:Math.min,lighten:Math.max};
const cut=(a,b)=>!a?b:!b?a:{l:Math.max(a.l,b.l),t:Math.max(a.t,b.t),r:Math.min(a.r,b.r),b:Math.min(a.b,b.b)};
const box=r=>({l:r.left,t:r.top,r:r.right,b:r.bottom}),none={l:0,t:0,r:0,b:0};
const D=document.scrollingElement||document.documentElement,rtl=getComputedStyle(D).direction==='rtl';
const reach={l:(rtl?Math.min(0,D.clientWidth-D.scrollWidth):0)-scrollX,t:-scrollY,r:(rtl?D.clientWidth:D.scrollWidth)-scrollX,b:D.scrollHeight-scrollY},pane={l:0,t:0,r:innerWidth,b:innerHeight};
const part=(v,n)=>v.endsWith('%')?parseFloat(v)*n/100:parseFloat(v)||0;
const shape=(s,r)=>{const m=/^(inset|circle|ellipse|polygon|rect|xywh)\((.*)\)/.exec(s);if(!m)return null;const w=r.width,h=r.height,a=m[2];
if(m[1]==='inset'){const q=a.split(' round ')[0].trim().split(/\s+/),t=q[0],x=q[1]??t,b=q[2]??t,l=q[3]??x;return{l:r.left+part(l,w),t:r.top+part(t,h),r:r.right-part(x,w),b:r.bottom-part(b,h)}}
if(m[1]==='circle'||m[1]==='ellipse'){const q=a.split(' at ')[0].trim().split(/\s+/);return/^[\d.]/.test(q[0])&&part(q[0],Math.min(w,h))<3?none:null}
if(m[1]==='polygon'){const q=a.replace(/^(nonzero|evenodd),\s*/,'').split(',').map(p=>p.trim().split(/\s+/));if(a.includes('calc'))return null;const x=q.map(p=>part(p[0],w)),y=q.map(p=>part(p[1]||'0',h));return{l:r.left+Math.min(...x),t:r.top+Math.min(...y),r:r.left+Math.max(...x),b:r.top+Math.max(...y)}}return null};
let base,known;
const about=e=>{let c=known.get(e);if(c)return c;const p=up(e),u=p?about(p):{op:1,bgs:[base]},s=getComputedStyle(e),flat=s.display==='contents';
c={s,p,dead:!!(u.dead||u.shut||s.display==='none'||(!flat&&!e.checkVisibility())||(p?.tagName==='DETAILS'&&!p.open&&e!==[...p.children].find(x=>x.tagName==='SUMMARY'))),op:u.op,bgs:u.bgs,clip:u.clip,hard:u.hard,abs:u.abs,far:u.far,fix:u.fix,pin:u.pin,roll:u.roll,blend:u.blend};known.set(e,c);if(c.dead||flat)return c;
c.op*=+s.opacity;c.shut=s.contentVisibility==='hidden'||(e.tagName==='DETAILS'&&!e.open);if(s.mixBlendMode!=='normal')c.blend=s.mixBlendMode;
const f=s.filter;if(f!=='none'){const o=/opacity\(([\d.]+)\)/.exec(f);if(o)c.op*=+o[1];if(/contrast\(0(\.0\d*)?\)/.test(f)||+(/blur\(([\d.]+)px/.exec(f)?.[1]||0)>=8)c.op=0}
if(s.maskImage!=='none'&&!s.maskImage.includes('url(')){const q=stops(s.maskImage);if(q.length&&q.every(x=>x[3]<.1))c.op=0}
const at=s.position,moved=s.transform!=='none'||f!=='none'||s.perspective!=='none'||s.scale!=='none'||s.rotate!=='none'||s.translate!=='none';let own=at==='fixed'?u.far:at==='absolute'?u.abs:u.clip,r;
if(at==='fixed'){c.pin=true;c.fix=true;c.roll=false}else if(at==='sticky')c.fix=true;
const ox=s.overflowX,oy=s.overflowY;if((ox!=='visible'||oy!=='visible')&&s.display!=='inline'&&e!==document.body&&e!==document.documentElement&&e.tagName!=='TEXTAREA'&&e.tagName!=='INPUT'){r=e.getBoundingClientRect();
const roll=/auto|scroll/,rx=roll.test(ox),ry=roll.test(oy),me=box(r);if(rx||ry){const seen=cut(own,me);if(seen.r-seen.l<8||seen.b-seen.t<8)own=none;else{c.roll=true;const x=s.direction==='rtl'?r.right-e.scrollWidth-e.scrollLeft:r.left-e.scrollLeft,y=r.top-e.scrollTop;
own=cut({l:rx?-1e9:own?.l??-1e9,r:rx?1e9:own?.r??1e9,t:ry?-1e9:own?.t??-1e9,b:ry?1e9:own?.b??1e9},{l:rx?x:r.left,r:rx?x+Math.max(e.scrollWidth,r.width):r.right,t:ry?y:r.top,b:ry?y+Math.max(e.scrollHeight,r.height):r.bottom})}}
else own=cut(own,{l:ox==='visible'?-1e9:r.left,r:ox==='visible'?1e9:r.right,t:oy==='visible'?-1e9:r.top,b:oy==='visible'?1e9:r.bottom})}
if(s.clip!=='auto'&&(at==='absolute'||at==='fixed')){r||=e.getBoundingClientRect();const q=/rect\((.*)\)/.exec(s.clip)?.[1].split(/[ ,]+/);if(q)c.hard=cut(c.hard,{t:q[0]==='auto'?-1e9:r.top+parseFloat(q[0]),r:q[1]==='auto'?1e9:r.left+parseFloat(q[1]),b:q[2]==='auto'?1e9:r.top+parseFloat(q[2]),l:q[3]==='auto'?-1e9:r.left+parseFloat(q[3])})}
if(s.clipPath!=='none'){r||=e.getBoundingClientRect();const q=shape(s.clipPath,r);if(q)c.hard=cut(c.hard,q)}
c.clip=own;if(at!=='static'||moved)c.abs=own;if(moved)c.far=own;
const g=tone(s.backgroundColor),im=s.backgroundImage;c.cloth=/text/.test(s.backgroundClip||s.webkitBackgroundClip||'');let b=c.bgs;
if(!c.cloth){if(g[3]>=.95)b=[g.slice(0,3)];else if(g[3]>0&&b)b=b.map(x=>mix(g,x));if(im!=='none'){if(/url\(|image-set|paint\(|element\(/.test(im))b=null;else{const q=stops(im);if(q.length&&b)b=q.flatMap(x=>b.slice(0,6).map(y=>mix(x,y)))}}c.bgs=b}
return c};
const inks=c=>{if(c.inks)return c.inks;const s=c.s,o=[];if(s.visibility==='visible'&&c.op>=.1){const add=k=>{const a=k[3]*c.op;if(a>=.08)o.push([k[0],k[1],k[2],a])};add(tone(s.webkitTextFillColor||s.color));if(parseFloat(s.webkitTextStrokeWidth)>0)add(tone(s.webkitTextStrokeColor));if(s.textShadow!=='none')stops(s.textShadow).forEach(add);if(c.cloth){if(/url\(/.test(s.backgroundImage))o.push(null);else stops(s.backgroundImage).forEach(add);add(tone(s.backgroundColor))}}return c.inks=o};
const reads=(c,bgs)=>{const k=inks(c),f=blends[c.blend];return k.length>0&&(!bgs||k.some(i=>!i||bgs.some(b=>apart(mix(f?[f(i[0],b[0]),f(i[1],b[1]),f(i[2],b[2]),i[3]]:i,b),b))))};
let sheets,panes;
const gather=()=>{sheets=[];panes=[];const go=n=>{for(const e of n.children){const c=about(e);if(c.dead)continue;const t=e.tagName;if(/^(IFRAME|FRAME|OBJECT)$/.test(t)&&e.contentWindow)panes.push(e);
if(c.op>=.1&&c.s.display!=='contents'){const s=c.s,g=tone(s.backgroundColor),im=s.backgroundImage,art=/^(IMG|VIDEO|CANVAS|IFRAME|svg)$/.test(t)&&(t!=='IMG'||(e.complete&&e.naturalWidth>0));
if(s.visibility==='visible'&&(art||g[3]>=.2||(im!=='none'&&!c.cloth))){const r=cut(cut(box(e.getBoundingClientRect()),c.hard),c.p?about(c.p).clip:null);if(r.r-r.l>=4&&r.b-r.t>=4)sheets.push({e,r,solid:t==='IMG'||t==='VIDEO'||g[3]*c.op>=.9,bgs:art||/url\(/.test(im)?null:im!=='none'?stops(im).map(x=>mix(x,g[3]>=.2?g:base)):[mix(g,base)],fix:c.fix,full:c.pin&&r.l<=innerWidth*.03&&r.t<=innerHeight*.03&&r.r>=innerWidth*.97&&r.b>=innerHeight*.97})}
if(s.position!=='static')for(const w of['::before','::after']){const q=getComputedStyle(e,w);if(q.content==='none'||q.content==='normal'||!/absolute|fixed/.test(q.position)||+q.opacity<.9||q.visibility!=='visible')continue;const h=tone(q.backgroundColor);if(h[3]<.9)continue;const r=e.getBoundingClientRect(),x=r.left+e.clientLeft+(parseFloat(q.left)||0),y=r.top+e.clientTop+(parseFloat(q.top)||0);sheets.push({e,part:w,z:q.zIndex==='auto'?0:+q.zIndex,r:cut({l:x,t:y,r:x+(parseFloat(q.width)||0),b:y+(parseFloat(q.height)||0)},c.clip),solid:true,bgs:[h.slice(0,3)],fix:c.fix})}}
if(e.shadowRoot)go(e.shadowRoot);go(e)}};go(document)};
const level=p=>{let v=-.5;for(const n of p){const s=about(n).s,z=s.zIndex;if(z!=='auto'&&(s.position!=='static'||/flex|grid/.test(about(n).p?about(about(n).p).s.display:'')))return +z;if(+s.opacity<1||s.transform!=='none'||s.filter!=='none'||s.isolation==='isolate'||s.mixBlendMode!=='normal')return 0;if(s.position!=='static')v=0}return v};
const above=(p,e,n)=>{const a=[],b=[];for(let x=e;x;x=about(x).p)a.push(x);let x=p.e;while(x&&!a.includes(x)){b.unshift(x);x=about(x).p}const i=a.indexOf(x);if(i<0)return false;const w=a.slice(0,i).reverse(),lw=level(w);let lb=level(b);if(p.part){lb=b.length&&lb!==-.5?lb:p.z}if(lb!==lw)return lb>lw;
if(p.part&&!b.length)return p.part==='::after';const m=w[0]||n;return b[0]?!!(m.compareDocumentPosition(b[0])&4):false};
const edge=c=>c.pin?pane:c.roll?null:reach;
const holds=(a,b)=>a.l<=b.l+1&&a.t<=b.t+1&&a.r>=b.r-1&&a.b>=b.b-1;
const sight=(e,c,q,n,ink)=>{const room=cut(cut(c.clip,c.hard),edge(c)),w=q.r-q.l,h=q.b-q.t;if(ink?h<5||w<=0:w<4||h<4)return false;const v=cut(room,q);if(v.r-v.l<Math.min(3,w*.5)||v.b-v.t<Math.max(3,h*.35))return false;
if(!sheets)gather();const x=(v.l+v.r)/2,y=(v.t+v.b)/2;let bgs=c.bgs;for(const p of sheets){const r=p.r;if(x<r.l||x>r.r||y<r.t||y>r.b)continue;if(p.e===e&&!p.part)continue;let up_=false;if(!p.part)for(let a=c.p;a;a=about(a).p)if(a===p.e){up_=true;break}if(up_)continue;
if(above(p,e,n)){if(p.solid&&(!p.fix||c.fix||p.full)&&holds(r,v))return false}else if(!p.part||p.e!==e)bgs=p.bgs}
return !ink||reads(c,bgs)};
const dull=/^(SCRIPT|STYLE|TEMPLATE|NOSCRIPT|HEAD|LINK|META|SELECT|OPTION|TEXTAREA|TITLE)$/i;
const words=(n,e)=>{const d=n.data;if(!d.trim())return d?' ':'';const c=about(e);if(c.dead||c.shut||!inks(c).length)return'';const r=document.createRange();r.selectNodeContents(n);const q=[...r.getClientRects()].map(box);if(!q.length)return'';const g=q.slice(0,300).map(x=>sight(e,c,x,n,true));if(!g.includes(true))return'';if(!g.includes(false)&&q.every(x=>holds(cut(cut(c.clip,c.hard),edge(c)),{l:x.l+2,r:x.r-2,t:x.t+(x.b-x.t)*.3,b:x.b-(x.b-x.t)*.3})))return d;
let o='',i=0,k=0;for(const w of d.match(/\s+|\S{1,12}/g)){if(!w.trim())o+=' ';else if(k++<3000){r.setStart(n,i);r.setEnd(n,i+w.length);if([...r.getClientRects()].some(x=>sight(e,c,box(x),n,true)))o+=w}i+=w.length}return o};
const each=(e,f)=>{for(const x of (e.shadowRoot||e).childNodes)if(x.tagName==='SLOT')for(const y of x.assignedNodes().length?x.assignedNodes():x.childNodes)f(y);else f(x)};
const says=(e,n=400)=>{let o='';const go=x=>{if(o.length>n)return;if(x.nodeType===3){const p=up(x);if(p)o+=words(x,p);return}if(x.nodeType!==1||dull.test(x.tagName)||about(x).dead)return;const b=!/^(inline|contents|ruby)/.test(about(x).s.display)||x.tagName==='BR';if(b)o+=' ';each(x,go);if(b)o+=' '};each(e,go);return plain(o).trim()};
const shown=e=>{const c=about(e);return!c.dead&&c.op>=.1&&c.s.visibility==='visible'&&[...e.getClientRects()].some(r=>sight(e,{...c,clip:c.p?about(c.p).clip:null},box(r),e,false))};
const id=e=>{let i=S.of.get(e);if(!i){i=P+ ++S.n;S.of.set(e,i);S.el.set(i,new WeakRef(e))}return i};
const by=e=>(e.getAttribute('aria-labelledby')||'').split(/\s+/).filter(Boolean).map(i=>e.getRootNode().getElementById?.(i)).filter(Boolean).map(x=>says(x)).join(' ');
const tags=e=>[...(e.labels||[])].map(l=>says(l)).join(' ').trim();
const name=e=>{const f=/^(INPUT|SELECT|TEXTAREA)$/.test(e.tagName);return clip((f?/^(submit|button|reset)$/.test(e.type)?e.value:tags(e):says(e))||by(e),90)||clip(e.getAttribute('aria-label')||e.getAttribute('alt')||e.querySelector?.('img[alt]')?.alt||e.getAttribute('placeholder')||e.getAttribute('title')||e.querySelector?.('svg title')?.textContent||e.getAttribute('name')||'',60)};
const ROLE=/^(button|link|checkbox|radio|switch|tab|menuitem|menuitemcheckbox|menuitemradio|option|combobox|textbox|searchbox|slider|spinbutton|treeitem)$/;
const kind=e=>{const r=e.getAttribute('role');if(r&&ROLE.test(r))return r;const t=e.tagName;if(t==='A')return e.hasAttribute('href')?'link':'';if(t==='BUTTON'||t==='SUMMARY')return 'button';if(t==='SELECT')return 'select';if(t==='TEXTAREA')return 'textbox';
if(t==='INPUT')return e.type==='hidden'?'':/^(submit|button|reset|image|file)$/.test(e.type)?(e.type==='file'?'file':'button'):/^(checkbox|radio)$/.test(e.type)?e.type:e.type==='range'?'slider':'textbox';
if(e.isContentEditable&&!e.parentElement?.isContentEditable)return 'textbox';if(e.hasAttribute('onclick')||(e.tabIndex>=0&&e.hasAttribute('tabindex')))return 'button';return ''};
const state=(e,k)=>{let s='';if(k==='link'){try{const u=new URL(e.href);s+=' \u2192 '+clip(u.origin===location.origin?u.pathname+u.search+u.hash:u.host+u.pathname,80)}catch{}}
if(secret(e))s+=e.value?' (filled, hidden)':' (empty, for a person)';else if(k==='textbox')s+=/^(INPUT|TEXTAREA)$/.test(e.tagName)&&e.value&&!reads(about(e),about(e).bgs)?' = (not readable)':' = "'+clip(e.value??says(e),120)+'"';else if(k==='select')s+=' = "'+clip(e.selectedOptions?.[0]?.text,60)+'" of '+[...(e.options||[])].slice(0,20).map(o=>clip(o.text,30)).join(' | ');else if(k==='slider')s+=' = '+clip(String(e.value??e.getAttribute('aria-valuenow')),30);
if(e.checked||e.getAttribute('aria-checked')==='true'||e.getAttribute('aria-selected')==='true')s+=' (on)';if(e.disabled||e.getAttribute('aria-disabled')==='true')s+=' (off limits)';const x=e.getAttribute('aria-expanded');if(x)s+=x==='true'?' (open)':' (closed)';if(e.matches?.(':user-invalid'))s+=' (not valid)';return s};
let out,line,size;const flush=(a='')=>{const t=plain(line).trim();line='';if(t){out.push(a+t);size+=t.length}};
const inner='input,select,textarea,button,a[href]';
const walk=(e,pointer)=>{if(size>40000)return;if(e.nodeType===3){const p=up(e);if(p)line+=calm(words(e,p));return}if(e.nodeType!==1)return;const t=e.tagName;if(/^(SCRIPT|STYLE|TEMPLATE|NOSCRIPT|HEAD|LINK|META)$/i.test(t))return;const c=about(e);if(c.dead)return;
const d=c.s,block=!/^(inline|contents|none|ruby)/.test(d.display)||t==='BR';let k=kind(e)||(d.cursor==='pointer'&&!pointer&&e.childElementCount<8&&says(e,2)?'button':'');if(k&&!(/^(checkbox|radio|switch|file)$/.test(k)?shown(e)||tags(e):shown(e)||(!/^(INPUT|SELECT|TEXTAREA)$/.test(t)&&says(e,2))))k='';if(block)flush();
if(k){line+=' ['+id(e)+' '+k+' "'+name(e)+'"'+state(e,k)+'] ';if(!/^(link|button|tab|menuitem|option)$/.test(k)||e.querySelector(inner))for(const x of e.children)if(kind(x)||x.querySelector(inner))walk(x,true)}
else if(t==='IMG'){if(e.alt&&shown(e))line+=' (picture: '+clip(e.alt,60)+') '}else if(t==='IFRAME'||t==='VIDEO'||t==='CANVAS'){if(shown(e))line+=' ('+t.toLowerCase()+(e.title?': '+clip(e.title,60):'')+') '}else if(!dull.test(t))each(e,x=>walk(x,pointer));
if(block)flush(/^H[1-6]$/.test(t)?'#'.repeat(+t[1])+' ':t==='LI'?'- ':'')};
const run=b=>{base=b;known=new WeakMap;sheets=null;out=[];line='';size=0;walk(document.body||document.documentElement,false);flush();return out};
const root=document.documentElement,own=getComputedStyle(root).colorScheme,hue=own==='normal'?document.querySelector('meta[name="color-scheme" i]')?.content||'':own,night=/dark/.test(hue)&&(!/light/.test(hue)||matchMedia('(prefers-color-scheme:dark)').matches),day=[255,255,255];
const lines=run(night?[18,18,18]:day);if(!sheets)gather();
const kids=[];for(let i=0;i<window.length;i++){const e=panes.find(x=>x.contentWindow===window[i]);if(!e||!shown(e)){kids.push('x');continue}const b=about(e).bgs;kids.push(b&&b.length===1&&b[0]===base?'b':b&&b.every(q=>bright(q)<.18)?'d':'l')}
const bare=self!==parent&&![root,document.body].some(e=>e&&(tone(getComputedStyle(e).backgroundColor)[3]>=.5||getComputedStyle(e).backgroundImage!=='none'));
return{lines,dark:bare&&!night?run([0,0,0]):null,kids:kids.join('')};
)";

constexpr char kFind[] = R"(
const e=S.el.get(I)?.deref();if(!e||!e.isConnected)return{gone:true};e.scrollIntoView({block:'center',inline:'center',behavior:'instant'});
const inside=(a,b)=>{for(let n=b;n;n=n.parentNode||n.host)if(n===a)return true;return false};const at=(x,y)=>{let h=document.elementFromPoint(x,y);while(h?.shadowRoot){const d=h.shadowRoot.elementFromPoint(x,y);if(!d||d===h)break;h=d}return h};
let spot,over;for(const q of[e,...(e.labels||[])]){for(const r of q.getClientRects()){if(r.width<2||r.height<2)continue;for(const[a,b]of[[.5,.5],[.25,.5],[.75,.5],[.5,.25],[.5,.75],[.1,.5]]){const x=r.left+r.width*a,y=r.top+r.height*b,h=at(x,y);if(h&&(inside(e,h)||inside(h,e)&&!h.contains(e)||[...(e.labels||[])].some(l=>inside(l,h)))){spot=[x,y];break}over=over||h}if(spot)break}if(spot)break}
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

bool Open(content::RenderFrameHost* frame) {
  for (; frame; frame = frame->GetParentOrOuterDocument()) {
    if (frame->GetLastCommittedOrigin().scheme() == kAddonScheme ||
        frame->GetLastCommittedURL().SchemeIs(kAddonScheme)) {
      return false;
    }
  }
  return true;
}

std::string Plain(std::u16string_view text) {
  std::u16string kept;
  for (size_t i = 0; i < text.size() && kept.size() < kLongestTitle;) {
    UChar32 letter;
    const size_t from = i;
    U16_NEXT(text.data(), i, text.size(), letter);
    const bool joins = letter == 0x200C || letter == 0x200D;
    const bool odd = (letter >= 0xFE00 && letter <= 0xFE0E) ||
                     (letter >= 0xE0100 && letter <= 0xE01EF) ||
                     letter == 0x115F || letter == 0x1160 ||
                     letter == 0x3164 || letter == 0xFFA0;
    if (letter == '[' || letter == 0xFF3B) {
      kept.push_back('(');
    } else if (letter == ']' || letter == 0xFF3D) {
      kept.push_back(')');
    } else if (letter == '"' || letter == 0xFF02) {
      kept.push_back(0x201D);
    } else if (joins || (!odd && u_charType(letter) != U_FORMAT_CHAR)) {
      kept.append(text.substr(from, i - from));
    }
  }
  return base::UTF16ToUTF8(base::CollapseWhitespace(kept, true));
}

std::string Headed(content::WebContents* contents) {
  content::NavigationEntry* entry =
      contents->GetController().GetLastCommittedEntry();
  return entry ? Plain(entry->GetTitleForDisplay()) : std::string();
}

std::string Written(const base::DictValue& value) {
  return base::WriteJson(value).value_or("{}");
}

bool Shut(content::RenderFrameHost* frame) {
  return !Open(frame) || Shield::Has(frame, "agents");
}

bool Closed(content::WebContents* contents) {
  return Shut(contents->GetPrimaryMainFrame());
}

struct Part {
  size_t index = 0;
  std::vector<std::string> lines;
  std::vector<std::string> dark;
  std::string kids;
  std::string address;
  std::string title;
};

struct Place {
  size_t parent = 0;
  size_t order = 0;
  size_t kids = 0;
};

std::vector<std::string> Strings(const base::ListValue* list) {
  std::vector<std::string> strings;
  if (list) {
    for (const base::Value& one : *list) {
      if (one.is_string()) {
        strings.push_back(one.GetString());
      }
    }
  }
  return strings;
}

std::vector<std::string> Joined(std::vector<Part> parts,
                                const std::vector<Place>& places) {
  std::ranges::sort(parts, {}, &Part::index);
  std::vector<char> look(parts.size(), 'x');
  std::vector<std::string> lines;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (!i) {
      look[i] = 'l';
    } else if (places[i].parent < i && look[places[i].parent] != 'x') {
      const Part& above = parts[places[i].parent];
      if (above.kids.size() == places[places[i].parent].kids) {
        look[i] = above.kids[places[i].order];
      }
      if (look[i] == 'b') {
        look[i] = look[places[i].parent];
      }
    }
    if (look[i] == 'x') {
      continue;
    }
    std::vector<std::string>& from =
        look[i] == 'd' && !parts[i].dark.empty() ? parts[i].dark
                                                 : parts[i].lines;
    if (i && !from.empty()) {
      lines.push_back("--- inside " + parts[i].address.substr(0, 160));
    }
    std::ranges::move(from, std::back_inserter(lines));
  }
  return lines;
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
  if (!shown_.empty()) {
    const size_t at = on.empty() ? shown_.size() : on[0] - 'a';
    content::RenderFrameHost* frame =
        at < shown_.size() ? shown_[at].AsRenderFrameHostIfValid() : nullptr;
    return frame && frame->IsActive() && Open(frame) ? frame : nullptr;
  }
  content::RenderFrameHost* found = nullptr;
  int letter = 'a';
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&](content::RenderFrameHost* frame) {
        if (!Open(frame)) {
          return;
        }
        if (!on.empty() && letter == on[0]) {
          found = frame;
        }
        letter++;
      });
  return found;
}

void Mate::See(Seen seen, int tries) {
  std::vector<content::RenderFrameHost*> frames;
  std::vector<Place> places;
  std::vector<Part> blank;
  std::map<content::RenderFrameHost*, size_t> known;
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&](content::RenderFrameHost* frame) {
        Place place{kMostFrames, 0, 0};
        const auto parent = known.find(frame->GetParent());
        if (parent != known.end()) {
          place.parent = parent->second;
          place.order = places[parent->second].kids++;
        }
        if (frames.size() < kMostFrames && Open(frame)) {
          known[frame] = frames.size();
          frames.push_back(frame);
          places.push_back(place);
          blank.push_back({.index = blank.size(),
                           .address = frame->GetLastCommittedURL().spec()});
        }
      });
  if (!blank.empty()) {
    blank[0].title = Headed(web_contents());
  }
  shown_.clear();
  for (content::RenderFrameHost* frame : frames) {
    shown_.push_back(frame->GetWeakDocumentPtr());
  }
  auto all = base::BarrierCallback<Part>(
      frames.size(),
      base::BindOnce(
          [](base::WeakPtr<Mate> self, Seen seen, int tries,
             std::vector<Place> places, std::vector<Part> parts) {
            if (!self) {
              std::move(seen).Run(Sight());
              return;
            }
            const auto main = std::ranges::find(parts, 0u, &Part::index);
            if (tries && (self->shown_.empty() ||
                          !self->shown_[0].AsRenderFrameHostIfValid())) {
              self->See(std::move(seen), tries - 1);
              return;
            }
            Sight sight;
            if (main != parts.end()) {
              sight.address = main->address;
              sight.title = main->title;
            }
            sight.lines = Joined(std::move(parts), places);
            std::move(seen).Run(std::move(sight));
          },
          weak_.GetWeakPtr(), std::move(seen), tries, std::move(places)));
  for (size_t i = 0; i < frames.size(); ++i) {
    if (!frames[i]->IsRenderFrameLive() || Shut(frames[i])) {
      all.Run(blank[i]);
      continue;
    }
    auto heard = base::BindRepeating(
        [](base::RepeatingCallback<void(Part)> all, Part part,
           content::GlobalRenderFrameHostId id,
           scoped_refptr<base::RefCountedData<bool>> given,
           base::Value value) {
          if (std::exchange(given->data, true)) {
            return;
          }
          content::RenderFrameHost* frame =
              content::RenderFrameHost::FromID(id);
          const base::DictValue* page = value.GetIfDict();
          if (page && frame && !Shut(frame)) {
            part.address = frame->GetLastCommittedURL().spec();
            if (frame->IsInPrimaryMainFrame()) {
              part.title = Headed(
                  content::WebContents::FromRenderFrameHost(frame));
            }
            part.lines = Strings(page->FindList("lines"));
            size_t room = kMostWords;
            for (size_t n = 0; n < part.lines.size(); ++n) {
              if (part.lines[n].size() > room) {
                part.lines.resize(n);
                break;
              }
              room -= part.lines[n].size();
            }
            part.dark = Strings(page->FindList("dark"));
            if (const std::string* kids = page->FindString("kids")) {
              part.kids = *kids;
            }
          }
          all.Run(std::move(part));
        },
        all, blank[i], frames[i]->GetGlobalId(),
        base::MakeRefCounted<base::RefCountedData<bool>>(false));
    frames[i]->ExecuteJavaScriptInIsolatedWorld(
        Code(kLook, "P", std::string(1, static_cast<char>('a' + i))), heard,
        kWorld);
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(heard, base::Value()), kLongest);
  }
}

void Mate::Look(Done done) {
  if (Closed(web_contents())) {
    std::move(done).Run(std::string());
    return;
  }
  See(base::BindOnce(
      [](base::WeakPtr<Mate> self, Done done, Sight sight) {
        if (!self || Closed(self->web_contents())) {
          std::move(done).Run(std::string());
          return;
        }
        const std::string text = base::StrCat(
            {sight.title, "\n", sight.address, "\n",
             base::JoinString(sight.lines, "\n")});
        self->before_ = std::move(sight.lines);
        std::move(done).Run(text);
      },
      weak_.GetWeakPtr(), std::move(done)));
}

void Mate::Act(base::DictValue what, Done done) {
  if (Closed(web_contents())) {
    std::move(done).Run(
        Written(base::DictValue().Set("error", "private")));
    return;
  }
  tasks_.push_back({std::move(what), std::move(done)});
  Next();
}

void Mate::Next() {
  if (busy_ || tasks_.empty()) {
    return;
  }
  busy_ = true;
  asked_ = base::TimeTicks::Now();
  late_.Start(FROM_HERE, kLate, base::BindOnce(&Mate::Late, base::Unretained(this)));
  Begin();
}

std::string Mate::Text(const char* name) {
  const std::string* text = tasks_.front().what.FindString(name);
  return text ? *text : std::string();
}

void Mate::Late() {
  weak_.InvalidateWeakPtrs();
  waiting_.clear();
  Refuse("late");
}

void Mate::Finish(base::DictValue result) {
  late_.Stop();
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
  if (Closed(web_contents())) {
    before_.clear();
    Refuse("private");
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
    content::RenderFrameHost* focused = web_contents()->GetFocusedFrame();
    if (focused && Shut(focused)) {
      Refuse("private");
      return;
    }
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
  if (!frame || !frame->IsRenderFrameLive() || Shut(frame)) {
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
  if (!frame || !frame->GetView() || Shut(frame)) {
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
  const gfx::PointF inside(at.FindDouble("x").value_or(0) * zoom,
                           at.FindDouble("y").value_or(0) * zoom);
  at_ = frame->GetView()->TransformPointToRootCoordSpaceF(inside);
  for (content::RenderFrameHost* one = frame; one; one = one->GetParent()) {
    content::RenderWidgetHostView* view = one->GetView();
    const gfx::SizeF size =
        view ? gfx::SizeF(view->GetViewBounds().size()) : gfx::SizeF();
    const gfx::PointF first =
        view ? view->TransformPointToRootCoordSpaceF(gfx::PointF()) : at_;
    const gfx::PointF last =
        view ? view->TransformPointToRootCoordSpaceF(
                   gfx::PointF(size.width(), size.height()))
             : at_;
    if (!view || !(at_.x() >= first.x() && at_.y() >= first.y() &&
                   at_.x() < last.x() && at_.y() < last.y())) {
      Finish(base::DictValue().Set("error", "covered").Set("by", ""));
      return;
    }
  }
  target_ = frame->GetWeakDocumentPtr();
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
    const bool add = tasks_.front().what.FindBool("add").value_or(false);
    frame->ExecuteJavaScriptInIsolatedWorld(
        Code(add ? "return 1;" : kClear, "I", on),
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
  content::RenderFrameHost* focused = web_contents()->GetFocusedFrame();
  if (focused && Shut(focused)) {
    Refuse("private");
    return;
  }
  if (!focused || target_.AsRenderFrameHostIfValid() != focused) {
    Refuse("gone");
    return;
  }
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

void Mate::Settled(Sight sight) {
  if (Closed(web_contents())) {
    before_.clear();
    Refuse("private");
    return;
  }
  std::multiset<std::string> old(before_.begin(), before_.end());
  base::ListValue fresh;
  size_t size = 0;
  int more = 0;
  for (const std::string& line : sight.lines) {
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
  result.Set("address", sight.address);
  result.Set("title", sight.title);
  result.Set("new", std::move(fresh));
  result.Set("gone", static_cast<int>(old.size()));
  if (more) {
    result.Set("more", more);
  }
  before_ = std::move(sight.lines);
  Finish(std::move(result));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Mate);

}

bool EngineJoin(EngineTab tab, bool on) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  return found &&
         (!on || (!found->locked() &&
                  engine::Open(found->web_contents()->GetPrimaryMainFrame()))) &&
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
