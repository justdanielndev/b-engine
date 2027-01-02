import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as TextUtils from '../../core/text_utils/text_utils.js';
import type * as Protocol from '../../generated/protocol.js';
import * as Logs from '../../models/logs/logs.js';
import * as Diff from '../../third_party/diff/diff.js';
import * as Components from '../../ui/legacy/components/utils/utils.js';
import type * as SourceFrame from '../../ui/legacy/components/source_frame/source_frame.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import * as NetworkForward from './forward/forward.js';
import {NetworkLogView} from './NetworkLogView.js';
import {heard, line, owned, told} from './Owned.js';
import requestReaderStyles from './requestReader.css.js';
import {causes, course, crumb, type Span} from './RequestWords.js';
import {offer} from './Told.js';

const {act, around, bytes, command, copy, count, glyph, grip, lasting, make, mark, menu, press, put, save, seek, when} =
    Reading.Kit;

type Request = SDK.NetworkRequest.NetworkRequest;
type Pair = [name: string, value: string, note?: string];

interface Message {
  time: number;
  way: 'sent'|'got'|'';
  name: string;
  text: string;
  size: number;
  bad?: boolean;
}

interface Body {
  text: string;
  mime: string;
  data: Uint8Array|null;
  note: string;
}

const opened = new Map<string, boolean>();
const FORBIDDEN = new Set([
  'accept-charset', 'accept-encoding', 'access-control-request-headers', 'access-control-request-method', 'connection',
  'content-length', 'cookie', 'date', 'dnt', 'expect', 'host', 'keep-alive', 'origin', 'referer', 'te', 'trailer',
  'transfer-encoding', 'upgrade', 'via', 'user-agent',
]);
const linkifier = new Components.Linkifier.Linkifier(60);

function unpack(text: string): Uint8Array {
  const binary = atob(text);
  const out = new Uint8Array(binary.length);
  for (let at = 0; at < binary.length; ++at) {
    out[at] = binary.charCodeAt(at);
  }
  return out;
}

async function bodyOf(request: Request): Promise<Body> {
  const content = await request.requestContentData();
  const mime = (request.mimeType || '').toLowerCase();
  if (TextUtils.ContentData.ContentData.isError(content)) {
    return {text: '', mime, data: null, note: content.error};
  }
  const packed = content.createdFromBase64;
  const grpc = /grpc-web/.test(mime);
  if (grpc || /protobuf/.test(mime)) {
    let data = packed ? unpack(content.base64) : new TextEncoder().encode(content.text);
    if (/grpc-web-text/.test(mime)) {
      data = unpack(content.text.replace(/\s/g, ''));
    }
    const text = grpc ? Reading.Proto.fromGrpc(data) : Reading.Proto.fromProto(data);
    return text ? {text, mime: 'application/json', data: null, note: ''} : {text: '', mime, data, note: ''};
  }
  if (content.isTextContent) {
    return {text: content.text.replace(/^\)\]\}',?\s*\n/, ''), mime, data: null, note: ''};
  }
  const data = unpack(content.base64);
  if (!/^(image|font|audio|video)\/|font|octet-stream|wasm|zip|pdf/.test(mime)) {
    try {
      const text = new TextDecoder('utf-8', {fatal: true}).decode(data);
      if (!/[\x00-\x08\x0e-\x1a]/.test(text.slice(0, 4000))) {
        return {text, mime, data: null, note: ''};
      }
    } catch {
    }
  }
  return {text: '', mime, data, note: ''};
}

function lastly(url: string): string {
  const {pathname} = new URL(url);
  return pathname.split('/').filter(Boolean).pop() ?? 'answer';
}

function multipart(text: string, type: string): Pair[]|null {
  const boundary = /boundary="?([^";]+)/i.exec(type)?.[1];
  if (!boundary) {
    return null;
  }
  return text.split('--' + boundary).slice(1, -1).map(part => {
    const cut = part.indexOf('\r\n\r\n');
    const head = part.slice(0, cut);
    const name = /name="([^"]*)"/.exec(head)?.[1] ?? '';
    const file = /filename="([^"]*)"/.exec(head)?.[1];
    const kind = /content-type:\s*(\S+)/i.exec(head)?.[1];
    const body = part.slice(cut + 4).replace(/\r\n$/, '');
    return file === undefined ? [name, body] as Pair :
                                [name, `${file || 'no file'}${kind ? `, ${kind}` : ''}, ${bytes(body.length)}`] as Pair;
  });
}

