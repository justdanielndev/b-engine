import * as Common from '../../core/common/common.js';
import * as Host from '../../core/host/host.js';
import type * as Platform from '../../core/platform/platform.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as Protocol from '../../generated/protocol.js';
import * as Logs from '../../models/logs/logs.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import * as IndexedDBModel from './IndexedDBModel.js';
import {
  type CachedBody,
  type CachedEntry,
  type CacheInfo,
  type FileInfo,
  type RecordText,
  type StoreInfo,
  World,
} from './KeptWorld.js';

const {act, around, bytes, check, command, copy, count, from, glyph, grip, make, mark, menu, press, put, save,
       moment, seek, typing, when} = Reading.Kit;

type Kind = 'cookie'|'local'|'session'|'db'|'cache'|'file';

const NAMES: Record<Kind, [string, string]> = {
  cookie: ['Cookies', 'Cookie'],
  local: ['LocalStorage', 'LocalStorage'],
  session: ['SessionStorage', 'SessionStorage'],
  db: ['IndexedDB', 'IndexedDB'],
  cache: ['Cache Storage', 'Cache Storage'],
  file: ['Files', 'File'],
};
const KINDS = Object.keys(NAMES) as Kind[];
const PAGE = 100;

interface Item {
  id: string;
  kind: Kind;
  world: World|null;
  origin: string;
  key: string;
  value: string;
  size: number;
  cookie?: Protocol.Network.Cookie;
  refused?: string;
  store?: StoreInfo;
  cache?: CacheInfo;
  file?: FileInfo;
  isLocal?: boolean;
  owner?: Reading.Owners.Owner;
  members?: Item[];
}

interface Line {
  id: string;
  item: Item;
  at: number;
  key?: string;
  value?: string;
  entry?: CachedEntry;
}

interface Hits {
  lines: Line[];
  seen: number;
  done: boolean;
}

interface Step {
  say: string;
  back: () => Promise<unknown>;
}

interface Field {
  name: string;
  value: string;
  go?: (text: string) => Promise<string|null>;
  choices?: Array<[string, string]>;
  check?: boolean;
  hint?: string;
  quiet?: boolean;
  words?: boolean;
  link?: boolean;
  owner?: Reading.Owners.Owner;
}

const flat = (text: string): string => text.slice(0, 600).replace(/\s+/g, ' ');

export class Kept extends UI.Panel.Panel {
  static #one: Kept|null = null;
  readonly #switches: HTMLElement;
  readonly #edge: HTMLElement;
  readonly #head: HTMLElement;
  readonly #rows: Reading.Rows.Rows;
  readonly #split: HTMLElement;
  readonly #side: HTMLElement;
  readonly #grip: HTMLElement;
  readonly #told: HTMLElement;
  readonly #filter: HTMLInputElement;
  readonly #reader: Reading.Reader.Reader;
  #worlds: World[] = [];
  #items: Item[] = [];
  #lines: Line[] = [];
  #pages = new Map<string, Map<number, Line[]>>();
  #asked = new Set<string>();
  #open = new Set<string>();
  #folded = new Set<string>();
  #foldedNow = new Set<string>();
  #rooms = new Map<string, number>();
  #hits = new Map<string, Hits>();
  #kind: Kind|null = null;
  #origin: string|null = null;
  #query = '';
  #sort: {by: 'key'|'value'|'kind'|'size'|'changed', down: boolean}|null = null;
  #chosen = new Set<string>();
  #last = '';
  #anchor = '';
  #shown: string|null = null;
  #steps: Step[] = [];
  #ahead: Array<() => Promise<unknown>> = [];
  #changed = new Map<string, number>();
  #before = new Map<string, string>();
  #usage: Protocol.Storage.GetUsageAndQuotaResponse|null = null;
  #manifest: Protocol.Page.GetAppManifestResponse|null = null;
  #poll = 0;
  #turn = 0;
  #loading: Promise<void>|null = null;
  #again = false;
  #wide = 0;
  #high = 0;
  #typed = false;
  #inline = false;
  #later = false;
  #tellTimer = 0;
  #watched = new WeakSet<object>();
  #decoded = new Map<string, string>();
  #plain = new Map<string, {chip: string, text: string}>();

