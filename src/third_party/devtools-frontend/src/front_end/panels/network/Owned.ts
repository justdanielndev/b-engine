import * as Common from '../../core/common/common.js';
import * as Host from '../../core/host/host.js';
import type * as SDK from '../../core/sdk/sdk.js';
import * as Reading from '../../ui/reader/reader.js';

type Told = Reading.Said.Told;
type Request = SDK.NetworkRequest.NetworkRequest;

export interface Owned {
  owner: Reading.Owners.Owner;
  name: Told;
  what: Told;
  docs: Told;
  fields: Record<string, Told>|null;
  said: Filled|null;
}

export interface Filled {
  waiting?: boolean;
  error?: string;
  name?: Told;
  what?: Told;
  docs?: Told;
  logo?: string;
  fields?: Record<string, Told>;
  sent?: Record<string, Told>;
  got?: Record<string, Told>;
}

const LARGEST = 1_000_000;
const done = new WeakMap<Request, {url: string, owned: Owned|null}>();
const filled = new WeakMap<Request, Filled>();
const listeners = new Set<(request: Request) => void>();
const waiting = new WeakMap<Request, Array<() => void>>();

function facts(owner: Reading.Owners.Owner, ask: Reading.Owners.Ask|null): Owned {
  return {
    owner,
    name: ask?.name ?? owner.name,
    what: ask?.what ?? owner.does ?? '',
    docs: ask?.docs ?? owner.docs ?? '',
    fields: ask?.fields ?? null,
    said: null,
  };
}

function find(request: Request, body: string|null): {owned: Owned|null, late: boolean} {
  const url = request.parsedURL;
  let late = false;
  if (!url.isValid || !/^(https?|wss?)$/.test(url.scheme)) {
    return {owned: null, late};
  }
  const host = url.host.toLowerCase();
  const path = url.path.split('?')[0];
  const query = request.queryString() ?? '';
  const page = Common.ParsedURL.ParsedURL.fromString(request.documentURL)?.host.toLowerCase() ?? '';
  const others = Reading.Owners.OWNERS.filter(owner => !owner.hosts?.test(page));
  for (const owner of others) {
    for (const ask of owner.asks ?? []) {
      if (ask.host && !ask.host.test(host) || ask.path && !ask.path.test(path) || ask.query && !ask.query.test(query)) {
        continue;
      }
      if (!ask.body) {
        return {owned: facts(owner, ask), late: false};
      }
      if (body === null) {
        late ||= request.requestMethod === 'POST';
      } else if (ask.body.test(body)) {
        return {owned: facts(owner, ask), late: false};
      }
    }
  }
  const owner = others.find(one => one.hosts?.test(host));
  return {owned: owner ? facts(owner, null) : null, late: late && !owner};
}

export function fill(request: Request, one: Filled|null): void {
  if (one) {
    filled.set(request, one);
  } else if (!filled.delete(request)) {
    return;
  }
  for (const listener of [...listeners]) {
    listener(request);
  }
}

export function heard(listener: (request: Request) => void): () => void {
  listeners.add(listener);
  return () => listeners.delete(listener);
}

export function told(request: Request, where: 'sent'|'got', name: string): Told|undefined {
  const all = filled.get(request)?.[where];
  const key = name.toLowerCase();
  return all && Object.hasOwn(all, key) ? all[key] : undefined;
}

export function owned(request: Request, later?: () => void): Owned|null {
  const own = known(request, later);
  const said = filled.get(request);
  if (!said || !own && !Reading.Said.textOf(said.name)) {
    return own ?? (said ? {owner: {id: '', name: ''}, name: '', what: said.what ?? '', docs: said.docs ?? '', fields: said.fields ?? null, said} : null);
  }
  const {pick, textOf} = Reading.Said;
  return {
    owner: own?.owner ?? {id: '', name: Reading.Said.textOf(said.name)},
    name: pick(own && textOf(own.name), said.name),
    what: pick(own && textOf(own.what), said.what),
    docs: pick(own && textOf(own.docs), said.docs),
    fields: said.fields || own?.fields ? {...said.fields, ...own?.fields} : null,
    said,
  };
}