function asMessages(text: string, mime: string): Message[]|null {
  const sure = /ndjson|jsonl|json-seq|x-json-stream/.test(mime);
  if (!sure && !/^\s*[[{]/.test(text)) {
    return null;
  }
  const lines = text.split('\n').map(line => line.replace(/^\x1e/, '').trim()).filter(Boolean);
  if (lines.length < 2 || (!sure && !lines.slice(0, 20).every(line => Reading.Layers.looksLikeJson(line)))) {
    return null;
  }
  return lines.map(line => ({time: 0, way: '', name: '', text: line, size: line.length}));
}

export class RequestReader extends UI.Widget.VBox {
  static step: ((by: number) => void)|null = null;
  static leave: (() => void)|null = null;
  static #side: 'request'|'response' = 'response';
  static #pending: Request|null = null;
  static #query = '';
  static #share: number|null = null;
  readonly #request: Request;
  readonly #head: HTMLElement;
  readonly #causes: HTMLElement;
  readonly #tabs: HTMLElement;
  readonly #columns: HTMLElement;
  readonly #left: HTMLElement;
  readonly #right: HTMLElement;
  readonly #answer: Reading.Reader.Reader;
  readonly #find: HTMLInputElement;
  #other: Request|null = null;
  #trees: Reading.Tree.Tree[] = [];
  #readers: Reading.Reader.Reader[] = [];
  #writing = false;
  #messages: {list: Message[], rows: Reading.Rows.Rows, shown: number[], chosen: number, side: HTMLElement, tell: HTMLElement}|null = null;
  #timer = 0;
  #drawn = '';
  #payload: string|null = null;
  #rendered = false;
  #aim: {line: number, column: number}|null = null;
  readonly #unpacked = new Map<string, boolean>();
  #unheard: (() => void)|null = null;
  #brief: boolean|null = null;

  constructor(request: Request, _calculator?: unknown, tab?: NetworkForward.UIRequestLocation.UIRequestTabs) {
    super({useShadowDom: true});
    this.registerRequiredCSS(Reading.readerStyles, Reading.causeStyles, requestReaderStyles);
    this.#request = request;
    if (RequestReader.#pending && RequestReader.#pending !== request) {
      this.#other = RequestReader.#pending;
    }
    RequestReader.#pending = null;
    if (tab === NetworkForward.UIRequestLocation.UIRequestTabs.RESPONSE ||
        tab === NetworkForward.UIRequestLocation.UIRequestTabs.PREVIEW ||
        tab === NetworkForward.UIRequestLocation.UIRequestTabs.EVENT_SOURCE ||
        tab === NetworkForward.UIRequestLocation.UIRequestTabs.WS_FRAMES) {
      RequestReader.#side = 'response';
    } else if (tab) {
      RequestReader.#side = 'request';
    }
    this.#head = make('div', 'q-head');
    this.#causes = make('div', 'q-causes');
    this.#tabs = make('div', 'q-tabs');
    this.#left = make('div', 'q-side q-request');
    this.#right = make('div', 'q-side q-response');
    this.#answer = new Reading.Reader.Reader();
    this.#find = seek('Find in this request', text => this.#search(text));
    this.#find.value = RequestReader.#query;
    this.#columns = make('div', 'q-columns', this.#left, grip(() => false, () => -this.#left.offsetWidth, size => {
                           RequestReader.#share = Math.max(0.15, Math.min(0.8, -size / this.#columns.clientWidth));
                           this.#fit();
                         }), this.#right);
    put(this.contentElement, this.#head, this.#causes, this.#tabs, this.#columns);
    this.contentElement.classList.add('q-view', 'network-item-view');
    this.contentElement.addEventListener('keydown', event => this.#key(event));
    Reading.Reads.watch(this.contentElement);
    new ResizeObserver(() => this.#fit()).observe(this.contentElement);
    this.#find.addEventListener('keydown', event => {
      if (event.key === 'Enter') {
        event.preventDefault();
        this.#answer.step(event.shiftKey ? -1 : 1);
      } else if (event.key === 'Escape' && this.#find.value) {
        event.stopPropagation();
        this.#find.value = '';
        this.#search('');
      }
    });
    this.#draw(false, true);
  }

  request(): Request {
    return this.#request;
  }

  override shouldHideOnDetach(): boolean {
    return false;
  }

  override wasShown(): void {
    super.wasShown();
    this.#unheard?.();
    this.#unheard = heard(request => {
      if (request === this.#request) {
        this.#drawn = '';
        this.#soon();
      }
    });
    for (const event of this.#events()) {
      this.#request.addEventListener(event, this.#soon, this);
    }
    this.#fit();
    this.#soon();
  }

  override willHide(): void {
    super.willHide();
    this.#unheard?.();
    for (const event of this.#events()) {
      this.#request.removeEventListener(event, this.#soon, this);
    }
  }

  override focus(): void {
    this.#find.focus();
  }

  revealHeader(section: NetworkForward.UIRequestLocation.UIHeaderSection, header: string|undefined): void {
    this.#show(section === NetworkForward.UIRequestLocation.UIHeaderSection.RESPONSE ? 'response' : 'request');
    opened.set(section === NetworkForward.UIRequestLocation.UIHeaderSection.RESPONSE ? 'Response headers' : 'Request headers', true);
    this.#draw();
    if (!header) {
      return;
    }
    const row = [...this.contentElement.querySelectorAll<HTMLElement>('.q-pair')].find(
        one => one.dataset.name?.toLowerCase() === header.toLowerCase());
    row?.scrollIntoView({block: 'center'});
    row?.toggleAttribute('data-lit', true);
  }

  async revealResponseBody(position: SourceFrame.SourceFrame.RevealPosition): Promise<void> {
    this.#show('response');
    const at = typeof position === 'number' ? {lineNumber: position, columnNumber: 0} :
        'from' in position                  ? position.from :
                                              position;
    this.#aim = {line: at.lineNumber, column: at.columnNumber ?? 0};
    await this.#body();
  }

  #events(): SDK.NetworkRequest.Events[] {
    return [
      SDK.NetworkRequest.Events.FINISHED_LOADING,
      SDK.NetworkRequest.Events.REQUEST_HEADERS_CHANGED,
      SDK.NetworkRequest.Events.RESPONSE_HEADERS_CHANGED,
      SDK.NetworkRequest.Events.WEBSOCKET_FRAME_ADDED,
      SDK.NetworkRequest.Events.EVENT_SOURCE_MESSAGE_ADDED,
      SDK.NetworkRequest.Events.DIRECTSOCKET_CHUNK_ADDED,
    ];
  }

  #soon(): void {
    if (!this.#timer) {
      this.#timer = window.setTimeout(() => {
        this.#timer = 0;
        if (Reading.Said.writing()) {
          this.#soon();
        } else if (!this.#writing && !this.#other) {
          this.#draw(true);
        }
      }, 80);
    }
  }

  #wide(): boolean {
    return this.contentElement.clientWidth >= 540;
  }

  #fit(): void {
    this.contentElement.toggleAttribute('data-wide', this.#wide());
    this.contentElement.dataset.side = RequestReader.#side;
    const one = owned(this.#request);
    this.#brief ??= this.#request.finished && this.#request.resourceSize < 200 && !this.#hasMessages();
    const wanted = this.#brief || one?.fields || one?.said ? Math.max(0.4, Math.min(0.58, 340 / this.contentElement.clientWidth)) : 0.4;
    this.#left.style.width = this.#wide() ? `${(RequestReader.#share ?? wanted) * 100}%` : '';
  }

  #show(side: 'request'|'response'): void {
    RequestReader.#side = side;
    const old = this.#tabs.querySelector<HTMLElement>('[aria-selected="true"]');
    const next = this.#tabs.querySelector<HTMLElement>(`[data-side="${side}"]`);
    const glide = next && UI.Motion.glide(this.#tabs, old, next);
    this.#fit();
    for (const one of this.#tabs.children) {
      one.setAttribute('aria-selected', String((one as HTMLElement).dataset.side === side));
    }
    glide?.(side === 'request' ? this.#left : this.#right);
  }

  #search(text: string): void {
    RequestReader.#query = text;
    for (const row of this.contentElement.querySelectorAll<HTMLElement>('.q-pair')) {
      const name = row.dataset.name ?? '';
      const value = row.dataset.value ?? '';
      const fits = !text || `${name} ${value} ${row.dataset.also ?? ''}`.toLowerCase().includes(text.toLowerCase());
      row.toggleAttribute('data-away', !fits);
      const [key, cell] = [row.querySelector('.q-name'), row.querySelector('.q-text')];
      key && put(key, ...mark(name, text));
      cell && put(cell, ...mark(value, text));
      for (const part of row.querySelectorAll<HTMLElement>('.q-part')) {
        put(part.querySelector('.q-name') as Element, ...mark(part.dataset.name ?? '', text));
        put(part.querySelector('.q-text') as Element, ...mark(part.dataset.value ?? '', text));
      }
    }
    for (const tree of this.#trees) {
      void tree.find(text, false);
    }
    for (const reader of [...this.#readers, this.#answer]) {
      reader.find(text);
    }
    if (this.#messages) {
      this.#sift();
    }
  }

  #draw(again = false, first = false): void {
    const request = this.#request;
    this.#drawHead();
    this.#drawCauses();
    if (first) {
      window.setTimeout(() => this.#draw());
      return;
    }
    if (this.#other) {
      void this.#compare(this.#other);
      return;
    }
    const sides = [['request', 'Request'], ['response', this.#hasMessages() ? 'Messages' : 'Response']] as const;
    put(this.#tabs, ...sides.map(([side, name]) => {
      const tab = make('button', 'q-tab tabbed-pane-header-tab', name);
      tab.dataset.side = side;
      tab.setAttribute('role', 'tab');
      tab.setAttribute('aria-selected', String(side === RequestReader.#side));
      tab.addEventListener('click', () => this.#show(side));
      return tab;
    }));
    const key = JSON.stringify([
      request.finished,
      request.failed,
      request.statusCode,
      request.requestHeaders().length,
      request.responseHeaders.length,
      request.blockedRequestCookies().length,
      request.responseCookies.length,
      this.#payload,
    ]);
    if (again && key === this.#drawn) {
      this.#freshMessages();
      return;
    }
    this.#drawn = key;
    this.#trees = [];
    this.#readers = [];
    const payload = make('div', 'q-payload');
    put(this.#left, this.#parameters(), payload, this.#headers('Request headers', request.requestHeaders()), this.#cookies(),
        this.#started(), this.#timing(), this.#general());
    void this.#sent(payload);
    const rest = make('div', 'q-rest', this.#headers('Response headers', request.responseHeaders), this.#early(), this.#setCookies());
    const body = make('div', 'q-body');
    put(this.#right, body, rest);
    void this.#body();
    if (RequestReader.#query) {
      this.#search(RequestReader.#query);
    }
    this.#fit();
  }

  #drawHead(): void {
    const request = this.#request;
    const url = request.parsedURL;
    const code = request.statusCode;
    const streams = this.#hasMessages() && code > 0 && code < 400;
    const bad = (request.failed && !streams) || code >= 400 || (request.blockedReason() !== undefined);
    const word = code ? String(code) : request.failed ? 'Failed' : request.canceled ? 'Cancelled' : 'Waiting';
    const path = url.isValid ? url.path : request.url();
    const query = request.queryString();
    const address = make('div', 'q-address', make('span', 'q-host', url.isValid ? `${url.scheme}://${url.host}${url.port ? ':' + url.port : ''}` : ''),
                         path.split('?')[0], query !== null && make('span', 'q-query', `?${query}`));
    address.addEventListener('contextmenu', event => menu(event, list => {
                                              offer(list, request);
                                              this.#copies(list);
                                            }));
    const facts = [
      request.transferSize ? bytes(request.transferSize) : '',
      request.duration > 0 ? lasting(request.duration * 1000) : '',
      request.fromDiskCache ? 'from the disk cache' : request.cachedInMemory() ? 'from the memory cache' : '',
      request.resourceType().title(),
    ].filter(Boolean);
    const sends = /^https?$/.test(request.scheme) && !this.#socket();
    put(this.#head,
        make('div', 'q-line',
             press('Close', 'cross', () => RequestReader.leave?.()),
             make('span', 'q-method', request.requestMethod), make('span', bad ? 'q-status bad' : 'q-status', word),
             make('span', 'q-facts', ...facts.map(one => make('span', '', one)), this.#asker()), make('span', 'r-gap'),
             press('Previous request', 'chevron-up', () => RequestReader.step?.(-1)),
             press('Next request', 'chevron-down', () => RequestReader.step?.(1)),
             press('Compare with another', 'r-compare', event => this.#compareMenu(event)),
             sends && press('Edit and send again', 'r-send', () => this.#write()),
             press('Copy', 'copy', event => menu(event, list => this.#copies(list)))),
        address, this.#known(), make('div', 'q-find r-seeks', this.#find));
  }

  #known(): HTMLElement|null {
    const one = owned(this.#request, () => {
      this.#drawn = '';
      this.#soon();
    });
    return one && line(one);
  }

  #asker(): HTMLElement|null {
    const info = Logs.NetworkLog.NetworkLog.instance().initiatorInfoForRequest(this.#request);
    const target = SDK.NetworkManager.NetworkManager.forRequest(this.#request)?.target() ?? null;
    const frame = Reading.Cause.ownFrame(info.stack);
    return frame &&
        linkifier.linkifyScriptLocation(target, frame.scriptId, frame.url as never, frame.lineNumber, {columnNumber: frame.columnNumber});
  }

  #drawCauses(): void {
    put(this.#causes, ...causes(this.#request).map(one => {
      const box = make('div', one.quiet ? 'q-cause quiet' : 'q-cause', glyph(one.quiet ? 'info' : 'warning'),
                       make('div', '', one.text, one.line && make('button', 'q-code', one.line),
                            one.see && act(one.seeName ?? 'Show', () => void this.#go(one.see as Request), 'quiet')));
      const line = box.querySelector<HTMLElement>('.q-code');
      if (line) {
        line.title = 'Copy';
        line.addEventListener('click', () => {
          copy(one.line as string);
          line.dataset.done = 'Copied';
          window.setTimeout(() => delete line.dataset.done, 1200);
        });
      }
      return box;
    }));
  }

  async #go(request: Request): Promise<void> {
    await Common.Revealer.reveal(NetworkForward.UIRequestLocation.UIRequestLocation.tab(
        request, NetworkForward.UIRequestLocation.UIRequestTabs.HEADERS_COMPONENT));
  }

  #section(name: string, begin: boolean, many: string, tools: Reading.Kit.Kid[], fill: () => Reading.Kit.Kid[], peek = ''): HTMLElement {
    const box = make('section', 'q-section');
    const inside = make('div', 'q-inside');
    const title = make('button', 'q-title', glyph('chevron-right'), name, many && make('span', '', many), make('span', 'q-peek', peek));
    const draw = (): void => {
      const on = opened.get(name) ?? begin;
      title.setAttribute('aria-expanded', String(on));
      box.toggleAttribute('data-open', on);
      put(inside, ...(on ? fill() : []));
    };
    title.addEventListener('click', () => {
      opened.set(name, !(opened.get(name) ?? begin));
      draw();
      RequestReader.#query && this.#search(RequestReader.#query);
    });
    put(box, make('div', 'q-top', title, ...tools), inside);
    draw();
    return box;
  }

  #pairs(pairs: readonly Pair[], way: 'sent'|'got'|'' = ''): HTMLElement {
    const box = make('div', 'q-pairs');
    for (const [name, value, note] of pairs) {
      const row = make('div', 'q-pair');
      const from = Reading.Decode.sure(value, name, way !== '') ? Reading.Decode.read(value, name, way !== '') : null;
      const id = `${way} ${name} ${value}`;
      const isOpen = (): boolean => from !== null && (this.#unpacked.get(id) ?? from.first ?? false);
      const turn = (): void => {
        Reading.Reads.hide();
        this.#unpacked.set(id, !isOpen());
        draw();
        RequestReader.#query && this.#search(RequestReader.#query);
      };
      const draw = (): void => {
        const now = isOpen() ? Reading.Decode.read(value, name, way !== '') : null;
        const key = make('span', 'q-name', name);
        if (now) {
          put(row, key, make('div', 'q-value', make('span', 'q-kind', Reading.Reads.headline(now), make('button', 'q-raw', 'Raw')),
                             note && make('span', 'q-note', note)),
              ...now.rows.map(one => {
                const says = way ? Reading.Said.pick(one.note, told(this.#request, way, `${name}.${one.name}`)) : one.note ?? '';
                const deep = make('span', 'q-name', one.name);
                deep.style.setProperty('--q-deep', String((one.deep ?? 0) + 1));
                const part = make('div', 'q-part', deep,
                                  make('div', 'q-value', make('span', 'q-text', one.value), one.value && says && ' ',
                                       says && Reading.Said.hold(make('span', one.bad ? 'q-means bad' : 'q-means', Reading.Said.textOf(says)), says),
                                       Reading.Said.sign(says)));
                part.dataset.name = one.name;
                part.dataset.value = one.value;
                return part;
              }));
          row.querySelector('.q-raw')?.addEventListener('click', turn);
          return;
        }
        const says = way ? Reading.Said.pick(Reading.Means.means(name, value, way === 'sent'), told(this.#request, way, name)) : '';
        const text = make('span', 'q-text', value);
        put(row, key, make('div', 'q-value', text, says && ' ', says && Reading.Said.hold(make('span', 'q-means', Reading.Said.textOf(says)), says), Reading.Said.sign(says), note && make('span', 'q-note', note)));
        if (from && Reading.Reads.sign(text, {text: value, name, header: way !== ''})) {
          text.toggleAttribute('data-long', value.length > 120);
          text.toggleAttribute('data-whole', this.#unpacked.has(id));
          text.addEventListener('click', () => {
            if (!this.#marked()) {
              turn();
            }
          });
        }
      };
      row.dataset.name = name;
      row.dataset.value = value;
      if (from) {
        row.dataset.also = from.text;
      }
      draw();
      row.addEventListener('contextmenu', event => {
        const marked = this.#marked();
        const part = event.composedPath().find((one): one is HTMLElement => one instanceof HTMLElement && one.matches('.q-part'));
        const [key, text] = part ? [part.dataset.name ?? '', part.dataset.value ?? ''] : [name, value];
        Reading.Reads.hide();
        menu(event, list => {
          const clip = list.clipboardSection();
          const item = (title: string, what: () => string): void => {
            clip.appendItem(title, () => copy(what()), {jslogContext: 'copy'});
          };
          marked && item('Copy selection', () => marked);
          item('Copy value', () => text);
          item('Copy name', () => key);
          item('Copy name and value', () => `${key}: ${text}`);
          item('Copy all of these', () => pairs.map(one => `${one[0]}: ${one[1]}`).join('\n'));
          Reading.Said.items(list, event);
          if (from) {
            const more = list.debugSection();
            more.appendItem(isOpen() ? 'Show raw' : 'Show decoded', turn, {jslogContext: 'decode'});
            more.appendItem('Copy decoded', () => copy(from.text), {jslogContext: 'copy'});
          }
        });
      });
      box.append(row);
    }
    return box;
  }

  #marked(): string {
    const root = this.contentElement.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null};
    return root.getSelection?.()?.toString() ?? '';
  }

  #general(): HTMLElement {
    const request = this.#request;
    const protocol: Record<string, string> = {h2: 'HTTP/2', h3: 'HTTP/3', 'http/1.1': 'HTTP/1.1', 'http/1.0': 'HTTP/1.0'};
    const pairs: Pair[] = [
      ['Request URL', request.url()],
      ['Request method', request.requestMethod],
      ['Status code', request.statusCode ? `${request.statusCode} ${request.getInferredStatusText()}`.trim() : ''],
      ['Remote address', request.remoteAddress()],
      ['Protocol', protocol[request.protocol] ?? request.protocol],
      ['Priority', request.priority() ?? ''],
      ['Referrer policy', request.referrerPolicy() ?? ''],
      ['Started', request.issueTime() > 0 ? when(request.pseudoWallTime(request.startTime) * 1000) : ''],
    ];
    return this.#section('General', true, '', [], () => [this.#pairs(pairs.filter(one => one[1]))]);
  }

  #tree(text: string, tallest = 420, sent = false): HTMLElement {
    const tree = new Reading.Tree.Tree();
    tree.tell = sent ? owned(this.#request)?.fields ?? null : null;
    tree.fit(tallest);
    this.#trees.push(tree);
    window.queueMicrotask(() => tree.set(Reading.Json.Json.parse(text)));
    return tree.element;
  }

  #parameters(): HTMLElement|null {
    const query = this.#request.queryString();
    if (!query) {
      return null;
    }
    const text = Reading.Layers.formToJson(query);
    const many = Reading.Json.Json.parse(text).count(0);
    return this.#section('Query parameters', true, count(many), [], () => [this.#tree(text, 420, true)]);
  }

  async #sent(box: HTMLElement): Promise<void> {
    const text = await this.#request.requestFormData();
    if (this.#payload === null && text) {
      this.#payload = text;
    }
    if (!text) {
      return;
    }
    const type = this.#request.requestContentType() ?? '';
    const parts = /multipart\/form-data/i.test(type) ? multipart(text, type) : null;
    put(box, this.#section('Payload', true, bytes(text.length), [], () => {
          if (parts) {
            return [this.#pairs(parts)];
          }
          if (/x-www-form-urlencoded/i.test(type)) {
            return [this.#tree(Reading.Layers.formToJson(text), 420, true)];
          }
          const data = /[\x00-\x08\x0e-\x1f]/.test(text) ? Uint8Array.from(text, one => one.charCodeAt(0)) : null;
          const read = data && (/grpc/i.test(type) ? Reading.Proto.fromGrpc(data) : /protobuf/i.test(type) ? Reading.Proto.fromProto(data) : null);
          if (read) {
            return [this.#tree(read, 640)];
          }
          if (data) {
            const reader = new Reading.Reader.Reader();
            reader.element.style.height = `${Math.min(300, 40 + Math.ceil(data.length / 8) * 20)}px`;
            window.queueMicrotask(() => reader.show({text: '', bytes: data}));
            return [reader.element];
          }
          const open = Reading.Layers.open(text);
          if (open.tree) {
            return [this.#tree(open.text, 640, true)];
          }
          const reader = new Reading.Reader.Reader();
          reader.finds = false;
          this.#readers.push(reader);
          reader.element.style.height = `${Math.min(360, 40 + text.split('\n').length * 20 + Math.floor(text.length / 40) * 20)}px`;
          window.queueMicrotask(() => reader.show({text, mime: type.split(';')[0]}));
          return [reader.element];
        }));
    RequestReader.#query && this.#search(RequestReader.#query);
  }

  #headers(name: string, list: readonly SDK.NetworkRequest.NameValue[]): HTMLElement|null {
    if (!list.length) {
      return null;
    }
    const pairs = list.map(one => [one.name, one.value] as Pair);
    const own = press('Copy all of them', 'copy', () => copy(pairs.map(one => `${one[0]}: ${one[1]}`).join('\n')));
    const mime = name.startsWith('Response') ? this.#request.responseHeaderValue('content-type') ?? '' : '';
    return this.#section(name, name.startsWith('Request'), count(list.length), [own],
                         () => [this.#pairs(pairs, name.startsWith('Request') ? 'sent' : 'got')], mime);
  }

  #early(): HTMLElement|null {
    const list = this.#request.earlyHintsHeaders;
    return list.length ? this.#headers('Early hints', list) : null;
  }

  #cookies(): HTMLElement|null {
    const sent = this.#request.includedRequestCookies();
    const held = this.#request.blockedRequestCookies();
    if (!sent.length && !held.length) {
      return null;
    }
    const pairs: Pair[] = [
      ...held.map(one => [
                one.cookie.name(),
                one.cookie.value(),
                `Not sent. ${one.blockedReasons.map(reason => Reading.Cookies.kept(reason, crumb(one.cookie), this.#request.url())).join(' ')}`,
              ] as Pair),
      ...sent.map(one => [one.cookie.name(), one.cookie.value()] as Pair),
    ];
    return this.#section('Cookies', true, held.length ? `${sent.length} sent, ${held.length} not` : count(sent.length), [],
                         () => [this.#pairs(pairs)]);
  }

  #setCookies(): HTMLElement|null {
    const good = this.#request.nonBlockedResponseCookies();
    const bad = this.#request.blockedResponseCookies();
    if (!good.length && !bad.length) {
      return null;
    }
    const line = (cookie: SDK.Cookie.Cookie): string => {
      const one = crumb(cookie);
      return [
        one.domain && `for ${one.domain}${one.path || ''}`,
        cookie.session() ? 'until the browser closes' :
                           cookie.expiresDate(new Date()) && `until ${when(Number(cookie.expiresDate(new Date())))}`,
        one.secure && 'Secure',
        one.httpOnly && 'HttpOnly',
        one.sameSite && `SameSite=${one.sameSite}`,
      ].filter(Boolean).join(', ');
    };
    const pairs: Pair[] = [
      ...bad.map(one => [
               one.cookie?.name() ?? one.cookieLine.split('=')[0],
               one.cookie?.value() ?? one.cookieLine.split(';')[0].split('=').slice(1).join('='),
               `Refused. ${one.blockedReasons.map(reason => Reading.Cookies.refused(reason, one.cookie ? crumb(one.cookie) : {name: one.cookieLine.split('=')[0], domain: /domain=([^;]+)/i.exec(one.cookieLine)?.[1]}, this.#request.url())).join(' ')}`,
             ] as Pair),
      ...good.map(one => [one.name(), one.value(), line(one)] as Pair),
    ];
    return this.#section('Set-Cookie', bad.length > 0, bad.length ? `${good.length} kept, ${bad.length} refused` : count(good.length),
                         [], () => [this.#pairs(pairs)]);
  }

  #started(): HTMLElement|null {
    const request = this.#request;
    const log = Logs.NetworkLog.NetworkLog.instance();
    const info = log.initiatorInfoForRequest(request);
    const target = SDK.NetworkManager.NetworkManager.forRequest(request)?.target() ?? null;
    return this.#section('Initiator', true, '', [], () => {
      const rows: HTMLElement[] = [];
      if (info.stack) {
        const box = make('div');
        void Reading.Cause.cause(info.stack, target).then(stack => put(box, stack));
        rows.push(make('div', 'q-group', 'Request call stack'), box);
      } else {
        const names: Record<string, string> = {
          parser: 'Parser',
          redirect: 'Redirect',
          preflight: 'Preflight',
          preload: 'Preload',
          signedExchange: 'SignedExchange',
          other: 'Other',
          script: 'Script',
        };
        const kind = info.type as string;
        const link = info.lineNumber !== undefined && info.url ?
            linkifier.linkifyScriptLocation(target, info.scriptId, info.url, info.lineNumber, {columnNumber: info.columnNumber}) :
            info.url ? Components.Linkifier.Linkifier.linkifyURL(info.url, {text: lastly(info.url)}) :
                       null;
        rows.push(make('div', 'q-frame', make('span', 'q-name', names[kind] ?? kind), link));
      }
      const graph = log.initiatorGraphForRequest(request);
      if (graph.initiators.size > 1 || graph.initiated.size > 0) {
        rows.push(make('div', 'q-group', 'Request initiator chain'), ...this.#chain(graph));
      }
      return rows;
    });
  }

  #chain(graph: Logs.NetworkLog.InitiatorGraph): HTMLElement[] {
    const request = this.#request;
    const rows: HTMLElement[] = [];
    const below = new Map<Request, Request[]>();
    for (const [one, by] of graph.initiated) {
      if (one !== request) {
        below.set(by, [...(below.get(by) ?? []), one]);
      }
    }
    const row = (one: Request, deep: number): void => {
      const line = make('button', 'q-link', one.url());
      line.style.setProperty('--q-deep', String(Math.min(deep, 12)));
      one === request ? line.setAttribute('aria-current', 'true') : line.addEventListener('click', () => void this.#go(one));
      line.addEventListener('contextmenu', event => menu(event, list => {
                                             list.clipboardSection().appendItem('Copy URL', () => copy(one.url()), {jslogContext: 'copy'});
                                           }));
      rows.push(line);
    };
    const initiators = [...graph.initiators].reverse();
    initiators.forEach(row);
    const seen = new Set(initiators);
    const down = (one: Request, deep: number): void => {
      for (const next of below.get(one) ?? []) {
        if (!seen.has(next)) {
          seen.add(next);
          row(next, deep);
          down(next, deep + 1);
        }
      }
    };
    down(request, initiators.length);
    const first = 50;
    return rows.length > first + 10 ?
        [...rows.slice(0, first), ...Reading.Cause.fold(`Show ${count(rows.length - first)} more`, '', async () => rows.slice(first))] :
        rows;
  }

  #timing(): HTMLElement|null {
    const spans = course(this.#request);
    const total = this.#request.duration * 1000;
    if (!spans.length) {
      return null;
    }
    const bars = (list: readonly Span[]): HTMLElement[] => list.flatMap(one => {
      const bar = make('span', 'q-bar');
      const end = Math.max(...spans.map(span => span.from + span.long));
      bar.style.setProperty('--q-from', `${one.from / end * 100}%`);
      bar.style.setProperty('--q-long', `${one.long / end * 100}%`);
      return [make('div', 'q-span', make('span', '', one.name), bar, make('span', 'q-long', lasting(one.long))), ...bars(one.inner ?? [])];
    });
    const server = (this.#request.serverTimings ?? []).map(
        one => [one.metric, [one.value === null ? '' : lasting(one.value), one.description ?? ''].filter(Boolean).join(', ')] as Pair);
    return this.#section('Timing', true, lasting(total), [], () => [
      make('div', 'q-spans', ...bars(spans)),
      server.length > 0 && make('div', 'q-async', 'Measured by the server'),
      server.length > 0 && this.#pairs(server),
    ]);
  }

  #socket(): boolean {
    const type = this.#request.resourceType();
    return type === Common.ResourceType.resourceTypes.WebSocket || type === Common.ResourceType.resourceTypes.DirectSocket;
  }

  #hasMessages(): boolean {
    return this.#socket() || this.#request.mimeType === 'text/event-stream';
  }

  async #body(): Promise<void> {
    const request = this.#request;
    const box = this.#right.querySelector<HTMLElement>('.q-body');
    if (!box) {
      return;
    }
    if (this.#hasMessages()) {
      this.#drawMessages(box, this.#collect());
      return;
    }
    if (!request.finished && !request.failed) {
      put(box, make('div', 'r-none', request.statusCode ? 'The answer is on its way' : 'No answer yet'));
      return;
    }
    const late = window.setTimeout(() => put(box, make('div', 'r-none', `Fetching ${bytes(request.resourceSize)}`)), 250);
    const body = await bodyOf(request);
    window.clearTimeout(late);
    if (this.#writing || this.#other || !box.isConnected) {
      return;
    }
    if (body.data) {
      this.#bytes(box, body, body.data);
      return;
    }
    if (!body.text) {
      const empty = request.statusCode === 204 || request.statusCode === 304 || !body.note;
      const text = request.failed ? 'No answer arrived' : empty ? 'The answer is empty' : 'The browser no longer has this body';
      put(box, make('div', 'r-none', request.corsErrorStatus() ? 'The browser threw the answer away' : text));
      return;
    }
    const list = asMessages(body.text, body.mime);
    if (list) {
      this.#drawMessages(box, list);
      return;
    }
    const reader = this.#answer;
    reader.finds = false;
    reader.more = () => [
      ...(/html/.test(body.mime) ? [this.#render(box, body.text)] : []),
      press('Save as a file', 'download', () => save(lastly(request.url()), body.text)),
    ];
    put(box, reader.element);
    if (this.#rendered && /html/.test(body.mime)) {
      this.#frame(box, body.text);
      return;
    }
    reader.show({text: body.text, mime: body.mime, name: request.requestId()}, true);
    if (RequestReader.#query) {
      reader.find(RequestReader.#query, false);
    }
    if (this.#aim) {
      const lines = body.text.split('\n');
      const line = lines[this.#aim.line] ?? '';
      const word = /[\w-]+/.exec(line.slice(this.#aim.column))?.[0];
      this.#aim = null;
      word && reader.find(word);
    }
  }

  #render(box: HTMLElement, text: string): HTMLElement {
    const button = press(this.#rendered ? 'Show the code' : 'Show the page', 'eye', () => {
      this.#rendered = !this.#rendered;
      void this.#body();
      this.#rendered && this.#frame(box, text);
    });
    button.toggleAttribute('data-on', this.#rendered);
    return button;
  }

  #frame(box: HTMLElement, text: string): void {
    const frame = make('iframe', 'q-page');
    frame.setAttribute('sandbox', '');
    frame.setAttribute('csp', 'default-src \'none\';img-src data:;style-src \'unsafe-inline\'');
    frame.src = `data:text/html;charset=utf-8,${encodeURIComponent(text)}`;
    put(box, make('div', 'r-bar', make('span', 'r-note', 'Without scripts, and without loading anything'), this.#render(box, text)), frame);
  }

  #bytes(box: HTMLElement, body: Body, data: Uint8Array): void {
    const request = this.#request;
    const packed = (): string => `data:${body.mime || 'application/octet-stream'};base64,${btoa(Array.from(data, one => String.fromCharCode(one)).join(''))}`;
    const tools = (...words: string[]): HTMLElement =>
        make('div', 'r-bar', make('span', 'r-hint', words.filter(Boolean).join(', ')), make('span', 'r-gap'),
             press('Save as a file', 'download', () => save(lastly(request.url()), packed().split(',')[1], true)));
    if (/^image\//.test(body.mime)) {
      const image = make('img');
      const bar = tools(body.mime, bytes(data.length));
      image.addEventListener('load', () => put(bar.firstElementChild as Element, `${image.naturalWidth} × ${image.naturalHeight}, ${body.mime}, ${bytes(data.length)}`));
      image.addEventListener('error', () => put(bar.firstElementChild as Element, `This can't be shown as a picture, ${bytes(data.length)}`));
      image.src = packed();
      put(box, bar, make('div', 'q-board', image));
      return;
    }
    if (/font/.test(body.mime) || request.resourceType() === Common.ResourceType.resourceTypes.Font) {
      const name = `q-font-${request.requestId().replace(/\W/g, '-')}`;
      const face = new FontFace(name, data.slice().buffer);
      const bar = tools(body.mime, bytes(data.length));
      const sheet = make('div', 'q-font');
      put(box, bar, sheet);
      face.load().then(() => {
        document.fonts.add(face);
        sheet.style.fontFamily = name;
        put(sheet, ...[['32px', 'Hamburgefonstiv'], ['20px', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'], ['20px', 'abcdefghijklmnopqrstuvwxyz'], ['20px', '0123456789 € $ % & ? !'], ['20px', 'áàâäãåæçéèêëíñóöøœßúü'], ['14px', 'The bread comes from the oven before nine, still warm.']].map(([size, text]) => {
              const line = make('div', '', text);
              line.style.fontSize = size;
              return line;
            }));
      }, () => {
        const reader = new Reading.Reader.Reader();
        const first = new TextDecoder('latin1').decode(data.subarray(0, 4)).replace(/[^\x20-\x7e]/g, '.');
        put(sheet, make('div', 'q-cause', glyph('warning'), make('div', '', `This is not a font the browser can read, although it came with status ${request.statusCode}. It begins with “${first}”.`)), reader.element);
        sheet.classList.add('broken');
        reader.show({text: '', bytes: data});
      });
      return;
    }
    if (/^(audio|video)\//.test(body.mime)) {
      const media = make(body.mime.startsWith('audio') ? 'audio' : 'video', 'q-media');
      media.controls = true;
      media.src = packed();
      put(box, tools(body.mime, bytes(data.length)), media);
      return;
    }
    const reader = new Reading.Reader.Reader();
    put(box, tools(body.mime || 'no Content-Type', bytes(data.length)), reader.element);
    reader.show({text: '', bytes: data});
  }

  #collect(): Message[] {
    const request = this.#request;
    if (request.mimeType === 'text/event-stream') {
      return request.eventSourceMessages().map(one => ({
                                                 time: one.time * 1000,
                                                 way: 'got',
                                                 name: one.eventName,
                                                 text: one.data,
                                                 size: one.data.length,
                                               }));
    }
    const chunks = request.directSocketChunks();
    if (chunks.length) {
      return chunks.map(one => ({
                          time: one.timestamp * 1000,
                          way: String(one.type) === 'send' ? 'sent' : 'got',
                          name: '',
                          text: one.data,
                          size: one.data.length,
                        }));
    }
    return request.frames().map(one => {
      const type = one.type as string;
      const binary = one.opCode === 2;
      return {
        time: one.time * 1000,
        way: type === 'send' ? 'sent' : type === 'receive' ? 'got' : '',
        name: binary ? 'binary' : one.opCode === 8 ? 'close' : one.opCode === 9 ? 'ping' : one.opCode === 10 ? 'pong' : '',
        text: one.text,
        size: binary ? Math.floor(one.text.length * 3 / 4) : one.text.length,
        bad: type === 'error',
      };
    });
  }

  #drawMessages(box: HTMLElement, list: Message[]): void {
    const clock = (ms: number): string => {
      const date = new Date(ms);
      return `${date.toTimeString().slice(0, 8)}.${String(date.getMilliseconds()).padStart(3, '0')}`;
    };
    const rows = new Reading.Rows.Rows(24, (index, row) => {
      const messages = this.#messages;
      const at = messages?.shown[index] ?? 0;
      const one = messages?.list[at];
      if (!messages || !one) {
        return;
      }
      row.classList.add('q-message');
      row.toggleAttribute('data-chosen', messages.chosen === at);
      row.toggleAttribute('data-bad', Boolean(one.bad));
      const query = RequestReader.#query.toLowerCase();
      const where = query ? one.text.toLowerCase().indexOf(query) : -1;
      const text = one.text.slice(Math.max(0, where - 20), Math.max(0, where - 20) + 400).replace(/\s+/g, ' ');
      put(row, one.time ? make('span', 'q-time', clock(one.time)) : make('span', 'q-time', String(at + 1)),
          one.way && glyph(one.way === 'sent' ? 'r-sent' : 'r-got', one.way),
          one.name && one.name !== 'message' && make('span', 'r-chip', one.name),
          make('span', 'q-first', ...mark(text, RequestReader.#query)), make('span', 'q-size', bytes(one.size)));
    });
    const side = make('div', 'q-one');
    const tell = make('span', 'r-hint');
    this.#messages = {list, rows, shown: list.map((_, index) => index), chosen: -1, side, tell};
    const choose = (index: number): void => {
      const messages = this.#messages;
      if (!messages || index < 0 || index >= messages.shown.length) {
        return;
      }
      messages.chosen = messages.shown[index];
      rows.redraw();
      rows.reveal(index);
      const one = messages.list[messages.chosen];
      const reader = this.#answer;
      reader.finds = false;
      reader.more = null;
      put(side, reader.element);
      side.toggleAttribute('data-on', true);
      reader.show(one.name === 'binary' ? {text: '', bytes: unpack(one.text)} : {text: one.text, name: String(messages.chosen)});
      RequestReader.#query && reader.find(RequestReader.#query, false);
    };
    rows.element.addEventListener('mousedown', event => choose(rows.indexOf(event)));
    rows.element.addEventListener('contextmenu', event => {
      const messages = this.#messages;
      const index = rows.indexOf(event);
      if (!messages || index < 0) {
        return;
      }
      menu(event, menuList => {
        menuList.clipboardSection().appendItem('Copy message', () => copy(messages.list[messages.shown[index]].text), {jslogContext: 'copy'});
        menuList.clipboardSection().appendItem(`Copy all ${count(messages.shown.length)}`,
                                               () => copy(messages.shown.map(at => messages.list[at].text).join('\n')), {jslogContext: 'copy'});
      });
    });
    rows.element.addEventListener('keydown', event => {
      const messages = this.#messages;
      const by = event.key === 'ArrowDown' ? 1 : event.key === 'ArrowUp' ? -1 : 0;
      if (by && messages) {
        event.preventDefault();
        event.stopPropagation();
        choose(Math.max(0, messages.shown.indexOf(messages.chosen) + by));
      }
    });
    put(box, make('div', 'r-bar', tell), rows.element, side);
    this.#sift();
  }

  #sift(): void {
    const messages = this.#messages;
    if (!messages) {
      return;
    }
    const query = RequestReader.#query.toLowerCase();
    messages.shown = messages.list.flatMap((one, index) => !query || one.text.toLowerCase().includes(query) ||
                                                   one.name.toLowerCase().includes(query) ? [index] : []);
    const all = messages.list.length;
    const sent = messages.list.filter(one => one.way === 'sent').length;
    const open = this.#hasMessages() && !this.#request.finished && !this.#request.failed;
    messages.tell.textContent = [
      query ? `${count(messages.shown.length)} of ${count(all)}` : `${count(all)} message${all === 1 ? '' : 's'}`,
      sent ? `${count(sent)} sent` : '',
      this.#hasMessages() ? open ? 'still open' : 'closed' : '',
    ].filter(Boolean).join(', ');
    messages.rows.fill(messages.shown.length);
  }

  #freshMessages(): void {
    const messages = this.#messages;
    if (!messages || !this.#hasMessages()) {
      return;
    }
    const list = this.#collect();
    if (list.length === messages.list.length && !this.#request.finished) {
      return;
    }
    const box = messages.rows.element;
    const pinned = box.scrollTop + box.clientHeight >= box.scrollHeight - 30;
    messages.list = list;
    this.#sift();
    if (pinned && messages.chosen < 0) {
      messages.rows.reveal(messages.shown.length - 1);
    }
  }

  #copies(list: UI.ContextMenu.ContextMenu): void {
    const request = this.#request;
    const item = (name: string, go: () => unknown): void => {
      list.clipboardSection().appendItem(name, () => void (async () => copy(String(await go())))(), {jslogContext: 'copy'});
    };
    item('Copy address', () => request.url());
    item('Copy as cURL', () => NetworkLogView.generateCurlCommand(request, 'unix'));
    item('Copy as fetch', () => this.#asFetch());
    item('Copy response', async () => (await bodyOf(request)).text);
    item('Copy request and response', () => this.#asText());
  }

  async #asFetch(): Promise<string> {
    const headers = this.#free();
    const body = await this.#request.requestFormData();
    const options: Record<string, unknown> = {
      method: this.#request.requestMethod,
      headers: Object.fromEntries(headers),
      ...(body ? {body} : {}),
      ...(this.#request.includedRequestCookies().length ? {credentials: 'include'} : {}),
    };
    return `await fetch(${JSON.stringify(this.#request.url())}, ${JSON.stringify(options, null, 2)});`;
  }

  async #asText(): Promise<string> {
    const request = this.#request;
    const lines = (list: readonly SDK.NetworkRequest.NameValue[]): string => list.map(one => `${one.name}: ${one.value}`).join('\n');
    const sent = await request.requestFormData();
    const body = await bodyOf(request);
    return [
      `${request.requestMethod} ${request.url()}\n${lines(request.requestHeaders())}`,
      sent,
      request.statusCode ? `${request.statusCode} ${request.getInferredStatusText()}\n${lines(request.responseHeaders)}` :
                           causes(request).map(one => `${one.text} ${one.line ?? ''}`).join('\n'),
      body.data ? `(${bytes(body.data.length)}, ${body.mime})` : body.text,
    ].filter(Boolean).join('\n\n');
  }

  #free(): Array<[string, string]> {
    return this.#request.requestHeaders()
        .filter(({name}) => !/^(:|sec-|proxy-)/i.test(name) && !FORBIDDEN.has(name.toLowerCase()))
        .map(({name, value}) => [name, value]);
  }

  #write(): void {
    const request = this.#request;
    this.#writing = true;
    this.contentElement.toggleAttribute('data-writing', true);
    const method = make('button', 'q-pick', request.requestMethod, glyph('chevron-down', 'small'));
    let verb = request.requestMethod;
    method.addEventListener('click', event => menu(event, list => {
                                         for (const one of ['GET', 'POST', 'PUT', 'PATCH', 'DELETE', 'HEAD', 'OPTIONS']) {
                                           list.defaultSection().appendCheckboxItem(one, () => {
                                             verb = one;
                                             put(method, one, glyph('chevron-down', 'small'));
                                           }, {checked: verb === one, jslogContext: 'method'});
                                         }
                                       }));
    const area = (text: string, name: string, rows: number): HTMLTextAreaElement => {
      const field = make('textarea', 'q-area');
      field.value = text;
      field.rows = rows;
      field.spellcheck = false;
      field.setAttribute('aria-label', name);
      return field;
    };
    const url = area(request.url(), 'Address', 2);
    const free = this.#free();
    const headers = area(free.map(([name, value]) => `${name}: ${value}`).join('\n'), 'Headers', Math.max(3, Math.min(10, free.length + 1)));
    const body = new Reading.Reader.Reader();
    body.save = async () => null;
    const wrong = make('div', 'q-cause');
    wrong.hidden = true;
    const fail = (text: string): void => {
      wrong.hidden = false;
      put(wrong, glyph('warning'), make('div', '', text));
    };
    const leave = (): void => {
      this.#writing = false;
      this.contentElement.toggleAttribute('data-writing', false);
      this.#drawn = '';
      this.#draw();
    };
    const send = async(): Promise<void> => {
      let address: URL;
      try {
        address = new URL(url.value.trim(), request.documentURL || undefined);
      } catch {
        fail('This is not an address.');
        return;
      }
      const list: Array<[string, string]> = [];
      for (const line of headers.value.split('\n').filter(one => one.trim())) {
        const cut = line.indexOf(':', 1);
        if (cut < 0) {
          fail(`There is no colon in the header “${line}”.`);
          return;
        }
        list.push([line.slice(0, cut).trim(), line.slice(cut + 1).trim()]);
      }
      const text = body.result();
      if (text && (verb === 'GET' || verb === 'HEAD')) {
        fail(`${verb} can't carry a payload. Choose POST, or empty it.`);
        return;
      }
      const log = Logs.NetworkLog.NetworkLog.instance();
      const seen = (event: Common.EventTarget.EventTargetEvent<{request: Request}>): void => {
        const next = event.data.request;
        if (next.url() === address.href.replace(/#.*/, '') || next.url() === address.href) {
          log.removeEventListener(Logs.NetworkLog.Events.RequestAdded, seen);
          void this.#go(next);
        }
      };
      log.addEventListener(Logs.NetworkLog.Events.RequestAdded, seen);
      window.setTimeout(() => log.removeEventListener(Logs.NetworkLog.Events.RequestAdded, seen), 10000);
      const answer = await this.#send(address.href, verb, list, text);
      if (answer) {
        log.removeEventListener(Logs.NetworkLog.Events.RequestAdded, seen);
        fail(answer);
      }
    };
    put(this.#columns, make('div', 'q-form',
                            make('div', 'q-line', method, make('span', 'r-gap'), act('Cancel', leave, 'quiet'), act('Send', () => void send(), 'main')),
                            wrong, url, make('div', 'q-label', 'Headers', make('span', '', 'The browser adds cookies, origin and the like itself')), headers,
                            make('div', 'q-label', 'Payload'), body.element));
    this.contentElement.querySelector('.q-form')?.addEventListener('keydown', event => {
      if (event instanceof KeyboardEvent && event.key === 'Enter' && command(event)) {
        event.preventDefault();
        event.stopPropagation();
        void send();
      } else if (event instanceof KeyboardEvent && event.key === 'Escape') {
        event.stopPropagation();
        leave();
      }
    }, {capture: true});
    void request.requestFormData().then(text => {
      body.show({text: text ?? '', mime: request.requestContentType()?.split(';')[0], name: 'payload'});
      body.edit(false);
      url.focus();
    });
  }

  async #send(url: string, method: string, headers: Array<[string, string]>, body: string): Promise<string|null> {
    const request = this.#request;
    const manager = SDK.NetworkManager.NetworkManager.forRequest(request);
    const frame = request.frameId ? SDK.FrameManager.FrameManager.instance().getFrame(request.frameId) : null;
    const target = frame?.resourceTreeModel().target() ?? manager?.target();
    const id = frame?.id ?? target?.model(SDK.ResourceTreeModel.ResourceTreeModel)?.mainFrame?.id;
    if (!target || !id) {
      return 'The page that sent it is gone.';
    }
    const world = await target.pageAgent().invoke_createIsolatedWorld({frameId: id, worldName: 'DevToolsKept'});
    if (world.getError()) {
      return 'The page that sent it is gone.';
    }
    const cookies = request.includedRequestCookies().length > 0 || request.isSameSite() !== false;
    const go = (address: string, options: string): string => {
      try {
        void fetch(address, JSON.parse(options)).then(answer => answer.arrayBuffer()).catch(() => {});
        return '';
      } catch (wrong) {
        return String(wrong);
      }
    };
    const options = {method, headers, credentials: cookies ? 'include' : 'same-origin', ...(body ? {body} : {})};
    const answer = await target.runtimeAgent().invoke_callFunctionOn({
      functionDeclaration: go.toString(),
      executionContextId: world.executionContextId,
      arguments: [{value: url}, {value: JSON.stringify(options)}],
      returnByValue: true,
      silent: true,
    });
    return answer.getError() ?? (answer.exceptionDetails ? 'The page did not take it.' : String(answer.result.value) || null);
  }

  #compareMenu(event: MouseEvent): void {
    const request = this.#request;
    const {pathname, origin} = new URL(request.url());
    const same = Logs.NetworkLog.NetworkLog.instance().requests().filter(one => {
      const url = one.parsedURL;
      return one !== request && url.isValid && one.url().startsWith(origin) && new URL(one.url()).pathname === pathname &&
          one.requestMethod === request.requestMethod;
    });
    menu(event, list => {
      for (const one of same.slice(-12).reverse()) {
        const time = new Date(one.pseudoWallTime(one.startTime) * 1000).toTimeString().slice(0, 8);
        const query = one.queryString();
        list.defaultSection().appendItem(`${time}  ${one.statusCode || 'failed'}  ${lastly(one.url())}${query ? '?' + query.slice(0, 40) : ''}`, () => {
          this.#other = one;
          this.#draw();
        }, {jslogContext: 'compare'});
      }
      list.footerSection().appendItem('The next one I click in the list', () => {
        RequestReader.#pending = request;
        put(this.#causes, make('div', 'q-cause quiet', glyph('info'), make('div', '', 'Now click the other request in the list.', act('Never mind', () => {
                                     RequestReader.#pending = null;
                                     this.#drawCauses();
                                   }, 'quiet'))));
        if (window.innerWidth < 640) {
          RequestReader.leave?.();
        }
      }, {jslogContext: 'compare'});
    });
  }

  async #compare(other: Request): Promise<void> {
    const [a, b] = other.startTime <= this.#request.startTime ? [other, this.#request] : [this.#request, other];
    const clock = (one: Request): string => new Date(one.pseudoWallTime(one.startTime) * 1000).toTimeString().slice(0, 8);
    const name = (one: Request): string => `${clock(one)} ${one.parsedURL.isValid ? one.parsedURL.path : one.url()}`;
    const bar = make('div', 'q-both', make('div', 'q-line', make('span', 'q-a', name(a)), make('span', 'q-b', name(b)), act('Done', () => {
                                             this.#other = null;
                                             this.#drawn = '';
                                             put(this.#columns, this.#left, this.#columns.querySelector('.r-grip'), this.#right);
                                             this.#draw();
                                           }, 'quiet')));
    const box = make('div', 'q-compare', bar);
    const old = this.#columns.querySelector('.r-grip') ?? grip(() => false, () => 0, () => {});
    put(this.#columns, box);
    this.#columns.append(old);
    put(this.#tabs);
    const pairs = (list: readonly SDK.NetworkRequest.NameValue[]): Map<string, string> => {
      const out = new Map<string, string>();
      for (const one of list) {
        const key = one.name.toLowerCase();
        out.set(key, out.has(key) ? `${out.get(key)}\n${one.value}` : one.value);
      }
      return out;
    };
    const general = (one: Request): Map<string, string> => new Map([
      ['Request URL', one.url()],
      ['Request method', one.requestMethod],
      ['Status code', String(one.statusCode || 'failed')],
      ['Time', lasting(one.duration * 1000)],
      ['Size', bytes(one.transferSize)],
    ]);
    const [sentA, sentB, bodyA, bodyB] =
        await Promise.all([a.requestFormData(), b.requestFormData(), bodyOf(a), bodyOf(b)]);
    if (!box.isConnected) {
      return;
    }
    const part = (title: string, left: Map<string, string>, right: Map<string, string>): HTMLElement|null => {
      if (!left.size && !right.size) {
        return null;
      }
      const changed: HTMLElement[] = [];
      let same = 0;
      for (const key of new Set([...left.keys(), ...right.keys()])) {
        const [x, y] = [left.get(key), right.get(key)];
        if (x === y) {
          ++same;
          continue;
        }
        const row = make('div', 'q-change', make('span', 'q-name', key), make('span', x === undefined ? 'q-a none' : 'q-a', x ?? 'not there'),
                         make('span', y === undefined ? 'q-b none' : 'q-b', y ?? 'not there'));
        changed.push(row);
      }
      return make('section', 'q-section', make('div', 'q-top', make('span', 'q-title', title, make('span', '', changed.length ? `${count(changed.length)} different${same ? `, ${count(same)} the same` : ''}` : 'the same'))),
                  make('div', 'q-changes', ...changed.slice(0, 3000)));
    };
    const query = (one: Request): Map<string, string> => flat(Reading.Layers.formToJson(one.queryString() ?? ''));
    const texts = (title: string, x: string, y: string, mimeA: string): HTMLElement|null => {
      if (!x && !y) {
        return null;
      }
      const [openA, openB] = [Reading.Layers.open(x), Reading.Layers.open(y)];
      if (openA.tree && openB.tree) {
        return part(title, flat(openA.text), flat(openB.text));
      }
      if (/x-www-form-urlencoded/.test(mimeA)) {
        return part(title, flat(Reading.Layers.formToJson(x)), flat(Reading.Layers.formToJson(y)));
      }
      if (x === y) {
        return part(title, new Map([['text', x]]), new Map([['text', y]]));
      }
      if (x.length + y.length > 3_000_000) {
        return part(title, new Map([['Size', bytes(x.length)]]), new Map([['Size', bytes(y.length)]]));
      }
      const lines: HTMLElement[] = [];
      for (const {0: kind, 1: list} of Diff.Diff.DiffWrapper.lineDiff(x.split('\n'), y.split('\n'))) {
        if (kind === Diff.Diff.Operation.Equal) {
          lines.push(make('div', 'q-same', list.length === 1 ? 'one line the same' : `${count(list.length)} lines the same`));
        } else {
          for (const line of list.slice(0, 2000)) {
            lines.push(make('div', kind === Diff.Diff.Operation.Insert ? 'q-b' : 'q-a', line || ' '));
          }
        }
      }
      return make('section', 'q-section', make('div', 'q-top', make('span', 'q-title', title)), make('div', 'q-lines', ...lines));
    };
    box.append(...[
      part('General', general(a), general(b)),
      part('Query parameters', query(a), query(b)),
      texts('Payload', sentA ?? '', sentB ?? '', a.requestContentType() ?? ''),
      texts('Response', bodyA.text || (bodyA.data ? `${bytes(bodyA.data.length)}, ${bodyA.mime}` : ''), bodyB.text || (bodyB.data ? `${bytes(bodyB.data.length)}, ${bodyB.mime}` : ''), ''),
      part('Request headers', pairs(a.requestHeaders()), pairs(b.requestHeaders())),
      part('Response headers', pairs(a.responseHeaders), pairs(b.responseHeaders)),
    ].filter(one => one !== null));
  }

  #key(event: KeyboardEvent): void {
    if (event.key === 'f' && command(event) && !this.#writing) {
      event.preventDefault();
      event.stopPropagation();
      this.#find.focus();
      this.#find.select();
    } else if (event.key === 'Escape' && !this.#writing && !Reading.Kit.typing(event)) {
      event.preventDefault();
      event.stopPropagation();
      RequestReader.leave?.();
    }
  }
}

function flat(text: string): Map<string, string> {
  const out = new Map<string, string>();
  const json = Reading.Json.Json.parse(text);
  const names: string[] = [];
  for (let node = 0; node < json.length; ++node) {
    const deep = json.depth(node);
    names.length = Math.max(0, deep);
    if (deep) {
      let name = json.hasKey(node) ? `.${json.key(node)}` : `[${json.index(node)}]`;
      if (!json.hasKey(node) && json.kind(node) === Reading.Json.Kind.OBJECT) {
        for (let at = node + 1; at < json.next(node); at = json.next(at)) {
          if (json.hasKey(at) && json.key(at) === 'id' && !json.holds(at)) {
            name = `[id ${json.holds(at) ? '' : json.raw(at).replaceAll('"', '')}]`;
            break;
          }
        }
      }
      names[deep - 1] = name;
    }
    if (!json.holds(node) || !json.count(node)) {
      out.set(names.join('').replace(/^\./, '') || 'value', json.kind(node) === Reading.Json.Kind.STRING ? json.string(node) : json.raw(node));
    }
  }
  return out;
}