  private constructor() {
    super('resources', true);
    this.registerRequiredCSS(Reading.readerStyles, Reading.tableStyles);
    this.#filter = seek('Filter keys and values', text => this.#search(text));
    this.#switches = make('div', 'k-switches');
    this.#edge = make('div', 'k-edge');
    this.#head = make('div', 'k-head');
    this.#rows = new Reading.Rows.Rows(26, (index, row) => this.#draw(index, row));
    this.#rows.element.classList.add('k-rows');
    this.#rows.element.setAttribute('role', 'grid');
    this.#reader = new Reading.Reader.Reader();
    this.#side = make('div', 'k-side');
    this.#grip = grip(() => this.#narrow(), () => this.#narrow() ? this.#side.offsetHeight : this.#side.offsetWidth,
                      size => this.#resize(size));
    this.#split = make('div', 'k-split', make('div', 'k-list', this.#head, this.#rows.element), this.#grip, this.#side);
    this.#told = make('div', 'k-told');
    const plus = press('New', 'plus', event => this.#newMenu(event));
    plus.classList.add('k-new');
    put(this.contentElement,
        make('div', 'k-top', this.#filter, plus, press('Read again', 'refresh', () => void this.#load()),
             press('Delete', 'bin', event => this.#clearMenu(event))),
        this.#switches, this.#split, this.#edge, this.#told);
    this.contentElement.classList.add('k-panel');
    const list = this.#rows.element;
    list.addEventListener('mousedown', event => this.#press(event));
    list.addEventListener('dblclick', event => this.#double(event));
    list.addEventListener('contextmenu', event => this.#menu(event));
    Reading.Reads.watch(list);
    this.contentElement.addEventListener('keydown', event => this.#key(event));
    list.addEventListener('copy', event => {
      const root = list.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null};
      if (!root.getSelection?.()?.toString()) {
        event.preventDefault();
        void this.#texts().then(copy);
      }
    });
    new ResizeObserver(() => this.#fit()).observe(this.contentElement);
  }

  static instance(): Kept {
    Kept.#one ??= new Kept();
    return Kept.#one;
  }

  override focus(): void {
    this.#filter.focus();
  }

  override wasShown(): void {
    super.wasShown();
    SDK.TargetManager.TargetManager.instance().addModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged, this.#fresh, this);
    SDK.TargetManager.TargetManager.instance().addModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.FrameNavigated, this.#soon, this);
    void this.#load();
    this.#poll = window.setInterval(() => void this.#cookiesAgain(), 1500);
  }

  override willHide(): void {
    super.willHide();
    window.clearInterval(this.#poll);
    SDK.TargetManager.TargetManager.instance().removeModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged, this.#fresh, this);
    SDK.TargetManager.TargetManager.instance().removeModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.FrameNavigated, this.#soon, this);
  }

  #fresh(): void {
    this.#worlds = [];
    this.#steps = [];
    this.#ahead = [];
    this.#changed.clear();
    this.#before.clear();
    this.#pages.clear();
    this.#hits.clear();
    this.#asked.clear();
    this.#decoded.clear();
    this.#plain.clear();
    this.#soon();
  }

  #soon(): void {
    window.clearTimeout(this.#turn);
    this.#turn = window.setTimeout(() => void this.#load(), 120);
  }

  #narrow(): boolean {
    return this.contentElement.clientWidth < 640;
  }

  #fit(): void {
    const narrow = this.#narrow();
    this.contentElement.toggleAttribute('data-narrow', narrow);
    this.#side.style.width = narrow ? '' : `${this.#wide || Math.max(300, this.contentElement.clientWidth * 0.46)}px`;
    this.#side.style.height = narrow ? `${this.#high || this.contentElement.clientHeight * 0.52}px` : '';
    this.#columns();
  }

  #resize(size: number): void {
    if (this.#narrow()) {
      this.#high = Math.max(120, Math.min(size, this.contentElement.clientHeight - 200));
    } else {
      this.#wide = Math.max(240, Math.min(size, this.contentElement.clientWidth - 220));
    }
    this.#fit();
  }

  async #load(): Promise<void> {
    if (this.#loading) {
      this.#again = true;
      return await this.#loading;
    }
    this.#loading = this.#read().catch(() => {});
    await this.#loading;
    this.#loading = null;
    if (this.#again) {
      this.#again = false;
      await this.#load();
    }
  }

  async #places(): Promise<void> {
    const worlds: World[] = [];
    const top = SDK.TargetManager.TargetManager.instance().primaryPageTarget()?.model(
        SDK.ResourceTreeModel.ResourceTreeModel)?.mainFrame;
    for (const model of SDK.TargetManager.TargetManager.instance().models(SDK.ResourceTreeModel.ResourceTreeModel)) {
      for (const frame of model.frames()) {
        const key = await frame.getStorageKey(false);
        if (!key || !/^(https?|file|chrome-extension)/.test(key)) {
          continue;
        }
        const have = worlds.findIndex(one => one.key === key);
        if (have >= 0 && frame !== top) {
          continue;
        }
        const old = this.#worlds.find(one => one.key === key && one.url === frame.url);
        const world = old ?? new World(key, frame, frame === top);
        if (have >= 0) {
          worlds[have] = world;
        } else {
          worlds.push(world);
        }
      }
    }
    this.#worlds = worlds.sort((a, b) => Number(b.main) - Number(a.main));
  }

  #watch(target: SDK.Target.Target): void {
    const storage = target.model(SDK.DOMStorageModel.DOMStorageModel);
    if (storage) {
      storage.enable();
      for (const one of storage.storages()) {
        if (this.#watched.has(one)) {
          continue;
        }
        this.#watched.add(one);
        const kind = one.isLocalStorage ? 'local' : 'session';
        const note = (key: string): void => {
          this.#changed.set(`${kind} ${one.storageKey} ${key}`, Date.now());
          this.#soon();
        };
        one.addEventListener(SDK.DOMStorageModel.DOMStorage.Events.DOM_STORAGE_ITEM_ADDED, event => note(event.data.key));
        one.addEventListener(SDK.DOMStorageModel.DOMStorage.Events.DOM_STORAGE_ITEM_UPDATED, event => note(event.data.key));
        one.addEventListener(SDK.DOMStorageModel.DOMStorage.Events.DOM_STORAGE_ITEM_REMOVED, () => this.#soon());
        one.addEventListener(SDK.DOMStorageModel.DOMStorage.Events.DOM_STORAGE_ITEMS_CLEARED, () => this.#soon());
      }
    }
    const db = target.model(IndexedDBModel.IndexedDBModel);
    if (db && !this.#watched.has(db)) {
      this.#watched.add(db);
      db.enable();
      db.addEventListener(IndexedDBModel.Events.IndexedDBContentUpdated, ({data}) => {
        const key = `db ${data.databaseId.storageBucket.storageKey} ${data.databaseId.name}/${data.objectStoreName}`;
        this.#changed.set(key, Date.now());
        this.#forget(key);
        this.#soon();
      });
      db.addEventListener(IndexedDBModel.Events.DatabaseNamesRefreshed, () => this.#soon());
      db.addEventListener(IndexedDBModel.Events.DatabaseAdded, () => this.#soon());
      db.addEventListener(IndexedDBModel.Events.DatabaseRemoved, () => this.#soon());
    }
    const cache = target.model(SDK.ServiceWorkerCacheModel.ServiceWorkerCacheModel);
    if (cache && !this.#watched.has(cache)) {
      this.#watched.add(cache);
      cache.enable();
      cache.addEventListener(SDK.ServiceWorkerCacheModel.Events.CACHE_ADDED, () => this.#soon());
      cache.addEventListener(SDK.ServiceWorkerCacheModel.Events.CACHE_REMOVED, () => this.#soon());
      cache.addEventListener(SDK.ServiceWorkerCacheModel.Events.CACHE_STORAGE_CONTENT_UPDATED, ({data}) => {
        const key = `cache ${data.storageBucket.storageKey} ${data.cacheName}`;
        this.#changed.set(key, Date.now());
        this.#forget(key);
        this.#soon();
      });
    }
    const workers = target.model(SDK.ServiceWorkerManager.ServiceWorkerManager);
    if (workers && !this.#watched.has(workers)) {
      this.#watched.add(workers);
      workers.addEventListener(SDK.ServiceWorkerManager.Events.REGISTRATION_UPDATED, () => this.#drawEdge());
      workers.addEventListener(SDK.ServiceWorkerManager.Events.REGISTRATION_DELETED, () => this.#drawEdge());
    }
  }

  #forget(id: string): void {
    this.#pages.delete(id);
    this.#hits.delete(id);
    for (const asked of this.#asked) {
      if (asked.startsWith(id + ' ')) {
        this.#asked.delete(asked);
      }
    }
  }

  async #read(): Promise<void> {
    await this.#places();
    const items: Item[] = await this.#cookies();
    for (const target of new Set(this.#worlds.map(world => world.target))) {
      this.#watch(target);
    }
    for (const world of this.#worlds) {
      for (const isLocal of [true, false]) {
        const answer = await world.target.domstorageAgent().invoke_getDOMStorageItems(
            {storageId: {storageKey: world.key, isLocalStorage: isLocal}});
        for (const [key, value] of answer.getError() ? [] : answer.entries) {
          const kind = isLocal ? 'local' : 'session';
          items.push({
            id: `${kind} ${world.key} ${key}`,
            kind,
            world,
            origin: world.origin,
            key,
            value,
            size: (key.length + value.length) * (/[^\x00-\xff]/.test(key + value) ? 2 : 1),
            isLocal,
          });
        }
      }
    }
    const slow = this.#items.filter(item => item.kind === 'db' || item.kind === 'cache' || item.kind === 'file');
    this.#take([...items, ...slow.filter(item => this.#worlds.includes(item.world as World))]);
    const more: Item[] = [];
    const ready = new Set<Kind>();
    const unread = new Set<string>();
    const show = (kind: Kind, list: Item[]): void => {
      more.push(...list, ...slow.filter(item => item.kind === kind && unread.has(`${kind} ${item.world?.key}`)));
      ready.add(kind);
      this.#take([...items, ...more, ...slow.filter(item => !ready.has(item.kind) && this.#worlds.includes(item.world as World))]);
    };
    const ask = async<T>(op: string, kind: Kind): Promise<Array<[World, T]>> => {
      const late = new Promise<null>(go => setTimeout(() => go(null), 4000));
      const lists = await Promise.all(this.#worlds.map(
          async world => {
            const got = await Promise.race([world.do<T[]>(op).catch(() => []), late]);
            if (!got) {
              unread.add(`${kind} ${world.key}`);
            }
            return (got ?? []).map(one => [world, one] as [World, T]);
          }));
      return lists.flat();
    };
    await Promise.all([
      ask<StoreInfo>('stores', 'db').then(list => show('db', list.map(([world, store]) => ({
                                                                  id: `db ${world.key} ${store.db}/${store.store}`,
                                                                  kind: 'db',
                                                                  world,
                                                                  origin: world.origin,
                                                                  key: store.store ? `${store.db} / ${store.store}` : store.db,
                                                                  value: '',
                                                                  size: -1,
                                                                  store,
                                                                })))),
      ask<CacheInfo>('caches', 'cache').then(list => show('cache', list.map(([world, cache]) => ({
                                                                     id: `cache ${world.key} ${cache.cache}`,
                                                                     kind: 'cache',
                                                                     world,
                                                                     origin: world.origin,
                                                                     key: cache.cache,
                                                                     value: '',
                                                                     size: -1,
                                                                     cache,
                                                                   })))),
      ask<FileInfo>('files', 'file').then(list => show('file', list.map(([world, file]) => {
        this.#changed.set(`file ${world.key} ${file.path}`, file.changed);
        return {
          id: `file ${world.key} ${file.path}`,
          kind: 'file',
          world,
          origin: world.origin,
          key: file.path,
          value: '',
          size: file.size,
          file,
        };
      }))),
    ]);
    const main = this.#worlds[0];
    if (main) {
      const usage = await main.target.storageAgent().invoke_getUsageAndQuota({origin: main.origin});
      this.#usage = usage.getError() ? null : usage;
      const manifest = await main.target.pageAgent().invoke_getAppManifest({});
      this.#manifest = manifest.getError() || !manifest.url ? null : manifest;
    }
    this.#drawEdge();
  }

  async #cookies(): Promise<Item[]> {
    const page = SDK.TargetManager.TargetManager.instance().primaryPageTarget();
    if (!page || !this.#worlds.length) {
      return [];
    }
    const hosts = new Map<string, World|null>();
    const requests = Logs.NetworkLog.NetworkLog.instance().requests();
    for (const request of requests) {
      if (/^https?$/.test(request.scheme)) {
        hosts.set(new URL(request.url()).hostname, null);
      }
    }
    for (const world of [...this.#worlds].reverse()) {
      hosts.set(new URL(world.origin).hostname, world);
    }
    const answer = await page.networkAgent().invoke_getAllCookies();
    const items: Item[] = [];
    const ids = new Set<string>();
    const main = new URL(this.#worlds[0].origin).hostname;
    for (const cookie of answer.getError() ? [] : answer.cookies) {
      const bare = cookie.domain.replace(/^\./, '');
      const fits = (host: string): boolean => host === bare || (cookie.domain.startsWith('.') && host.endsWith('.' + bare));
      const host = fits(main) ? main : [...hosts.keys()].find(fits);
      if (!host) {
        continue;
      }
      const world = hosts.get(host) ?? null;
      const id = `cookie ${cookie.domain} ${cookie.path} ${cookie.partitionKey?.topLevelSite ?? ''} ${cookie.name}`;
      ids.add(id);
      const was = this.#before.get(id);
      if (was !== undefined && was !== cookie.value) {
        this.#changed.set(id, Date.now());
      }
      this.#before.set(id, cookie.value);
      items.push({
        id,
        kind: 'cookie',
        world,
        origin: world?.origin ?? host,
        key: cookie.name,
        value: cookie.value,
        size: cookie.size,
        cookie,
      });
    }
    const refused = new Map<string, Item>();
    for (const request of requests) {
      const host = /^https?$/.test(request.scheme) ? new URL(request.url()).hostname : '';
      for (const one of request.blockedResponseCookies()) {
        const line = one.cookieLine.split(';')[0];
        const cut = line.indexOf('=');
        const name = one.cookie?.name() ?? line.slice(0, Math.max(0, cut)).trim();
        const crumb = {
          name,
          value: one.cookie?.value() ?? line.slice(cut + 1).trim(),
          domain: one.cookie?.domain() ?? /;\s*domain=([^;]*)/i.exec(one.cookieLine)?.[1] ?? host,
        };
        refused.set(`refused ${host} ${name}`, {
          id: `refused ${host} ${name}`,
          kind: 'cookie',
          world: hosts.get(host) ?? null,
          origin: hosts.get(host)?.origin ?? host,
          key: name,
          value: crumb.value,
          size: line.length,
          refused: `${one.blockedReasons.map(reason => Reading.Cookies.refused(reason, crumb, request.url())).join(' ')}\n${
              one.cookieLine}\n${request.url()}`,
        });
      }
    }
    items.push(...refused.values());
    return items;
  }

  async #cookiesAgain(): Promise<void> {
    if (this.#loading || !this.#worlds.length) {
      return;
    }
    const key = (items: Item[]): string =>
        items.map(item => `${item.id}=${item.value}${JSON.stringify(item.cookie ?? '')}`).sort().join('\n');
    const next = await this.#cookies();
    const now = this.#items.filter(item => item.kind === 'cookie');
    if (key(next) !== key(now)) {
      this.#take([...next, ...this.#items.filter(item => item.kind !== 'cookie')]);
    }
  }

  #take(items: Item[]): void {
    const sort = (a: Item, b: Item): number => (a.world === this.#worlds[0] ? 0 : 1) - (b.world === this.#worlds[0] ? 0 : 1) ||
        KINDS.indexOf(a.kind) - KINDS.indexOf(b.kind) || a.origin.localeCompare(b.origin) ||
        Number(Boolean(a.refused)) - Number(Boolean(b.refused)) ||
        a.key.localeCompare(b.key, 'en', {numeric: true});
    this.#items = items.sort(sort);
    this.#refresh();
    this.#freshen();
  }

  #opened(text: string): string {
    if (!Reading.Layers.mayOpen(text) || text.length > 100_000) {
      return '';
    }
    let out = this.#decoded.get(text);
    if (out === undefined) {
      const opened = Reading.Layers.open(text);
      out = opened.layers.length ? opened.text.toLowerCase() : '';
      this.#decoded.set(text, out);
    }
    return out;
  }

  #whose(item: Item): Reading.Whose.Found|null {
    const host = item.cookie?.domain.replace(/^\./, '') ?? item.origin.replace(/^\w+:\/\//, '').replace(/:\d+$/, '');
    return Reading.Whose.whose(item.kind, item.store?.db ?? item.key, item.value, host);
  }

  #fits(item: Item): boolean {
    const need = this.#query.toLowerCase();
    return !need || Boolean(this.#whose(item)?.owner.name.toLowerCase().includes(need)) || item.key.toLowerCase().includes(need) || item.value.toLowerCase().includes(need) ||
        Boolean(item.cookie && `${item.cookie.domain}${item.cookie.path}`.toLowerCase().includes(need)) ||
        this.#opened(item.value).includes(need) ||
        Boolean(item.store?.indexes.some(one => one.toLowerCase().includes(need)));
  }

  #many(item: Item): number {
    return item.members?.length ?? item.store?.count ?? item.cache?.count ?? 0;
  }

  #refresh(): void {
    if (this.#inline) {
      this.#later = true;
      return;
    }
    const all = this.#items.filter(item => !this.#origin || item.origin === this.#origin);
    const inner = (item: Item): boolean => Boolean(this.#hits.get(item.id)?.lines.length);
    const fit = all.filter(item => this.#fits(item) || inner(item));
    this.#drawSwitches(all, fit);
    const items = fit.filter(item => !this.#kind || item.kind === this.#kind);
    if (this.#sort) {
      const {by, down} = this.#sort;
      const way = (a: Item, b: Item): number => {
        switch (by) {
          case 'size':
            return (a.size < 0 ? this.#many(a) : a.size) - (b.size < 0 ? this.#many(b) : b.size);
          case 'changed':
            return (this.#changed.get(a.id) ?? 0) - (this.#changed.get(b.id) ?? 0);
          case 'kind':
            return KINDS.indexOf(a.kind) - KINDS.indexOf(b.kind);
          case 'value':
            return a.value.localeCompare(b.value, 'en', {numeric: true});
          default:
            return a.key.localeCompare(b.key, 'en', {numeric: true});
        }
      };
      items.sort((a, b) => down ? way(b, a) : way(a, b));
    }
    const lines: Line[] = [];
    for (const item of this.#sort ? items : this.#grouped(items)) {
      lines.push({id: item.id, item, at: -1});
      if (item.members) {
        continue;
      }
      const hits = this.#query ? this.#hits.get(item.id) : undefined;
      if (hits && !this.#fits({...item, value: ''})) {
        if (!this.#open.has('shut ' + item.id)) {
          lines.push(...hits.lines);
        }
      } else if (this.#open.has(item.id)) {
        const pages = this.#pages.get(item.id);
        const many = this.#many(item);
        for (let at = 0; at < many; ++at) {
          lines.push(pages?.get(Math.floor(at / PAGE))?.[at % PAGE] ?? {id: `${item.id} at ${at}`, item, at});
        }
      }
    }
    this.#lines = lines;
    this.#columns();
    this.#rows.fill(lines.length);
    this.#head.style.paddingRight = `${16 + this.#rows.element.offsetWidth - this.#rows.element.clientWidth}px`;
    this.contentElement.toggleAttribute('data-empty', !lines.length);
    this.#rows.element.dataset.say = this.#items.length ? `Nothing with “${this.#query}”` :
        this.#loading                                   ? '' :
                                                          'This site keeps nothing';
  }

  #grouped(items: Item[]): Item[] {
    const own: Item[] = [];
    const groups = new Map<Reading.Owners.Owner, Item[]>();
    for (const item of items) {
      const owner = this.#whose(item)?.owner;
      const group = owner && groups.get(owner);
      if (group) {
        group.push(item);
      } else if (owner) {
        groups.set(owner, [item]);
      } else {
        own.push(item);
      }
    }
    return own.concat(...[...groups].sort((a, b) => a[0].name.localeCompare(b[0].name)).map(([owner, members]) => {
      const origins = new Set(members.map(one => one.origin));
      const group: Item = {
        id: `owner ${owner.id}`,
        kind: members[0].kind,
        world: null,
        origin: origins.size === 1 ? members[0].origin : '',
        key: owner.name,
        value: '',
        size: members.every(one => one.size >= 0) ? members.reduce((sum, one) => sum + one.size, 0) : -1,
        owner,
        members,
      };
      return this.#isOpen(group) ? [group, ...members] : [group];
    }));
  }

  #drawSwitches(all: Item[], fit: Item[]): void {
    const button = (kind: Kind|null, name: string, items: Item[], of: number): HTMLElement => {
      const one = make('button', 'k-switch', name, make('span', '', count(items.length)));
      one.title = items.length === of ? '' : `${count(items.length)} of ${count(of)}`;
      one.setAttribute('aria-pressed', String(this.#kind === kind));
      one.addEventListener('click', () => {
        this.#kind = this.#kind === kind ? null : kind;
        this.#refresh();
      });
      return one;
    };
    const kinds = KINDS.filter(kind => fit.some(item => item.kind === kind) || (this.#kind === kind && this.#query));
    if (this.#kind && !kinds.includes(this.#kind)) {
      this.#kind = null;
    }
    const origins = [...new Set(this.#items.map(item => item.origin))];
    const bare = (origin: string): string => origin.replace(/^https?:\/\//, '');
    const where = origins.length > 1 && make('button', 'k-switch', this.#origin ? bare(this.#origin) : 'All origins',
                                             this.#origin ? null : make('span', '', String(origins.length)),
                                             glyph('chevron-down', 'small'));
    where && where.addEventListener('click', event => menu(event, list => {
                                      const pick = (name: string, origin: string|null): void => {
                                        list.defaultSection().appendCheckboxItem(name, () => {
                                          this.#origin = origin;
                                          this.#refresh();
                                        }, {checked: this.#origin === origin, jslogContext: 'origin'});
                                      };
                                      pick('All origins', null);
                                      for (const origin of origins) {
                                        pick(`${bare(origin)}  ${
                                                 count(this.#items.filter(item => item.origin === origin).length)}`,
                                             origin);
                                      }
                                    }));
    put(this.#switches, button(null, 'All', fit, all.length),
        ...kinds.map(kind => button(kind, NAMES[kind][0], fit.filter(item => item.kind === kind),
                                    all.filter(item => item.kind === kind).length)),
        where);
  }

  #drawEdge(): void {
    const workers = this.#registrations();
    const used = this.#usage?.usage ?? 0;
    const edge = (name: string, view: string): HTMLElement => {
      const one = make('button', 'k-small', name);
      one.dataset.view = view;
      one.setAttribute('aria-pressed', String(this.#shown === view));
      one.addEventListener('click', () => this.#show(this.#shown === view ? null : view));
      return one;
    };
    put(this.#edge, this.#usage !== null && edge(`${bytes(used)} used`, 'usage'),
        workers.length > 0 && edge(workers.length === 1 ? '1 service worker' : `${workers.length} service workers`, 'workers'),
        this.#manifest !== null && edge('Manifest', 'manifest'));
    if ((this.#shown === 'workers' || this.#shown === 'usage') && !typingIn(this.#side)) {
      this.#detail();
    }
  }

  #origins(): number {
    return new Set(this.#items.map(item => item.origin)).size;
  }

  #room(name: string): number {
    let out = this.#rooms.get(name) ?? 0;
    if (!out) {
      const probe = make('span', 'k-probe', name);
      this.#split.append(probe);
      out = Math.ceil(probe.getBoundingClientRect().width);
      probe.remove();
      out && this.#rooms.set(name, out);
    }
    return out;
  }

  #columns(): void {
    const wide = this.#rows.element.clientWidth || this.contentElement.clientWidth;
    const shown = this.#shown !== null && !this.#narrow();
    const some = this.#items.some(item => !item.file && this.#changed.has(item.id));
    const plan: Array<['key'|'value'|'kind'|'size'|'changed'|'origin', string, string]> = [
      ['key', 'Key', shown || wide < 560 ? 'minmax(72px, 2fr)' : 'minmax(72px, 3fr)'],
      ['value', 'Value', shown ? 'minmax(0, 2fr)' : wide < 560 ? 'minmax(0, 3fr)' : 'minmax(0, 6fr)'],
    ];
    if (this.#origins() > 1 && !this.#origin && wide > 620) {
      plan.push(['origin', 'Origin', 'minmax(0, 2fr)']);
    }
    const kinds = new Set(this.#items.map(item => item.refused ? 'Refused' : NAMES[item.kind][1]));
    plan.push(['kind', 'Kind', `${Math.max(40, ...[...kinds].map(name => this.#room(name)))}px`]);
    if (wide > 430) {
      plan.push(['size', 'Size', '62px']);
    }
    if (wide > 700 && some) {
      plan.push(['changed', 'Changed', '108px']);
    }
    const line = plan.map(one => one[2]).join(' ');
    const list = this.#rows.element;
    this.#head.style.paddingRight = `${16 + list.offsetWidth - list.clientWidth}px`;
    this.#split.style.setProperty('--k-columns', line);
    this.#split.dataset.columns = plan.map(one => one[0]).join(' ');
    if (this.#inline) {
      return;
    }
    put(this.#head, ...plan.map(([by, name]) => {
      const on = this.#sort?.by === by;
      const one = make('button', by, name, on && glyph(this.#sort?.down ? 'r-sort-down' : 'r-sort-up', 'small'));
      one.addEventListener('click', () => {
        if (by === 'origin') {
          return;
        }
        this.#sort = !on ? {by, down: by === 'size' || by === 'changed'} :
            (this.#sort?.down ?? false) === (by === 'size' || by === 'changed') ? {by, down: !this.#sort?.down} :
                                                                                 null;
        this.#refresh();
      });
      return one;
    }));
    this.#rows.redraw();
  }

  #draw(index: number, row: HTMLElement): void {
    const line = this.#lines[index];
    if (!line) {
      return;
    }
    const {item} = line;
    const columns = (this.#split.dataset.columns ?? '').split(' ');
    const inner = line.at >= 0 || line.key !== undefined;
    row.classList.add('k-row');
    row.toggleAttribute('data-chosen', this.#chosen.has(line.id));
    row.toggleAttribute('data-inner', inner);
    row.toggleAttribute('data-refused', Boolean(item.refused));
    const found = item.members ? null : this.#whose(item);
    const owner = item.owner ?? found?.owner;
    row.toggleAttribute('data-known', Boolean(found));
    row.toggleAttribute('data-member', Boolean(found) && !this.#sort);
    if (inner && line.key === undefined) {
      this.#ask(item, Math.floor(line.at / PAGE));
      put(row, make('span', 'key'), make('span', 'value'));
      return;
    }
    const cell = (name: string, ...kids: Reading.Kit.Kid[]): HTMLElement => make('span', name, ...kids);
    const cells = columns.map(name => {
      switch (name) {
        case 'key': {
          const holds = !inner && (item.store || item.cache || item.members) && this.#many(item) > 0;
          const logo = owner && !inner && (item.members || (this.#sort && owner.logo)) ? Reading.Whose.logo(owner) : null;
          if (logo) {
            logo.title = owner?.name ?? '';
          }
          const open = holds && this.#isOpen(item);
          const chevron = holds ? make('button', 'r-chevron', glyph('chevron-right')) : null;
          chevron?.toggleAttribute('data-open', Boolean(open));
          chevron?.setAttribute('aria-label', open ? 'Close' : 'Open');
          chevron && (chevron.tabIndex = -1);
          const text = inner ? this.#plainKey(line) : item.key;
          return cell('key', item.refused && glyph('warning'), chevron, logo,
                      make('span', 'k-text', ...mark(text, this.#query), !text && make('i', 'r-size', 'no name')));
        }
        case 'value':
          return inner ? this.#inside(line) : this.#value(item);
        case 'kind':
          return cell('kind', inner || item.members ? '' : item.refused ? 'Refused' : NAMES[item.kind][1]);
        case 'size': {
          const size = inner ? line.entry?.size ?? -1 : item.size;
          return cell('size', size >= 0 && bytes(size));
        }
        case 'origin':
          return cell('origin', inner ? '' : item.origin.replace(/^https?:\/\//, ''));
        default: {
          const time = inner ? undefined : this.#changed.get(item.id);
          return cell('changed', time !== undefined && from(time));
        }
      }
    });
    put(row, ...cells);
  }

  #plainKey(line: Line): string {
    if (line.entry) {
      const origin = line.item.origin + '/';
      return line.entry.url.startsWith(origin) ? line.entry.url.slice(origin.length - 1) : line.entry.url;
    }
    const key = line.key ?? '';
    return key.startsWith('"') ? Reading.Json.plain(key) : key;
  }

  #value(item: Item): HTMLElement {
    if (item.members) {
      const many = item.members.length;
      return make('span', 'value quiet', `${count(many)} ${many === 1 ? 'entry' : 'entries'}`);
    }
    if (item.refused) {
      return make('span', 'value', make('span', 'k-why', item.refused.split('\n')[0]));
    }
    if (item.store) {
      const {store} = item;
      const hits = this.#query ? this.#hits.get(item.id) : undefined;
      const many = store.store ? `${count(store.count)} ${store.count === 1 ? 'record' : 'records'}` : 'no stores';
      const found = hits?.lines.length ? `${count(hits.lines.length)} of ${many}` : many;
      return make('span', 'value quiet', hits && !hits.done ? `${found}, looking` : found);
    }
    if (item.cache) {
      const hits = this.#query ? this.#hits.get(item.id) : undefined;
      const many = `${count(item.cache.count)} ${item.cache.count === 1 ? 'entry' : 'entries'}`;
      return make('span', 'value quiet', hits?.lines.length ? `${count(hits.lines.length)} of ${many}` : many);
    }
    if (item.file) {
      return make('span', 'value quiet', '');
    }
    const need = this.#query.toLowerCase();
    let text = flat(item.value);
    const at = need ? item.value.toLowerCase().indexOf(need) : -1;
    if (at > 20) {
      text = '…' + flat(item.value.slice(at - 12));
    } else if (need && at < 0 && this.#opened(item.value).includes(need)) {
      const open = Reading.Layers.open(item.value).text;
      const where = open.toLowerCase().indexOf(need);
      text = (where > 12 ? '…' : '') + flat(open.slice(Math.max(0, where - 12)));
    }
    let chip = '';
    if (Reading.Layers.mayOpen(item.value) && item.value.length < 100_000 && at < 0) {
      const opened = this.#readable(item.value);
      chip = opened.chip;
      text = need ? text : opened.text;
    }
    const time = Reading.Decode.isTimeName(item.key) ? moment(item.value) : null;
    const shown = make('span', 'k-shown', ...mark(text, this.#query));
    Reading.Reads.sign(shown, {text: item.value, name: item.key, show: chip || opensTree(item.value) ? () => this.#choose(item.id) : null});
    return make('span', 'value', chip && make('span', 'r-chip', chip), shown,
                time !== null && make('span', 'r-hint', around(time)), !item.value && make('i', 'r-size', 'empty'));
  }

  #readable(value: string): {chip: string, text: string} {
    let out = this.#plain.get(value);
    if (!out) {
      const opened = Reading.Layers.open(value);
      const names = opened.layers.map(layer => layer.name);
      let {text} = opened;
      if (names.includes('JWT')) {
        text = text.slice(text.indexOf('"payload":') + 10, text.lastIndexOf(',"signature"'));
      }
      out = {chip: names.join(', '), text: flat(text)};
      this.#plain.set(value, out);
    }
    return out;
  }

  #inside(line: Line): HTMLElement {
    if (line.entry) {
      const {status, type, method} = line.entry;
      return make('span', 'value quiet', [status || '', method === 'GET' ? '' : method, type.split(';')[0]].filter(Boolean).join('  '));
    }
    return make('span', 'value', ...mark(flat(line.value ?? ''), this.#query));
  }

  #isOpen(item: Item): boolean {
    if (item.members) {
      return !(this.#query ? this.#foldedNow : this.#folded).has(item.id);
    }
    return this.#query && this.#hits.get(item.id)?.lines.length && !this.#fits({...item, value: ''}) ?
        !this.#open.has('shut ' + item.id) :
        this.#open.has(item.id);
  }

  #ask(item: Item, page: number): void {
    const name = `${item.id} ${page}`;
    if (this.#asked.has(name) || !item.world) {
      return;
    }
    this.#asked.add(name);
    const args = {...item.store, ...item.cache, skip: page * PAGE, take: PAGE};
    const done = (lines: Line[]): void => {
      if (!this.#asked.has(name)) {
        return;
      }
      let pages = this.#pages.get(item.id);
      if (!pages) {
        pages = new Map();
        this.#pages.set(item.id, pages);
      }
      pages.set(page, lines);
      const first = this.#lines.findIndex(line => line.item.id === item.id);
      if (first < 0 || !this.#open.has(item.id)) {
        return;
      }
      lines.forEach((line, index) => {
        const at = first + 1 + page * PAGE + index;
        if (this.#lines[at]?.item.id === item.id) {
          this.#lines[at] = line;
        }
      });
      this.#rows.redraw();
    };
    if (item.store) {
      void item.world.do<RecordText[]>('records', args)
          .then(records => done(records.map((one, index) => this.#record(item, one, page * PAGE + index))))
          .catch(() => this.#asked.delete(name));
    } else {
      void item.world.do<CachedEntry[]>('cached', args)
          .then(entries => done(entries.map((one, index) => this.#entry(item, one, page * PAGE + index))))
          .catch(() => this.#asked.delete(name));
    }
  }

  #record(item: Item, one: RecordText, at: number): Line {
    return {id: `${item.id} key ${one.key}`, item, at, key: one.key, value: one.value};
  }

  #entry(item: Item, entry: CachedEntry, at: number): Line {
    return {id: `${item.id} key ${entry.url}`, item, at, key: entry.url, entry};
  }

  async find(text: string, fits: (text: string) => boolean,
             tell: (found: Array<{id: string, place: string, key: string, value: string}>) => boolean): Promise<void> {
    if (!this.isShowing() || !this.#items.length) {
      await this.#load();
    }
    const shown = (line: Line): {id: string, place: string, key: string, value: string} => ({
      id: line.id,
      place: line.at < 0 ? NAMES[line.item.kind][0] : line.item.key,
      key: line.key ?? line.item.key,
      value: line.value ?? line.item.value,
    });
    const own = this.#items.filter(item => fits(`${item.key}\n${item.value}`));
    if (!tell(own.map(item => shown({id: item.id, item, at: -1})))) {
      return;
    }
    for (const item of this.#items) {
      if (item.cache?.count) {
        const entries = await item.world?.do<CachedEntry[]>('seekCached', {...item.cache, query: text}).catch(() => []);
        if (!tell((entries ?? []).filter(one => fits(one.url)).map((one, at) => shown(this.#entry(item, one, at))))) {
          return;
        }
      }
      let after = item.store?.store && item.store.count ? 0 : -1;
      while (after >= 0) {
        const part = await item.world?.do<{found: RecordText[], seen: number, after: number}>(
            'seek', {...item.store, query: text, after}).catch(() => null);
        const found = (part?.found ?? []).filter(one => fits(`${one.key}\n${one.value}`));
        if (!tell(found.map((one, at) => shown(this.#record(item, one, at))))) {
          return;
        }
        after = part?.after || -1;
      }
    }
  }

  async reach(id: string, text: string): Promise<void> {
    this.#kind = null;
    this.#origin = null;
    const inner = id.includes(' key ');
    this.#filter.value = inner ? text : '';
    this.#search(this.#filter.value);
    for (let left = 40; left && !this.#line(id); --left) {
      await new Promise(go => window.setTimeout(go, 50));
    }
    const at = this.#lines.findIndex(line => line.id === id);
    if (at >= 0) {
      this.#choose(id);
      this.#rows.reveal(at, true);
    }
  }

  #search(text: string): void {
    this.#query = text.trim();
    this.#hits.clear();
    this.#foldedNow.clear();
    for (const one of this.#open) {
      if (one.startsWith('shut ')) {
        this.#open.delete(one);
      }
    }
    this.#refresh();
    const query = this.#query;
    if (!query) {
      return;
    }
    for (const item of this.#items) {
      if (item.store?.store && item.store.count) {
        void this.#seekRecords(item, query);
      } else if (item.cache?.count) {
        void item.world?.do<CachedEntry[]>('seekCached', {...item.cache, query}).then(entries => {
          if (this.#query === query) {
            this.#hits.set(item.id, {lines: entries.map((one, at) => this.#entry(item, one, at)), seen: 0, done: true});
            this.#refresh();
          }
        }).catch(() => {});
      }
    }
  }

  async #seekRecords(item: Item, query: string): Promise<void> {
    const hits: Hits = {lines: [], seen: 0, done: false};
    let after = 0;
    let drawn = 0;
    do {
      const part = await item.world?.do<{found: RecordText[], seen: number, after: number}>(
          'seek', {...item.store, query, after}).catch(() => null);
      if (!part || this.#query !== query) {
        return;
      }
      hits.lines.push(...part.found.map((one, index) => this.#record(item, one, hits.lines.length + index)));
      hits.seen += part.seen;
      after = part.after;
      hits.done = !after || hits.lines.length > 20000;
      this.#hits.set(item.id, hits);
      if (hits.done || performance.now() - drawn > 250) {
        drawn = performance.now();
        this.#refresh();
      }
    } while (!hits.done);
  }

  #toggle(item: Item): void {
    if (item.members) {
      const folded = this.#query ? this.#foldedNow : this.#folded;
      if (!folded.delete(item.id)) {
        folded.add(item.id);
      }
      this.#refresh();
      return;
    }
    const id = this.#isOpen(item) !== this.#open.has(item.id) || this.#open.has('shut ' + item.id) ? 'shut ' + item.id :
                                                                                                    item.id;
    if (this.#open.has(id)) {
      this.#open.delete(id);
    } else {
      this.#open.add(id);
    }
    this.#refresh();
  }

  #line(id: string): Line|undefined {
    return this.#lines.find(line => line.id === id);
  }

  #press(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const line = this.#lines[index];
    if (!line || typing(event)) {
      return;
    }
    if (event.button === 2) {
      if (!this.#chosen.has(line.id)) {
        this.#choose(line.id, false);
      }
      return;
    }
    if (event.composedPath().some(one => one instanceof HTMLElement && one.matches('.r-chevron'))) {
      event.preventDefault();
      this.#rows.element.focus();
      this.#toggle(line.item);
      return;
    }
    if (command(event)) {
      if (!this.#chosen.delete(line.id)) {
        this.#chosen.add(line.id);
      }
      this.#last = this.#anchor = line.id;
      this.#rows.redraw();
      return;
    }
    if (event.shiftKey && this.#anchor) {
      event.preventDefault();
      this.#rows.element.focus();
      this.#range(index);
      return;
    }
    if (this.#shown === line.id && this.#chosen.size === 1 && this.#chosen.has(line.id)) {
      return;
    }
    this.#choose(line.id);
  }

  #range(index: number): void {
    const begin = Math.max(0, this.#lines.findIndex(line => line.id === this.#anchor));
    this.#chosen = new Set(this.#lines.slice(Math.min(begin, index), Math.max(begin, index) + 1).map(line => line.id));
    this.#last = this.#lines[index].id;
    this.#rows.redraw();
  }

  #choose(id: string, open = true): void {
    this.#chosen = new Set([id]);
    this.#last = this.#anchor = id;
    if (open || this.#shown !== null) {
      this.#show(id);
    }
    this.#rows.redraw();
  }

  #show(id: string|null): void {
    this.#shown = id;
    this.contentElement.toggleAttribute('data-side', id !== null);
    this.#detail();
    this.#fit();
    this.#drawEdge2();
  }

  #drawEdge2(): void {
    for (const one of this.#edge.children) {
      one.setAttribute('aria-pressed', String(this.#shown === (one as HTMLElement).dataset.view));
    }
  }

  #freshen(): void {
    if (this.#shown === null || ['workers', 'usage', 'manifest', 'new'].includes(this.#shown)) {
      return;
    }
    const line = this.#line(this.#shown);
    const item = line?.item ?? this.#items.find(one => one.id === this.#shown);
    if (!item) {
      if (!this.#typed && this.#shown.includes(' key ') === false) {
        this.#show(null);
      }
      return;
    }
    if (this.#reader.editing || this.#typed || typingIn(this.#side)) {
      return;
    }
    this.#detail(true);
  }

  #detail(keep = false): void {
    const shown = this.#shown;
    if (shown === null) {
      put(this.#side);
      return;
    }
    if (shown === 'workers') {
      this.#workers();
      return;
    }
    if (shown === 'usage') {
      this.#space();
      return;
    }
    if (shown === 'new') {
      return;
    }
    if (shown === 'manifest') {
      const manifest = this.#manifest;
      if (!manifest) {
        return;
      }
      this.#reader.save = null;
      this.#plan('Manifest', '', [], [
        ...manifest.errors.map(one => make('div', 'k-reason', glyph('warning'),
                                           make('span', '', `Line ${one.line}, character ${one.column}: ${one.message}`))),
        this.#fields([{name: 'Address', value: manifest.url}]),
        this.#reader.element,
      ]);
      this.#reader.show({text: manifest.data ?? '', name: 'manifest'}, keep);
      return;
    }
    const line = this.#line(shown) ?? {id: shown, item: this.#items.find(one => one.id === shown) as Item, at: -1};
    if (!line.item) {
      return;
    }
    const {item} = line;
    if (line.entry) {
      void this.#showEntry(line, line.entry);
      return;
    }
    if (line.key !== undefined) {
      void this.#showRecord(line);
      return;
    }
    if (item.store || item.cache || item.members) {
      this.#showHolder(item);
      return;
    }
    if (item.file) {
      void this.#showFile(item);
      return;
    }
    if (item.refused) {
      const [why, cookie, url] = item.refused.split('\n');
      this.#reader.save = null;
      this.#plan(item.key, 'Refused cookie', [], [
        make('div', 'k-reason', glyph('warning'), make('span', '', why)),
        this.#fields([...this.#about(item), {name: 'Sent by', value: url}, {name: 'As sent', value: cookie}]),
        this.#reader.element,
      ]);
      this.#reader.show({text: item.value, name: item.id}, keep);
      return;
    }
    this.#reader.save = text => this.#write(item, item.key, text);
    const own = [
      press('Duplicate', 'r-twin', () => void this.#twin([line])),
      press('Delete', 'bin', () => void this.#remove([line])),
    ];
    const about = this.#about(item);
    this.#plan(item.key, NAMES[item.kind][1], own, [item.cookie ? this.#crumbs(item, about) : about.length > 0 && this.#fields(about), this.#reader.element],
               name => this.#write(item, name, item.value));
    this.#reader.show({text: item.value, name: item.id}, keep);
  }

  #plan(name: string, kind: string, own: HTMLElement[], parts: Reading.Kit.Kid[],
        rename?: (name: string) => Promise<string|null>): void {
    const title = rename ? this.#field({name: 'Key', value: name, go: rename}) : make('span', 'k-name', name);
    title.classList.add('k-title');
    put(this.#side,
        make('div', 'k-bar', title, make('span', 'k-kind', kind), ...own,
             press('Close', 'cross', () => this.#show(null))),
        make('div', 'k-wrong'), ...parts);
  }

  #wrong(text: string): void {
    const box = this.#side.querySelector('.k-wrong');
    box && put(box, ...(text ? [glyph('warning'), make('span', '', text)] : []));
  }

  #field(field: Field): HTMLInputElement {
    const input = make('input', 'k-field');
    input.value = field.value;
    input.spellcheck = false;
    input.setAttribute('aria-label', field.name);
    input.placeholder = field.hint ?? '';
    input.readOnly = !field.go;
    let busy = false;
    const end = async(): Promise<void> => {
      if (busy || !field.go || input.value === field.value) {
        return;
      }
      busy = true;
      const wrong = await field.go(input.value);
      busy = false;
      input.toggleAttribute('data-bad', Boolean(wrong));
      this.#wrong(wrong ?? '');
      if (!wrong) {
        field.value = input.value;
      }
    };
    input.addEventListener('keydown', event => {
      if (event.key === 'Enter' || (event.key === 's' && command(event))) {
        event.preventDefault();
        event.stopPropagation();
        void end();
      } else if (event.key === 'Escape') {
        event.stopPropagation();
        input.value = field.value;
        input.removeAttribute('data-bad');
        this.#wrong('');
        this.#rows.element.focus();
      }
    });
    input.addEventListener('blur', () => void end());
    return input;
  }

  #fields(fields: Field[]): HTMLElement {
    const box = make('div', 'k-fields');
    const checks: HTMLElement[] = [];
    for (const field of fields) {
      if (field.check !== undefined) {
        checks.push(check(field.name, field.check, async on => {
          const wrong = await field.go?.(on ? 'yes' : '');
          this.#wrong(wrong ?? '');
          if (wrong) {
            this.#detail(true);
            this.#wrong(wrong);
          }
        }));
        continue;
      }
      box.append(make('span', 'k-label', field.name));
      if (field.choices) {
        const now = field.choices.find(one => one[0] === field.value);
        const button = make('button', 'k-choice', now?.[1] ?? field.value, glyph('chevron-down', 'small'));
        button.addEventListener('click', event => menu(event, list => {
                                           for (const [id, name] of field.choices ?? []) {
                                             list.defaultSection().appendCheckboxItem(name, async () => {
                                               const wrong = await field.go?.(id);
                                               if (wrong) {
                                                 this.#wrong(wrong);
                                               }
                                             }, {checked: id === field.value, jslogContext: 'choice'});
                                           }
                                         }));
        box.append(button);
      } else if (field.go) {
        box.append(this.#field(field));
      } else if (field.link) {
        const link = make('button', 'k-link', new URL(field.value).hostname);
        link.title = field.value;
        link.addEventListener('click', () => Host.InspectorFrontendHost.InspectorFrontendHostInstance.openInNewTab(
                                           field.value as Platform.DevToolsPath.UrlString));
        box.append(link);
      } else if (field.owner) {
        box.append(make('span', 'k-fact k-owner', field.owner.logo ? Reading.Whose.logo(field.owner) : null, field.value));
      } else {
        box.append(make('span', field.quiet ? 'k-fact quiet' : field.words ? 'k-fact words' : 'k-fact', field.value));
      }
    }
    if (checks.length) {
      box.append(make('div', 'k-checks', ...checks));
    }
    return box;
  }

  #about(item: Item): Field[] {
    const found = this.#whose(item);
    if (!found) {
      return [];
    }
    const {owner, known} = found;
    const fields: Field[] = [
      {name: 'Owner', value: owner.name, owner},
      {name: 'Purpose', value: known.what ?? '', words: true},
      {name: 'Lasts', value: known.lasts ?? '', words: true},
      {name: 'If deleted', value: known.gone ?? '', words: true},
      ...Reading.Whose.parts(found, item.value).map(([name, value, kind]) => ({name, value, words: kind !== ''})),
      {name: 'Documentation', value: known.docs ?? '', link: true},
    ];
    return fields.filter(one => one.value);
  }

  #crumbs(item: Item, about: Field[]): HTMLElement {
    const cookie = item.cookie as Protocol.Network.Cookie;
    const change = (next: Partial<Protocol.Network.Cookie>): Promise<string|null> =>
        this.#bake(item, {...cookie, ...next});
    const ends = cookie.session ? '' : new Date(cookie.expires * 1000).toISOString().replace(/\.\d+Z/, 'Z');
    return this.#fields([
      ...about,
      {name: 'Domain', value: cookie.domain, go: domain => change({domain: domain.trim()})},
      {name: 'Path', value: cookie.path, go: path => change({path: path.trim()})},
      {
        name: 'Expires',
        value: ends,
        hint: 'Until the browser closes',
        go: text => {
          const time = Date.parse(text);
          return !text.trim()  ? change({session: true, expires: -1}) :
              isNaN(time) ? Promise.resolve('This is not a time. Written like 2027-06-01 or 2027-06-01T12:00Z.') :
                            change({session: false, expires: time / 1000});
        },
      },
      ...(cookie.session ? [] : [{name: '', value: around(cookie.expires * 1000), quiet: true}]),
      {
        name: 'SameSite',
        value: cookie.sameSite ?? '',
        choices: [['', 'Not named, counts as Lax'], ['Strict', 'Strict'], ['Lax', 'Lax'], ['None', 'None']],
        go: sameSite => change({sameSite: (sameSite || undefined) as Protocol.Network.CookieSameSite}),
      },
      ...(cookie.priority !== Protocol.Network.CookiePriority.Medium ? [{name: 'Priority', value: cookie.priority}] : []),
      ...(cookie.partitionKey ? [{
        name: 'Partition',
        value: cookie.partitionKey.topLevelSite + (cookie.partitionKey.hasCrossSiteAncestor ? ', in a foreign frame' : ''),
      }] :
                                []),
      {name: 'Secure', value: '', check: cookie.secure, go: on => change({secure: Boolean(on)})},
      {name: 'HttpOnly', value: '', check: cookie.httpOnly, go: on => change({httpOnly: Boolean(on)})},
    ]);
  }

  #showHolder(item: Item): void {
    const own: HTMLElement[] = [];
    const facts: Field[] = [];
    if (item.store) {
      const {store} = item;
      own.push(press('New record', 'plus', () => this.#draft('db', item)),
               press('Delete', 'bin', event => menu(event, list => {
                                        if (store.store) {
                                          list.defaultSection().appendItem(
                                              `Delete the ${count(store.count)} records`, () => void this.#empty(item),
                                              {jslogContext: 'clear'});
                                        }
                                        list.defaultSection().appendItem(`Delete the database “${store.db}”`,
                                                                         () => void this.#drop(item),
                                                                         {jslogContext: 'drop'});
                                      })));
      facts.push({name: 'Database', value: `${store.db}, version ${store.version}`}, {name: 'Records', value: count(store.count)},
                 {
                   name: 'Key',
                   value: store.keyPath === null ? 'given with each record' :
                                                   `${[store.keyPath].flat().join(', ')} in the record`,
                 },
                 {name: '', value: store.auto ? 'counted up by itself' : ''});
      for (const index of store.indexes) {
        facts.push({name: index === store.indexes[0] ? 'Indexes' : '', value: index});
      }
      if (store.bucket) {
        facts.push({name: 'Bucket', value: store.bucket});
      }
    } else if (item.cache) {
      own.push(press('Delete', 'bin', () => void this.#drop(item)));
      facts.push({name: 'Entries', value: count(item.cache.count)});
    } else if (item.members && item.owner) {
      const lines = this.#whole([{id: item.id, item, at: -1}]).filter(line => !line.item.refused);
      if (lines.length) {
        own.push(press(`Delete ${lines.length === 1 ? 'the entry' : `the ${count(lines.length)} entries`}`, 'bin',
                       () => void this.#remove(lines)));
      }
      facts.push({name: 'Purpose', value: item.owner.does ?? '', words: true},
                 {name: 'Documentation', value: item.owner.docs ?? '', link: true},
                 {name: 'Entries', value: count(item.members.length)});
    }
    facts.unshift(...item.members ? [] : this.#about(item));
    facts.push({name: 'Origin', value: item.origin});
    this.#plan(item.key, item.members ? '' : NAMES[item.kind][1], own, [this.#fields(facts.filter(one => one.value)),
                                                     this.#many(item) > 0 && make('div', 'k-more', act(this.#isOpen(item) ? 'Close the list' : 'Show them in the list', () => {
                                                       this.#toggle(item);
                                                       this.#detail();
                                                     }))]);
    if (item.owner?.logo) {
      this.#side.querySelector('.k-title')?.classList.add('words');
      this.#side.querySelector('.k-bar')?.prepend(Reading.Whose.logo(item.owner));
    }
  }

  async #showRecord(line: Line): Promise<void> {
    const {item} = line;
    const key = line.key as string;
    const answer = await item.world?.do<{text: string, gone: boolean}>('read', {...item.store}, key).catch(
        (wrong: Error) => ({text: '', gone: wrong.message}));
    if (this.#shown !== line.id || !answer || this.#reader.editing) {
      return;
    }
    const store = item.store as StoreInfo;
    this.#reader.save = async text => await this.#put(line, key, text);
    this.#plan(this.#plainKey(line), `${store.db} / ${store.store}`, [
      press('Duplicate', 'r-twin', () => void this.#twin([line])),
      press('Delete', 'bin', () => void this.#remove([line])),
    ], [this.#reader.element], store.keyPath === null ? name => this.#rekey(line, name) : undefined);
    const again = this.#reader.value.name === line.id;
    if (typeof answer.gone === 'string') {
      this.#wrong(answer.gone);
    }
    this.#reader.show({text: answer.text, typed: true, name: line.id}, again);
  }

  async #showEntry(line: Line, entry: CachedEntry): Promise<void> {
    const {item} = line;
    const body = await item.world?.do<CachedBody>('cachedBody', {...item.cache, url: entry.url}).catch(
        (wrong: Error) => wrong.message);
    if (this.#shown !== line.id || !body || this.#reader.editing) {
      return;
    }
    const own = [
      press('Save as a file', 'download', () => typeof body !== 'string' &&
                save(entry.url.split('/').pop() || 'answer', body.text, body.base64)),
      press('Delete', 'bin', () => void this.#remove([line])),
    ];
    if (typeof body === 'string') {
      this.#plan(this.#plainKey(line), item.key, own, []);
      this.#wrong(body);
      return;
    }
    const headers = make('details', 'k-headers', make('summary', '', `${body.status} ${body.words}`.trim(),
                                                      make('span', '', `${body.headers.length} headers`)),
                         this.#fields(body.headers.map(([name, value]) => ({name, value}))));
    const image = /^image\//.test(entry.type);
    const parts: Reading.Kit.Kid[] = [headers];
    if (image) {
      const picture = make('img', 'k-picture');
      picture.src = `data:${entry.type};base64,${body.base64 ? body.text : Reading.Layers.toBase64(body.text)}`;
      parts.push(make('div', 'k-board', picture));
    } else {
      parts.push(this.#reader.element);
    }
    this.#plan(this.#plainKey(line), item.key, own, parts);
    if (!image) {
      this.#reader.save = body.base64 ? null : async text => {
        try {
          const done = await item.world?.do<{undo: number}>('cachePut', {...item.cache, url: entry.url, status: body.status,
                                                                words: body.words, headers: body.headers, text});
          this.#did(`Changed ${this.#plainKey(line)}`, () => item.world?.do('cacheBack', {undo: done?.undo}), line.id);
          return null;
        } catch (wrong) {
          return (wrong as Error).message;
        }
      };
      const again = this.#reader.value.name === line.id;
      this.#reader.show(body.base64 ? {text: '', bytes: Uint8Array.from(atob(body.text), one => one.charCodeAt(0)), name: line.id} :
                                      {text: body.text, mime: entry.type.split(';')[0], name: line.id}, again);
    }
  }

  async #showFile(item: Item): Promise<void> {
    const path = item.file?.path as string;
    const file = await item.world?.do<{text: string, base64: boolean, size: number}>('file', {path}).catch(() => null);
    if (this.#shown !== item.id || !file || this.#reader.editing) {
      return;
    }
    const whole = file.size <= 20_000_000;
    this.#reader.save = file.base64 || !whole ? null : async text => {
      const done = await item.world?.do<{undo: number}>('fileWrite', {path, text}).catch((wrong: Error) => wrong);
      if (done instanceof Error) {
        return done.message;
      }
      this.#did(`Changed ${path}`, () => item.world?.do('fileWrite', {path, undo: done?.undo}), item.id);
      return null;
    };
    this.#plan(path, 'File', [
      press('Save as a file', 'download', () => save(path.split('/').pop() as string, file.text, file.base64)),
      press('Delete', 'bin', () => void this.#remove([{id: item.id, item, at: -1}])),
    ], [!whole && make('div', 'k-reason', make('span', '', `The first 20 MB of ${bytes(file.size)}.`)), this.#reader.element]);
    this.#reader.show(file.base64 ? {text: '', bytes: Uint8Array.from(atob(file.text), one => one.charCodeAt(0)), name: item.id} :
                                    {text: file.text, name: item.id}, true);
  }

  #did(say: string, back: () => unknown, stay?: string): void {
    this.#steps.push({say, back: async () => await back()});
    this.#tell(say, true);
    if (stay) {
      const line = this.#line(stay);
      line && this.#forget(line.item.id);
    }
    this.#typed = false;
    void this.#load();
  }

  #tell(say: string, undo: boolean): void {
    window.clearTimeout(this.#tellTimer);
    put(this.#told, make('span', '', say), undo && act('Undo', () => void this.#undo()));
    this.#told.toggleAttribute('data-on', true);
    this.#tellTimer = window.setTimeout(() => this.#told.toggleAttribute('data-on', false), undo ? 9000 : 5000);
  }

  async #undo(): Promise<void> {
    const step = this.#steps.pop();
    if (!step) {
      return;
    }
    try {
      await step.back();
      this.#tell(`Undone: ${step.say[0].toLowerCase()}${step.say.slice(1)}`, false);
    } catch (wrong) {
      this.#tell((wrong as Error).message, false);
    }
    for (const id of [...this.#pages.keys()]) {
      this.#forget(id);
    }
    await this.#load();
    if (this.#query) {
      this.#search(this.#query);
    }
  }

  #storage(item: Item): {storageKey: string, isLocalStorage: boolean} {
    return {storageKey: (item.world as World).key, isLocalStorage: Boolean(item.isLocal)};
  }

  async #setLocal(item: Item, key: string, value: string|null): Promise<string|null> {
    const agent = (item.world as World).target.domstorageAgent();
    const answer = value === null ? await agent.invoke_removeDOMStorageItem({storageId: this.#storage(item), key}) :
                                    await agent.invoke_setDOMStorageItem({storageId: this.#storage(item), key, value});
    const error = answer.getError();
    return !error ? null : /quota/i.test(error) ? 'There is no room left, a site may keep 5 MB here.' : error;
  }

  async #write(item: Item, key: string, value: string): Promise<string|null> {
    if (item.cookie) {
      return await this.#bake(item, {...item.cookie, name: key, value});
    }
    const other = key !== item.key ? this.#items.find(one => one.kind === item.kind && one.world === item.world && one.key === key) :
                                     null;
    if (other) {
      return `“${key}” is there already.`;
    }
    const wrong = await this.#setLocal(item, key, value);
    if (wrong) {
      return wrong;
    }
    if (key !== item.key) {
      await this.#setLocal(item, item.key, null);
      this.#follow(item.id, `${item.kind} ${item.world?.key} ${key}`);
    }
    this.#did(key === item.key ? `Changed ${key}` : `Renamed ${item.key} to ${key}`, async () => {
      if (key !== item.key) {
        await this.#setLocal(item, key, null);
      }
      await this.#setLocal(item, item.key, item.value);
      this.#follow(`${item.kind} ${item.world?.key} ${key}`, item.id);
    });
    return null;
  }

  #follow(old: string, id: string): void {
    if (this.#chosen.delete(old)) {
      this.#chosen.add(id);
    }
    this.#last = this.#last === old ? id : this.#last;
    this.#anchor = this.#anchor === old ? id : this.#anchor;
    this.#shown = this.#shown === old ? id : this.#shown;
  }

  async #setCookie(item: Item, cookie: Protocol.Network.Cookie): Promise<string|null> {
    const origin = /^https?:/.test(item.origin) ? item.origin : `https://${item.origin}`;
    const bare = cookie.domain.replace(/^\./, '');
    const here = new URL(origin);
    const host = cookie.domain.startsWith('.') ? here.hostname : bare || here.hostname;
    const url = `${here.protocol}//${host}${here.port ? ':' + here.port : ''}${cookie.path.startsWith('/') ? cookie.path : '/'}`;
    const crumb = {
      ...cookie,
      expires: cookie.session ? undefined : cookie.expires * 1000,
      partition: cookie.partitionKey?.topLevelSite,
    };
    const why = Reading.Cookies.wouldRefuse(crumb, origin);
    if (why) {
      return why;
    }
    const target = item.world?.target ?? SDK.TargetManager.TargetManager.instance().primaryPageTarget();
    const answer = await target?.networkAgent().invoke_setCookie({
      name: cookie.name,
      value: cookie.value,
      url,
      domain: cookie.domain.startsWith('.') ? cookie.domain : undefined,
      path: cookie.path,
      secure: cookie.secure,
      httpOnly: cookie.httpOnly,
      sameSite: cookie.sameSite,
      expires: cookie.session ? undefined : cookie.expires,
      priority: cookie.priority,
      partitionKey: cookie.partitionKey,
    });
    return !answer || answer.getError() || !answer.success ?
        `The browser refused it${answer?.getError() ? ': ' + answer.getError() : ', without a reason'}.` :
        null;
  }

  async #eat(item: Item, cookie: Protocol.Network.Cookie): Promise<void> {
    const target = item.world?.target ?? SDK.TargetManager.TargetManager.instance().primaryPageTarget();
    await target?.networkAgent().invoke_deleteCookies(
        {name: cookie.name, domain: cookie.domain, path: cookie.path, partitionKey: cookie.partitionKey});
  }

  #cookieId(cookie: Protocol.Network.Cookie): string {
    return `cookie ${cookie.domain} ${cookie.path} ${cookie.partitionKey?.topLevelSite ?? ''} ${cookie.name}`;
  }

  async #bake(item: Item, cookie: Protocol.Network.Cookie): Promise<string|null> {
    const old = item.cookie as Protocol.Network.Cookie;
    const id = this.#cookieId(cookie);
    if (id !== item.id && this.#items.some(one => one.id === id)) {
      return `There is one called “${cookie.name}” at ${cookie.domain}${cookie.path} already.`;
    }
    const wrong = await this.#setCookie(item, cookie);
    if (wrong) {
      return wrong;
    }
    if (id !== item.id) {
      await this.#eat(item, old);
      this.#follow(item.id, id);
    }
    this.#did(old.name === cookie.name ? `Changed ${cookie.name}` : `Renamed ${old.name} to ${cookie.name}`, async () => {
      if (id !== item.id) {
        await this.#eat(item, cookie);
      }
      await this.#setCookie(item, old);
      this.#follow(id, item.id);
    });
    return null;
  }

  async #put(line: Line, key: string, text: string): Promise<string|null> {
    const {item} = line;
    try {
      const done = await item.world?.do<{key: string, undo: number}>('put', {...item.store}, `[${key}, ${text}]`);
      if (done && done.key !== key) {
        this.#follow(line.id, `${item.id} key ${done.key}`);
      }
      this.#did(`Changed ${this.#plainKey(line)}`, () => item.world?.do('back', {undo: done?.undo}));
      this.#forget(item.id);
      return null;
    } catch (wrong) {
      return this.#plainly(wrong as Error);
    }
  }

  async #rekey(line: Line, name: string): Promise<string|null> {
    const {item} = line;
    const text = line.key?.startsWith('"') ? JSON.stringify(name) : name;
    try {
      const was = await item.world?.do<{text: string}>('read', {...item.store}, line.key);
      const done = await item.world?.do<{key: string, undo: number}>('put', {...item.store},
                                                                    `[${line.key}, ${was?.text}, ${text}]`);
      this.#follow(line.id, `${item.id} key ${done?.key}`);
      this.#did(`Renamed ${this.#plainKey(line)} to ${name}`, () => item.world?.do('back', {undo: done?.undo}));
      this.#forget(item.id);
      return null;
    } catch (wrong) {
      return this.#plainly(wrong as Error);
    }
  }

  #plainly(wrong: Error): string {
    const text = wrong.message;
    if (/^SyntaxError/.test(text)) {
      return `It can't be read: ${text.replace(/^SyntaxError: /, '')}.`;
    }
    if (/ConstraintError|already exists/.test(text)) {
      return 'There is a record with this key already, or one with the same value in an index that allows each only once.';
    }
    if (/DataError|evaluating the object store's key path|No key/.test(text)) {
      return 'The key is missing, or it is of a kind a key can not be (text, number, date, bytes or a list of these).';
    }
    if (/DataCloneError/.test(text)) {
      return 'There is something in it that can not be stored, such as a function.';
    }
    return text.replace(/^\w*Error: /, '');
  }

  async #empty(item: Item): Promise<void> {
    const done = await item.world?.do<{undo: number}>('remove', {...item.store, every: true}).catch((wrong: Error) => wrong);
    if (done instanceof Error) {
      this.#tell(this.#plainly(done), false);
      return;
    }
    this.#forget(item.id);
    this.#did(`Deleted ${count(item.store?.count ?? 0)} records`, () => item.world?.do('back', {undo: done?.undo}));
  }

  async #drop(item: Item): Promise<void> {
    const op = item.store ? 'drop' : 'cacheDrop';
    const back = item.store ? 'rebuild' : 'cacheBack';
    const done = await item.world?.do<{undo: number}>(op, {...item.store, ...item.cache}).catch((wrong: Error) => wrong);
    if (done instanceof Error) {
      this.#tell(this.#plainly(done), false);
      return;
    }
    this.#forget(item.id);
    this.#show(null);
    this.#did(`Deleted ${item.store?.db ?? item.key}`, () => item.world?.do(back, {undo: done?.undo}));
  }

  #whole(lines: Line[]): Line[] {
    const all = new Map<string, Line>();
    for (const line of lines) {
      for (const one of line.item.members?.map(item => ({id: item.id, item, at: -1})) ?? [line]) {
        all.set(one.id, one);
      }
    }
    return [...all.values()];
  }

  #taken(): Line[] {
    return this.#whole(this.#lines.filter(line => this.#chosen.has(line.id)));
  }

  async #remove(lines: Line[], say?: string): Promise<void> {
    const backs: Array<() => Promise<unknown>> = [];
    const gone = new Set<string>();
    const many = new Map<Item, Line[]>();
    const going = new Set(lines.map(line => line.id));
    const stays = (line: Line): boolean => !going.has(line.id) && !line.item.members?.every(one => going.has(one.id));
    const begin = this.#lines.findIndex(line => !stays(line));
    const after = begin < 0 ? undefined : this.#lines.slice(begin).find(stays) ?? this.#lines.slice(0, begin).findLast(stays);
    let wrong = '';
    for (const line of lines) {
      const {item} = line;
      try {
        if (line.key !== undefined) {
          const list = many.get(item);
          list ? list.push(line) : many.set(item, [line]);
          continue;
        }
        if (item.refused) {
          continue;
        }
        if (item.cookie) {
          const cookie = item.cookie;
          await this.#eat(item, cookie);
          backs.push(() => this.#setCookie(item, cookie));
        } else if (item.store || item.cache) {
          const op = item.store ? 'drop' : 'cacheDrop';
          if (item.store && gone.has(`${item.world?.key} ${item.store.db}`)) {
            continue;
          }
          const done = await item.world?.do<{undo: number}>(op, {...item.store, ...item.cache});
          item.store && gone.add(`${item.world?.key} ${item.store.db}`);
          this.#forget(item.id);
          backs.push(async () => await item.world?.do(item.store ? 'rebuild' : 'cacheBack', {undo: done?.undo}));
        } else if (item.file) {
          const path = item.file.path;
          const done = await item.world?.do<{undo: number}>('fileRemove', {path});
          backs.push(async () => await item.world?.do('fileWrite', {path, undo: done?.undo}));
        } else {
          await this.#setLocal(item, item.key, null);
          backs.push(() => this.#setLocal(item, item.key, item.value));
        }
      } catch (error) {
        wrong = this.#plainly(error as Error);
      }
    }
    for (const [item, list] of many) {
      try {
        const done = item.store ?
            await item.world?.do<{undo: number}>('remove', {...item.store}, `[${list.map(line => line.key).join(', ')}]`) :
            await item.world?.do<{undo: number}>('cacheRemove', {...item.cache, urls: list.map(line => line.entry?.url)});
        this.#forget(item.id);
        backs.push(async () => await item.world?.do(item.store ? 'back' : 'cacheBack', {undo: done?.undo}));
      } catch (error) {
        wrong = this.#plainly(error as Error);
      }
    }
    if (wrong) {
      this.#tell(wrong, false);
    }
    if (!backs.length) {
      return;
    }
    if (this.#shown && lines.some(line => line.id === this.#shown)) {
      this.#show(null);
    }
    this.#chosen = new Set(after ? [after.id] : []);
    this.#last = this.#anchor = after?.id ?? '';
    const name = lines[0].key !== undefined ? this.#plainKey(lines[0]) : lines[0].item.key;
    this.#did(say ?? (lines.length === 1 ? `Deleted ${name}` : `Deleted ${count(lines.length)} entries`), async () => {
      for (const back of backs.reverse()) {
        await back();
      }
    });
  }

  async #twin(lines: Line[]): Promise<void> {
    const backs: Array<() => Promise<unknown>> = [];
    let last = '';
    for (const line of lines) {
      const {item} = line;
      if (item.refused || line.entry || (line.key === undefined && (item.store || item.cache || item.file))) {
        this.#tell('This can not be duplicated', false);
        continue;
      }
      if (line.key !== undefined) {
        const done = await item.world?.do<{key: string, undo: number}>('twin', {...item.store}, line.key).catch(
            (wrong: Error) => wrong);
        if (done instanceof Error) {
          this.#tell(this.#plainly(done), false);
          continue;
        }
        this.#forget(item.id);
        last = `${item.id} key ${done?.key}`;
        backs.push(async () => await item.world?.do('back', {undo: done?.undo}));
        continue;
      }
      let name = `${item.key} copy`;
      for (let many = 2; this.#items.some(one => one.kind === item.kind && one.key === name); ++many) {
        name = `${item.key} copy ${many}`;
      }
      if (item.cookie) {
        const cookie = {...item.cookie, name: name.replaceAll(' ', '-')};
        const wrong = await this.#setCookie(item, cookie);
        if (wrong) {
          this.#tell(wrong, false);
          continue;
        }
        last = this.#cookieId(cookie);
        backs.push(() => this.#eat(item, cookie));
      } else {
        await this.#setLocal(item, name, item.value);
        last = `${item.kind} ${item.world?.key} ${name}`;
        backs.push(() => this.#setLocal(item, name, null));
      }
    }
    if (!backs.length) {
      return;
    }
    this.#chosen = new Set([last]);
    this.#last = this.#anchor = last;
    this.#did(backs.length === 1 ? 'Duplicated' : `Duplicated ${backs.length} entries`, async () => {
      for (const back of backs) {
        await back();
      }
    });
    await this.#loading;
    if (this.#line(last)) {
      this.#show(last);
    }
  }

  #newMenu(event: MouseEvent): void {
    const stores = this.#items.filter(item => item.store?.store);
    const kind = this.#kind;
    if (kind === 'cookie' || kind === 'local' || kind === 'session' || (kind === 'db' && stores.length === 1)) {
      this.#draft(kind, stores[0]);
      return;
    }
    menu(event, list => {
      const first = list.defaultSection();
      for (const one of ['cookie', 'local', 'session'] as const) {
        first.appendItem({cookie: 'Cookie', local: 'LocalStorage', session: 'SessionStorage'}[one], () => this.#draft(one),
                         {jslogContext: one});
      }
      for (const item of stores) {
        list.editSection().appendItem(`Record in ${item.key}`, () => this.#draft('db', item), {jslogContext: 'db'});
      }
      list.footerSection().appendItem('File', () => this.#draft('file'), {jslogContext: 'file'});
    });
  }

  #draft(kind: Kind, store?: Item): void {
    const world = store?.world ?? this.#worlds.find(one => one.origin === this.#origin) ?? this.#worlds[0];
    if (!world) {
      return;
    }
    const reader = new Reading.Reader.Reader();
    const info = store?.store;
    const inside = info && info.keyPath !== null;
    const name = make('input', 'k-field k-title');
    name.placeholder = kind === 'file' ? 'Name, folders with a slash' : inside ? '' : kind === 'db' ? info?.auto ? 'Key, or empty to count up' : 'Key' : kind === 'cookie' ? 'Name' : 'Key';
    name.spellcheck = false;
    name.setAttribute('aria-label', 'Key');
    const make_ = async(text: string): Promise<string|null> => {
      const key = name.value;
      if (kind === 'db') {
        const written = /^(-?\d+(\.\d+)?|new Date\(.*\)|\[.*\]|".*")$/.test(key) ? key : key ? JSON.stringify(key) : 'undefined';
        try {
          const done = await world.do<{key: string, undo: number}>('put', {...info, add: true},
                                                                  `[${inside ? 'undefined' : written}, ${text}]`);
          const id = `${store?.id} key ${done.key}`;
          this.#forget(store?.id as string);
          this.#open.add(store?.id as string);
          this.#end(id, `Added ${key || done.key}`, () => world.do('back', {undo: done.undo}));
          return null;
        } catch (wrong) {
          return this.#plainly(wrong as Error);
        }
      }
      if (!key && kind !== 'cookie') {
        name.focus();
        return kind === 'file' ? 'It needs a name first.' : 'It needs a key first.';
      }
      const item: Item = {id: '', kind, world, origin: world.origin, key, value: text, size: 0, isLocal: kind === 'local'};
      if (kind === 'file') {
        if (this.#items.some(one => one.file?.path === key)) {
          return 'There is a file with this name already.';
        }
        const done = await world.do('fileWrite', {path: key, text}).catch((wrong: Error) => wrong);
        if (done instanceof Error) {
          return this.#plainly(done);
        }
        this.#end(`file ${world.key} ${key}`, `Added ${key}`, () => world.do('fileRemove', {path: key}));
        return null;
      }
      if (kind === 'cookie') {
        const cookie = {
          name: key,
          value: text,
          domain: new URL(world.origin).hostname,
          path: '/',
          expires: -1,
          session: true,
          secure: world.origin.startsWith('https:'),
          httpOnly: false,
          size: 0,
          priority: Protocol.Network.CookiePriority.Medium,
        } as Protocol.Network.Cookie;
        if (this.#items.some(one => one.id === this.#cookieId(cookie))) {
          return 'There is a cookie with this name already.';
        }
        const wrong = await this.#setCookie(item, cookie);
        if (!wrong) {
          this.#end(this.#cookieId(cookie), `Added ${key}`, () => this.#eat(item, cookie));
        }
        return wrong;
      }
      if (this.#items.some(one => one.kind === kind && one.world === world && one.key === key)) {
        return `“${key}” is there already.`;
      }
      const wrong = await this.#setLocal(item, key, text);
      if (!wrong) {
        this.#end(`${kind} ${world.key} ${key}`, `Added ${key}`, () => this.#setLocal(item, key, null));
      }
      return wrong;
    };
    this.#show('new');
    this.#typed = true;
    const where = this.#worlds.length > 1 && !store ? world.origin.replace(/^https?:\/\//, '') : '';
    put(this.#side,
        make('div', 'k-bar', inside ? make('span', 'k-name k-title', `New in ${store?.key}`) : name,
             make('span', 'k-kind', [kind === 'db' ? inside ? '' : store?.key : `New in ${NAMES[kind][0]}`, where].filter(Boolean).join(', ')),
             press('Close', 'cross', () => {
               this.#typed = false;
               this.#show(null);
             })),
        make('div', 'k-wrong'), reader.element);
    reader.save = make_;
    name.addEventListener('keydown', event => {
      if (event.key === 'Enter') {
        event.preventDefault();
        reader.focus();
      }
    });
    const begin = async(): Promise<string> => {
      if (kind !== 'db' || !store) {
        return '';
      }
      const like = this.#pages.get(store.id)?.get(0)?.[0]?.value ??
          (await world.do<RecordText[]>('records', {...info, skip: 0, take: 1}).catch(() => []))[0]?.value;
      const json = like ? Reading.Json.Json.parse(like, true) : null;
      if (!json || json.kind(0) !== Reading.Json.Kind.OBJECT) {
        return inside ? `{\n  ${[info.keyPath].flat().map(path => `${JSON.stringify(path)}: ""`).join(',\n  ')}\n}` : '""';
      }
      const out: string[] = [];
      const free = ['{}', '[]', '""', '0', 'false', 'null', 'undefined'];
      for (let at = 1; at < json.length; at = json.next(at)) {
        if (json.hasKey(at) && json.end(at) < json.text.length && !(info?.auto && json.key(at) === info.keyPath)) {
          out.push(`${JSON.stringify(json.key(at))}: ${json.labels.has(at) ? `new ${json.labels.get(at)}([])` : free[json.kind(at)]}`);
        }
      }
      return `{\n  ${out.join(',\n  ')}\n}`;
    };
    void begin().then(text => {
      reader.show({text, typed: kind === 'db', name: 'new'});
      reader.edit();
      window.setTimeout(() => inside ? undefined : name.focus(), 60);
    });
  }

  #end(id: string, say: string, back: () => unknown): void {
    this.#typed = false;
    const before = this.#last;
    this.#did(say, back);
    void (async () => {
      await this.#loading;
      if (this.#last !== before) {
        return;
      }
      this.#chosen = new Set([id]);
      this.#last = this.#anchor = id;
      const item = this.#items.find(one => id.startsWith(one.id));
      if (item && (this.#line(id) || id.includes(' key '))) {
        window.setTimeout(() => {
          if (this.#last !== id) {
            return;
          }
          this.#show(this.#line(id) ? id : null);
          const index = this.#lines.findIndex(line => line.id === id);
          index >= 0 && this.#rows.reveal(index, true);
        }, item.store ? 300 : 0);
      }
    })();
  }

  #clearMenu(event: MouseEvent): void {
    const lines = this.#lines.filter(line => line.key !== undefined || (line.at < 0 && !(this.#query && this.#hits.get(line.item.id)?.lines.length)));
    const tops = this.#whole(this.#query ? lines : lines.filter(line => line.at < 0 && !line.item.refused))
                     .filter(line => !line.item.refused);
    const mine = tops.filter(line => !this.#whose(line.item));
    const only = this.#query || this.#kind || this.#origin;
    menu(event, list => {
      const section = list.defaultSection();
      const chosen = this.#taken().filter(line => !line.item.refused);
      if (chosen.length) {
        section.appendItem(chosen.length === 1 ? 'Delete the chosen one' : `Delete the ${count(chosen.length)} chosen`,
                           () => void this.#remove(chosen), {jslogContext: 'delete'});
      }
      if (tops.length) {
        section.appendItem(only ? `Delete the ${count(tops.length)} shown` : `Delete all ${count(tops.length)} entries`,
                           () => void this.#remove(tops), {jslogContext: 'delete'});
      }
      if (mine.length && mine.length < tops.length) {
        section.appendItem(`Delete only the site’s own ${count(mine.length)}`, () => void this.#remove(mine),
                           {jslogContext: 'delete'});
      }
      list.footerSection().appendItem('Delete everything, service workers too. Can not be undone', () => void this.#wipe(),
                                      {jslogContext: 'wipe'});
    });
  }

  async #wipe(): Promise<void> {
    for (const world of this.#worlds) {
      await world.target.storageAgent().invoke_clearDataForStorageKey({storageKey: world.key, storageTypes: 'all'});
      await world.target.storageAgent().invoke_clearDataForOrigin({origin: world.origin, storageTypes: 'all'});
    }
    for (const item of this.#items) {
      if (item.cookie) {
        await this.#eat(item, item.cookie);
      } else if (item.kind === 'session') {
        await this.#setLocal(item, item.key, null);
      }
    }
    this.#steps = [];
    this.#pages.clear();
    this.#show(null);
    this.#tell('Everything is gone', false);
    await this.#load();
  }

  #double(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const line = this.#lines[index];
    const target = event.composedPath().find(one => one instanceof HTMLElement && one.matches('.key, .value')) as HTMLElement|undefined;
    if (!line || !target || line.item.refused || typing(event)) {
      return;
    }
    event.preventDefault();
    if ((line.item.store || line.item.cache) && line.key === undefined) {
      this.#toggle(line.item);
      return;
    }
    const isKey = target.matches('.key');
    const {item} = line;
    if (isKey && !line.entry && !item.file && (line.key === undefined || item.store?.keyPath === null)) {
      this.#type(target, line.key !== undefined ? this.#plainKey(line) : item.key,
                 name => line.key !== undefined ? this.#rekey(line, name) : this.#write(item, name, item.value));
      return;
    }
    if (!isKey && line.key === undefined && !item.file && item.value.length < 300 && !item.value.includes('\n')) {
      this.#type(target, item.value, text => this.#write(item, item.key, text));
      return;
    }
    this.#show(line.id);
    window.setTimeout(() => this.#reader.edit(), 120);
  }

  #type(cell: HTMLElement, text: string, go: (text: string) => Promise<string|null>): void {
    const input = make('input', 'r-type');
    input.value = text;
    input.spellcheck = false;
    this.#typed = true;
    this.#inline = true;
    const old = [...cell.childNodes];
    cell.replaceChildren(input);
    input.focus();
    input.select();
    let over = false;
    const end = async(apply: boolean): Promise<void> => {
      if (over) {
        return;
      }
      over = true;
      if (apply && input.value !== text) {
        const wrong = await go(input.value);
        if (wrong) {
          over = false;
          input.toggleAttribute('data-bad', true);
          this.#tell(wrong, false);
          return;
        }
      }
      this.#typed = false;
      this.#inline = false;
      cell.replaceChildren(...old);
      if (this.#later) {
        this.#later = false;
        this.#refresh();
      } else {
        this.#columns();
      }
      this.#rows.element.focus();
    };
    input.addEventListener('keydown', event => {
      event.stopPropagation();
      if (event.key === 'Enter') {
        event.preventDefault();
        void end(true);
      } else if (event.key === 'Escape') {
        event.preventDefault();
        void end(false);
      }
    });
    input.addEventListener('blur', () => void end(!input.hasAttribute('data-bad')));
  }

  async #full(line: Line): Promise<string> {
    const {item} = line;
    if (line.entry) {
      return (await item.world?.do<CachedBody>('cachedBody', {...item.cache, url: line.entry.url}))?.text ?? '';
    }
    if (line.key !== undefined) {
      const text = (await item.world?.do<{text: string}>('read', {...item.store}, line.key))?.text ?? '';
      return Reading.Json.Json.parse(text, true).pretty();
    }
    return item.file ? (await item.world?.do<{text: string}>('file', {path: item.file.path}))?.text ?? '' : item.value;
  }

  async #texts(): Promise<string> {
    const lines = this.#taken();
    if (lines.length === 1) {
      return await this.#full(lines[0]);
    }
    const out: string[] = [];
    for (const line of lines) {
      const name = line.key !== undefined ? this.#plainKey(line) : line.item.key;
      out.push(`${name}\t${await this.#full(line)}`);
    }
    return out.join('\n');
  }

  async #asJson(): Promise<string> {
    const out: string[] = [];
    for (const line of this.#taken()) {
      const name = line.key !== undefined ? this.#plainKey(line) : line.item.key;
      const text = await this.#full(line);
      const json = Reading.Layers.looksLikeJson(text) ? Reading.Json.Json.parse(text) : null;
      out.push(`  ${JSON.stringify(name)}: ${json && !json.flaw ? json.pretty().replaceAll('\n', '\n  ') : JSON.stringify(text)}`);
    }
    return `{\n${out.join(',\n')}\n}`;
  }

  #menu(event: MouseEvent): void {
    const pressed = this.#lines[this.#rows.indexOf(event)];
    if (!pressed) {
      return;
    }
    const lines = this.#taken();
    const one = lines.length === 1;
    const line = one ? lines[0] : pressed;
    const root = this.#rows.element.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null};
    const marked = root.getSelection?.()?.toString() ?? '';
    const {item} = line;
    const holder = line.key === undefined && Boolean(item.store || item.cache);
    menu(event, list => {
      const clip = list.clipboardSection();
      if (marked) {
        clip.appendItem('Copy selection', () => copy(marked), {jslogContext: 'copy'});
      }
      if (!holder) {
        clip.appendItem(one ? 'Copy value' : `Copy ${count(lines.length)} as a table`, () => void this.#texts().then(copy),
                        {jslogContext: 'copy'});
      }
      if (one) {
        Reading.Reads.items(list, event);
        clip.appendItem('Copy key', () => copy(line.key !== undefined ? this.#plainKey(line) : item.key), {jslogContext: 'copy'});
      }
      if (!holder && !line.entry) {
        clip.appendItem('Copy as JSON', () => void this.#asJson().then(copy), {jslogContext: 'copy'});
      }
      if (item.refused) {
        clip.appendItem('Copy the line that was sent', () => copy(item.refused?.split('\n')[1] ?? ''), {jslogContext: 'copy'});
        return;
      }
      const change = list.editSection();
      if (holder && item.store) {
        change.appendItem('New record', () => this.#draft('db', item), {jslogContext: 'new'});
      }
      if (!holder && !line.entry && !item.file) {
        change.appendItem('Duplicate', () => void this.#twin(lines), {jslogContext: 'twin'});
      }
      change.appendItem(holder && one ? item.store ? `Delete the database “${item.store.db}”` : 'Delete this cache' :
                            one ? 'Delete' : `Delete ${count(lines.length)}`,
                        () => void this.#remove(lines), {jslogContext: 'delete'});
      if (holder && one && item.store?.count) {
        change.appendItem(`Delete its ${count(item.store.count)} records`, () => void this.#empty(item), {jslogContext: 'clear'});
      }
    });
  }

  #key(event: KeyboardEvent): void {
    const mod = command(event);
    if (mod && event.key === 'f' && !typingIn(this.#side)) {
      event.preventDefault();
      event.stopPropagation();
      this.#filter.focus();
      this.#filter.select();
      return;
    }
    const inFilter = event.composedPath()[0] === this.#filter;
    if (inFilter && event.key === 'Escape' && this.#filter.value) {
      event.stopPropagation();
      this.#filter.value = '';
      this.#search('');
      return;
    }
    if (inFilter && (event.key === 'ArrowDown' || event.key === 'Enter') && this.#lines.length) {
      event.preventDefault();
      this.#rows.element.focus();
      this.#choose(this.#lines[0].id, event.key === 'Enter');
      return;
    }
    if (mod && event.key === 'z' && !typing(event)) {
      event.preventDefault();
      event.stopPropagation();
      void this.#undo();
      return;
    }
    if (event.composedPath()[0] !== this.#rows.element) {
      return;
    }
    const at = this.#lines.findIndex(line => line.id === this.#last);
    const line = this.#lines[at];
    const move = (to: number): void => {
      const index = Math.max(0, Math.min(to, this.#lines.length - 1));
      if (!this.#lines[index]) {
        return;
      }
      if (event.shiftKey) {
        this.#range(index);
      } else {
        this.#choose(this.#lines[index].id, false);
      }
      this.#rows.reveal(index);
    };
    switch (event.key) {
      case 'ArrowDown':
        move(at + 1);
        break;
      case 'ArrowUp':
        move(at - 1);
        break;
      case 'PageDown':
        move(at + this.#rows.page());
        break;
      case 'PageUp':
        move(at - this.#rows.page());
        break;
      case 'Home':
        move(0);
        break;
      case 'End':
        move(this.#lines.length - 1);
        break;
      case 'ArrowRight':
      case 'ArrowLeft':
        if (!line) {
          return;
        }
        if (line.key === undefined && this.#many(line.item) && this.#isOpen(line.item) === (event.key === 'ArrowLeft')) {
          this.#toggle(line.item);
        } else if (line.key !== undefined && event.key === 'ArrowLeft') {
          move(this.#lines.findIndex(one => one.id === line.item.id));
        } else if (event.key === 'ArrowLeft') {
          const group = this.#lines.findIndex(one => one.item.members?.includes(line.item));
          group >= 0 && move(group);
        }
        break;
      case 'Enter':
        if (!line) {
          return;
        }
        this.#show(line.id);
        if (!line.item.refused && !line.item.members && !(line.key === undefined && (line.item.store || line.item.cache))) {
          window.setTimeout(() => this.#reader.edit(), 120);
        }
        break;
      case ' ':
        line && this.#show(this.#shown === line.id ? null : line.id);
        break;
      case 'Escape':
        if (this.#shown === null) {
          return;
        }
        this.#show(null);
        break;
      case 'Delete':
      case 'Backspace':
        void this.#remove(this.#taken());
        break;
      case 'a':
        if (!mod) {
          return;
        }
        this.#chosen = new Set(this.#lines.map(one => one.id));
        this.#rows.redraw();
        break;
      case 'd':
        if (!mod) {
          return;
        }
        void this.#twin(this.#taken());
        break;
      default:
        return;
    }
    event.preventDefault();
    event.stopPropagation();
  }

  #registrations(): Array<[SDK.ServiceWorkerManager.ServiceWorkerManager, SDK.ServiceWorkerManager.ServiceWorkerRegistration]> {
    const origins = new Set(this.#worlds.map(world => world.origin));
    const out: Array<[SDK.ServiceWorkerManager.ServiceWorkerManager, SDK.ServiceWorkerManager.ServiceWorkerRegistration]> = [];
    const seen = new Set<string>();
    for (const manager of SDK.TargetManager.TargetManager.instance().models(SDK.ServiceWorkerManager.ServiceWorkerManager)) {
      for (const one of manager.registrations().values()) {
        if (origins.has(new URL(one.scopeURL).origin) && !one.isRedundant() && !seen.has(one.id)) {
          seen.add(one.id);
          out.push([manager, one]);
        }
      }
    }
    return out;
  }

  #workers(): void {
    const parts: HTMLElement[] = [];
    for (const [manager, one] of this.#registrations()) {
      const box = make('div', 'k-worker');
      const script = [...one.versions.values()][0]?.scriptURL ?? '';
      box.append(make('div', 'k-row-of', make('span', 'k-script', script.replace(new URL(one.scopeURL).origin, '')),
                      act('Update', () => void manager.updateRegistration(one.id)),
                      act('Unregister', () => {
                        manager.deleteRegistration(one.id);
                        window.setTimeout(() => void this.#load(), 300);
                      })));
      box.append(this.#fields([{name: 'Scope', value: one.scopeURL}]));
      for (const version of [...one.versions.values()].sort((a, b) => Number(b.id) - Number(a.id))) {
        if (version.isStoppedAndRedundant()) {
          continue;
        }
        const words = version.isActivated() ? 'Active' : version.isInstalled() ? 'Waiting' : version.isInstalling() ? 'Installing' :
            version.isActivating() ? 'Becoming active' : version.isRedundant() ? 'Replaced' : 'New';
        const age = version.scriptResponseTime ? `, from ${when(version.scriptResponseTime * 1000)}` : '';
        box.append(make('div', 'k-row-of', make('span', 'k-state', `${words}, ${version.isRunning() ? 'running' : version.runningStatus}${age}`),
                        version.isInstalled() && act('Skip waiting', () => void manager.skipWaiting(one.scopeURL)),
                        version.isRunning() ? act('Stop', () => void manager.stopWorker(version.id)) :
                                              version.isStartable() && act('Start', () => void manager.startWorker(one.scopeURL))));
      }
      for (const error of one.errors) {
        box.append(make('div', 'k-reason', glyph('warning'), make('span', '', `${error.errorMessage} (${error.sourceURL}:${error.lineNumber})`)));
      }
      parts.push(box);
    }
    const settings = Common.Settings.Settings.instance();
    const force = settings.createSetting('service-worker-update-on-reload', false);
    const bypass = settings.createSetting('bypass-service-worker', false);
    parts.push(make('div', 'k-checks', check('Update on reload', force.get(), on => force.set(on)),
                    check('Bypass for network', bypass.get(), on => bypass.set(on))));
    this.#plan('Service workers', '', [], parts);
  }

  #space(): void {
    const usage = this.#usage;
    if (!usage) {
      return;
    }
    const names: Record<string, string> = {
      indexeddb: 'IndexedDB',
      cache_storage: 'Cache Storage',
      service_workers: 'Service workers',
      file_systems: 'Files',
      websql: 'WebSQL',
      shared_storage: 'Shared storage',
      local_storage: 'LocalStorage',
      interest_groups: 'Interest groups',
      other: 'Other',
    };
    const main = this.#worlds[0];
    const limit = async(text: string): Promise<string|null> => {
      const size = text.trim() ? Number(text.replace(',', '.')) * 1e6 : undefined;
      if (size !== undefined && !(size >= 0)) {
        return 'A number of megabytes, or empty.';
      }
      const answer = await main.target.storageAgent().invoke_overrideQuotaForOrigin({origin: main.origin, quotaSize: size});
      void this.#load();
      return answer.getError() ?? null;
    };
    this.#plan('Storage used', main.origin.replace(/^https?:\/\//, ''), [], [
      this.#fields([
        ...usage.usageBreakdown.filter(one => one.usage > 0).sort((a, b) => b.usage - a.usage).map(
            one => ({name: names[one.storageType] ?? one.storageType, value: bytes(one.usage)})),
        {name: 'Total', value: `${bytes(usage.usage)} of ${bytes(usage.quota)}`},
        {
          name: 'Simulate quota',
          value: usage.overrideActive ? String(usage.quota / 1e6) : '',
          hint: 'MB',
          go: limit,
        },
      ]),
    ]);
  }
}

function typingIn(element: HTMLElement): boolean {
  const root = element.getRootNode() as ShadowRoot;
  let active = root.activeElement;
  if (!active || !element.contains(active)) {
    return false;
  }
  while (active.shadowRoot?.activeElement) {
    active = active.shadowRoot.activeElement;
  }
  return active instanceof HTMLElement && !(active instanceof HTMLInputElement && active.readOnly) &&
      (active.isContentEditable || active.matches('input, textarea'));
}

function opensTree(value: string): boolean {
  return Reading.Layers.looksLikeJson(value);
}