function known(request: Request, later?: () => void): Owned|null {
  const have = done.get(request);
  if (have && have.url === request.url()) {
    return have.owned;
  }
  const first = find(request, null);
  done.set(request, {url: request.url(), owned: first.owned});
  if (first.late && Number(request.requestHeaderValue('content-length') ?? 0) <= LARGEST) {
    waiting.set(request, later ? [later] : []);
    void request.requestFormData().then(body => {
      const next = find(request, (body ?? '').slice(0, LARGEST)).owned;
      const all = waiting.get(request) ?? [];
      waiting.delete(request);
      if (next) {
        done.set(request, {url: request.url(), owned: next});
        for (const one of all) {
          one();
        }
      }
    });
  } else if (later) {
    waiting.get(request)?.push(later);
  }
  return first.owned;
}

const ORDINARY = new Set((
    'accept accept-charset accept-encoding accept-language allow authorization connection cookie date downlink dpr ect expires from host keep-alive last-modified link location ' +
    'origin proxy-authorization referer rtt save-data server set-cookie te trailer transfer-encoding upgrade user-agent via viewport-width warning width x-csrf-token x-forwarded-for ' +
    'x-forwarded-host x-forwarded-proto x-powered-by x-request-id x-requested-with x-xsrf-token x-xss-protection age alt-svc cache-control dnt etag if-match if-none-match ' +
    'if-modified-since if-unmodified-since origin-agent-cluster priority pragma range referrer-policy retry-after server-timing strict-transport-security timing-allow-origin ' +
    'upgrade-insecure-requests vary x-content-type-options x-dns-prefetch-control x-frame-options x-robots-tag permissions-policy report-to nel').split(' '));
const PLAIN = new Set((
    'id ids uuid name names first last full user username nick account email mail phone mobile address street city zip postal code country region state province language lang locale ' +
    'currency price amount total subtotal tax discount quantity count number size length width height weight depth color colour title subject text body content message comment note ' +
    'description summary label labels tag tags type kind category status url uri href link path host domain page pages offset limit per cursor sort order orders by asc desc filter filters ' +
    'search query date time timestamp day month year hour minute second start end from to since until before after created updated deleted modified at on is has enabled disabled active visible ' +
    'public private password token key value values version file files image images photo video audio format mime item items product products cart shop store customer customers company ' +
    'group groups role roles permission permissions parent child children index position latitude longitude lat lng lon referrer referer method action data error errors code reason ' +
    'success result results session event events new old all and or of the in for with').split(' '));
const bodies = new WeakMap<Request, string|null>();

function bodyOf(request: Request): string|null {
  const have = bodies.get(request);
  if (have === undefined) {
    bodies.set(request, null);
    void request.requestFormData().then(body => bodies.set(request, (body ?? '').slice(0, LARGEST)));
    return null;
  }
  return have;
}

function keysOf(text: string): string[] {
  try {
    const all: unknown = JSON.parse(text);
    const first: unknown = Array.isArray(all) ? all[0] : all;
    return first && typeof first === 'object' && !Array.isArray(first) ? Object.keys(first) : [];
  } catch {
    return [];
  }
}

function isPlain(name: string): boolean {
  const words = name.replace(/([a-z\d])([A-Z])/g, '$1 $2').toLowerCase().split(/[^a-z]+/).filter(Boolean);
  return words.length > 0 && words.every(word => PLAIN.has(word));
}

export interface Places {
  known: Record<string, string>;
  open: boolean;
}

