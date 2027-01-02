import * as SDK from '../../core/sdk/sdk.js';
import * as TextUtils from '../../core/text_utils/text_utils.js';
import * as Logs from '../../models/logs/logs.js';
import * as UI from '../../ui/legacy/legacy.js';
import type * as Reading from '../../ui/reader/reader.js';

import {fill, type Filled, places} from './Owned.js';

type Request = SDK.NetworkRequest.NetworkRequest;

interface Offer {
  id: string;
  name: string;
}

interface Piece {
  text: string;
  sure?: boolean;
  tip?: string;
  mine?: boolean;
}

interface Fill {
  waiting?: boolean;
  error?: string;
  logo?: string;
  name?: Piece;
  what?: Piece;
  docs?: Piece;
  fields?: Record<string, Piece>;
  sent?: Record<string, Piece>;
  got?: Record<string, Piece>;
}

interface Message {
  offers?: Offer[];
  hosts?: string[];
  words?: Record<string, string>;
  fills?: Array<{id: number, fill: Fill|null}>;
}

const SAMPLE = 20000;
const BODY = 400000;
const CODE = 2000000;
const OTHERS = 300;
const NEAR = 3;

const BATCH = 40;
const PAUSE = 150;

const numbers = new WeakMap<Request, number>();
const requests = new Map<number, WeakRef<Request>>();
const shown = new Set<number>();
const next = new Set<Request>();
let offers: Offer[] = [];
let hosts: string[] = [];
let words: Record<string, string> = {};
let last = 0;
let timer = 0;

interface Bridge {
  sendMessageToEmbedder: (method: string, args: unknown[], done: null) => void;
  told?: (text: string) => void;
}

function bridge(): Bridge|undefined {
  return (window as unknown as {DevToolsAPI?: Bridge}).DevToolsAPI;
}

function sound(_key: string, value: unknown): unknown {
  return typeof value === 'string' ? value.replace(/[\uD800-\uDBFF](?![\uDC00-\uDFFF])|(?<![\uD800-\uDBFF])[\uDC00-\uDFFF]/g, '\uFFFD') : value;
}

function ask(what: Record<string, unknown>): void {
  bridge()?.sendMessageToEmbedder('ask', [JSON.stringify(what, sound)], null);
}

function numberOf(request: Request): number {
  let id = numbers.get(request);
  if (!id) {
    id = ++last;
    numbers.set(request, id);
    requests.set(id, new WeakRef(request));
  }
  return id;
}

function pageOf(request: Request): string {
  return SDK.NetworkManager.NetworkManager.forRequest(request)?.target().outermostTarget()?.inspectedURL() ||
      request.documentURL;
}

async function brief(request: Request, most = BODY): Promise<Record<string, unknown>> {
  return {
    method: request.requestMethod,
    url: request.url(),
    page: pageOf(request),
    body: (await request.requestFormData())?.slice(0, most),
    headers: request.requestHeaders().filter(one => one.name.toLowerCase() === 'content-type'),
    status: request.statusCode || undefined,
    answer: {mime: request.mimeType},
  };
}

async function textOf(script: SDK.Script.Script): Promise<string> {
  const content = await script.requestContentData();
  return TextUtils.ContentData.ContentData.isError(content) || !content.isTextContent ? '' : content.text;
}

function near(text: string, line: number, column: number): string[] {
  const lines = text.split('\n');
  const long = lines[line] ?? '';
  if (long.length > 400) {
    return [long.slice(Math.max(0, column - 160), column + 160)];
  }
  return lines.slice(Math.max(0, line - NEAR), line + NEAR + 1);
}

async function causes(request: Request): Promise<Record<string, unknown>> {
  const log = Logs.NetworkLog.NetworkLog.instance();
  const model = SDK.NetworkManager.NetworkManager.forRequest(request)?.target().model(SDK.DebuggerModel.DebuggerModel);
  const frames: Array<Record<string, unknown>> = [];
  const scripts = new Map<string, Record<string, unknown>>();
  let left = CODE;
  const keep = (script: SDK.Script.Script, text: string): void => {
    if (!text || scripts.has(script.sourceURL) || text.length > left) {
      return;
    }
    const loaded = log.requestForURL(script.sourceURL);
    left -= text.length;
    scripts.set(script.sourceURL, {
      url: script.sourceURL,
      inline: script.isInlineScript() || !loaded,
      cacheControl: loaded?.responseHeaderValue('cache-control'),
      cookies: /cookie|authorization/i.test(loaded?.responseHeaderValue('vary') ?? '') ||
          Boolean(loaded?.responseHeaderValue('set-cookie')),
      text,
    });
  };
  for (let stack = log.initiatorInfoForRequest(request).stack; stack && frames.length < 6; stack = stack.parent ?? null) {
    for (const frame of stack.callFrames.slice(0, 6 - frames.length)) {
      const script = model?.scriptForId(frame.scriptId);
      const text = script ? await textOf(script) : '';
      if (script) {
        keep(script, text);
      }
      frames.push({
        function: frame.functionName,
        url: frame.url,
        code: text ? near(text, frame.lineNumber - (script?.lineOffset ?? 0), frame.columnNumber) : [],
      });
    }
  }
  for (const script of model?.scripts() ?? []) {
    if (scripts.size > 24 || left < 50000) {
      break;
    }
    if (/^https?:/.test(script.sourceURL) && !script.isInlineScript() && script.contentLength < left) {
      keep(script, await textOf(script));
    }
  }
  return {frames, scripts: [...scripts.values()]};
}

async function whole(request: Request): Promise<Record<string, unknown>> {
  const content = request.finished ? await request.requestContentData() : null;
  const text = content && !TextUtils.ContentData.ContentData.isError(content) && content.isTextContent ? content.text : '';
  const first = SDK.NetworkManager.NetworkManager.forRequest(request)?.target() ?? null;
  const all = Logs.NetworkLog.NetworkLog.instance().requests().filter(
      one => /^(https?|wss?)$/.test(one.scheme) && SDK.NetworkManager.NetworkManager.forRequest(one)?.target() === first);
  const path = (one: Request): string => `${one.requestMethod} ${one.url().split('?')[0]}`;
  const own = path(request);
  const begun = Math.min(...all.map(one => one.startTime).filter(one => one > 0));
  return {
    ...await brief(request),
    ...await causes(request),
    type: request.resourceType().name(),
    headers: request.requestHeaders(),
    responseHeaders: request.responseHeaders,
    answer: {mime: request.mimeType, size: request.resourceSize, sample: text.slice(0, SAMPLE)},
    timing: {
      start: request.startTime > 0 ? (request.startTime - begun) * 1000 : undefined,
      total: request.duration > 0 ? request.duration * 1000 : undefined,
    },
    now: Date.now() / 1000,
    repeats: all.filter(one => path(one) === own).length,
  };
}

async function rest(request: Request): Promise<Array<Record<string, unknown>>> {
  const others = [];
  for (const one of Logs.NetworkLog.NetworkLog.instance().requests().slice(-OTHERS)) {
    if (one !== request && /^(https?|wss?)$/.test(one.scheme)) {
      others.push(await brief(one));
    }
  }
  return others;
}

async function press(offer: string, request: Request): Promise<void> {
  ask({
    kind: 'press',
    offer,
    id: numberOf(request),
    request: await whole(request),
    others: await rest(request),
    known: places(request).known,
  });
}

export function offer(list: UI.ContextMenu.ContextMenu, request: Request): void {
  if (!offers.length || !/^(https?|wss?)$/.test(request.scheme) || !places(request).open) {
    return;
  }
  for (const one of offers) {
    list.headerSection().appendItem(one.name, () => void press(one.id, request), {jslogContext: 'offer'});
  }
}

async function change(kind: string, request: Request, place: string, text?: string): Promise<void> {
  ask({kind, id: numberOf(request), request: await brief(request), place, text});
}

function said(request: Request, place: string, piece: Piece): Reading.Said.Said {
  return {
    text: piece.text,
    sure: piece.mine ? null : piece.sure === true,
    tip: piece.tip ?? '',
    items: (list, write) => {
      const section = list.headerSection();
      section.appendItem(words.edit, () => write(text => void change('edit', request, place, text)), {jslogContext: 'edit'});
      section.appendItem(words.remove, () => void change('remove', request, place), {jslogContext: 'remove'});
      if (!piece.mine) {
        section.appendItem(words.again, () => void press('again', request), {jslogContext: 'offer'});
      }
    },
  };
}

function put(request: Request, one: Fill|null): void {
  if (!one) {
    fill(request, null);
    return;
  }
  const single = (place: 'name'|'what'|'docs'): Reading.Said.Said|undefined => {
    const piece = one[place];
    return piece && said(request, place, piece);
  };
  const many = (place: 'fields'|'sent'|'got'): Filled['fields'] => Object.fromEntries(
      Object.entries(one[place] ?? {}).map(([name, piece]) => [name, said(request, `${place}:${name}`, piece)]));
  fill(request, {
    waiting: one.waiting,
    error: one.error,
    logo: one.logo,
    name: single('name'),
    what: single('what'),
    docs: single('docs'),
    fields: many('fields'),
    sent: many('sent'),
    got: many('got'),
  });
}

function matches(request: Request): boolean {
  const host = request.parsedURL.host.toLowerCase();
  return hosts.some(one => one === '*' || one === host || one.startsWith('*.') && host.endsWith(one.slice(1)));
}

async function send(): Promise<void> {
  timer = 0;
  const now = [...next].slice(0, BATCH);
  for (const one of now) {
    next.delete(one);
  }
  if (next.size) {
    timer = window.setTimeout(() => void send(), PAUSE);
  }
  const all = await Promise.all(now.map(async one => ({id: numberOf(one), request: await brief(one, SAMPLE * 2)})));
  if (all.length) {
    ask({kind: 'seen', requests: all});
  }
}

function look(request: Request): void {
  if (offers.length && request.requestMethod === 'POST') {
    places(request);
  }
  if (!/^(https?|wss?)$/.test(request.scheme) || !matches(request) && !shown.has(numbers.get(request) ?? 0)) {
    return;
  }
  next.add(request);
  timer ||= window.setTimeout(() => void send(), PAUSE);
}

function told(text: string): void {
  const message = JSON.parse(text) as Message;
  for (const {id, fill} of message.fills ?? []) {
    const request = requests.get(id)?.deref();
    if (!request) {
      requests.delete(id);
      shown.delete(id);
      continue;
    }
    if (fill) {
      shown.add(id);
      put(request, fill);
    } else if (shown.delete(id)) {
      put(request, null);
    }
  }
  if (!message.offers) {
    return;
  }
  offers = message.offers;
  hosts = message.hosts ?? [];
  words = message.words ?? words;
  if (!offers.length) {
    for (const id of shown) {
      const request = requests.get(id)?.deref();
      request && put(request, null);
    }
    shown.clear();
    return;
  }
  for (const request of Logs.NetworkLog.NetworkLog.instance().requests()) {
    look(request);
  }
}

const api = bridge();
if (api) {
  api.told = told;
  const log = Logs.NetworkLog.NetworkLog.instance();
  log.addEventListener(Logs.NetworkLog.Events.RequestAdded, ({data}) => look(data.request));
  log.addEventListener(Logs.NetworkLog.Events.RequestUpdated, ({data}) => data.request.finished && look(data.request));
  ask({kind: 'begin'});
}