export function places(request: Request): Places {
  const own = known(request);
  const {textOf} = Reading.Said;
  const all: Record<string, string> = {};
  const add = (place: string, text: string): void => {
    if (text) {
      all[place] = text;
    }
  };
  add('name', textOf(own?.name));
  add('what', textOf(own?.what));
  add('docs', textOf(own?.docs));
  let open = !all.name || !all.what;
  const body = bodyOf(request);
  const names = new Set(keysOf(Reading.Layers.formToJson(request.queryString() ?? '')));
  if (body === null) {
    open ||= !/^(GET|HEAD|OPTIONS)$/.test(request.requestMethod);
  } else if (body) {
    const isForm = /x-www-form-urlencoded/i.test(request.requestHeaderValue('content-type') ?? '');
    for (const name of keysOf(isForm ? Reading.Layers.formToJson(body) : body)) {
      names.add(name);
    }
  }
  for (const name of names) {
    const fields = own?.fields;
    const text = fields && Object.hasOwn(fields, name) ? textOf(fields[name]) : '';
    add(`fields:${name}`, text);
    open ||= !text && !isPlain(name);
  }
  for (const [way, headers] of [['sent', request.requestHeaders()], ['got', request.responseHeaders]] as const) {
    for (const header of headers) {
      const name = header.name.toLowerCase();
      const text = Reading.Means.means(name, header.value, way === 'sent');
      add(`${way}:${name}`, text);
      open ||= !text && !ORDINARY.has(name) && !/^(:|sec-|content-|access-control-|cross-origin-)/.test(name) &&
          !Reading.Decode.sure(header.value, name, true);
    }
  }
  return {known: all, open};
}

export function named(request: Request, regex: RegExp): boolean {
  const one = owned(request);
  return one !== null && (regex.test(Reading.Said.textOf(one.name)) || regex.test(one.owner.name));
}

function logo(one: Owned): HTMLElement|null {
  return one.owner.logo ? Reading.Whose.logo(one.owner) : one.said?.logo ? Reading.Whose.picture(one.said.logo) : null;
}

export function badge(one: Owned): HTMLElement|null {
  const name = Reading.Said.textOf(one.name);
  if (!name) {
    return null;
  }
  const element = Reading.Kit.make('span', 'network-owner', logo(one), name,
                                   typeof one.name !== 'string' && one.name.sure === false && Reading.Kit.glyph('r-unsure', 'network-unsure'));
  if (typeof one.name !== 'string' && one.name.sure !== null) {
    element.title = one.name.tip;
  }
  return element;
}

export function line(one: Owned): HTMLElement|null {
  const {make} = Reading.Kit;
  const {textOf} = Reading.Said;
  const [name, what, docs] = [textOf(one.name), textOf(one.what), textOf(one.docs)];
  const link = /^https:\/\//.test(docs) ? make('button', 'q-docs', 'Documentation') : null;
  const isWaiting = Boolean(one.said?.waiting) && !what;
  const error = one.said?.error;
  if (!name && !what && !link && !isWaiting && !error) {
    return null;
  }
  if (link) {
    link.title = docs;
    link.addEventListener('click', () => Host.InspectorFrontendHost.InspectorFrontendHostInstance.openInNewTab(docs as never));
  }
  const wait = isWaiting ? make('span', 'q-wait') : null;
  wait?.setAttribute('aria-label', 'Loading');
  const {hold, sign} = Reading.Said;
  const shown = [name ? one.name : null, what ? one.what : null, link ? one.docs : null];
  const signed = (place: number): HTMLElement|null => {
    const told = shown[place];
    const next = shown.slice(place + 1).find(Boolean);
    const same = told && next && typeof told !== 'string' && typeof next !== 'string' && told.sure === next.sure;
    return told && !same ? sign(told) : null;
  };
  const part = (text: HTMLElement, place: number): HTMLElement => make('span', '', text, signed(place));
  const element = make('div', 'q-owner', logo(one), name && part(hold(make('b', '', name), one.name), 0),
                       what && part(hold(make('span', 'q-what', what), one.what), 1), wait, error && make('span', 'q-what', error),
                       link && part(hold(link, one.docs), 2));
  element.addEventListener('contextmenu', event => {
    if (Reading.Said.heldBy(event)?.items) {
      Reading.Kit.menu(event, list => Reading.Said.items(list, event));
    }
  });
  return element;
}
