import * as SDK from '../../core/sdk/sdk.js';
import type * as Protocol from '../../generated/protocol.js';

const NAME = 'DevToolsKept';

export interface StoreInfo {
  db: string;
  version: number;
  store: string;
  keyPath: string|string[]|null;
  auto: boolean;
  indexes: string[];
  count: number;
  bucket: string;
}

export interface CacheInfo {
  cache: string;
  count: number;
}

export interface FileInfo {
  path: string;
  size: number;
  changed: number;
}

export interface RecordText {
  key: string;
  value: string;
}

export interface CachedEntry {
  url: string;
  method: string;
  status: number;
  type: string;
  size: number;
}

export interface CachedBody {
  status: number;
  words: string;
  headers: Array<[string, string]>;
  text: string;
  base64: boolean;
}

type Answer = Record<string, unknown>;

async function work(op: string, a: Record<string, any>): Promise<unknown> {
  const all = globalThis as unknown as {kept?: {bin: Map<number, any>, next: number, parts: unknown[], value: unknown}};
  const home = all.kept ??= {bin: new Map(), next: 1, parts: [], value: undefined};
  const done = <T>(request: IDBRequest<T>): Promise<T> => new Promise((yes, no) => {
    request.onsuccess = () => yes(request.result);
    request.onerror = () => no(request.error);
  });
  const ended = (deal: IDBTransaction): Promise<void> => new Promise((yes, no) => {
    deal.oncomplete = () => yes();
    deal.onerror = deal.onabort = () => no(deal.error ?? new Error('The database took it back'));
  });
  const factory = async (bucket: string): Promise<IDBFactory> =>
      bucket ? (await (navigator as any).storageBuckets.open(bucket)).indexedDB : indexedDB;
  const enter = async (name: string, bucket = ''): Promise<IDBDatabase> => {
    const source = await factory(bucket);
    return await new Promise((yes, no) => {
      const request = source.open(name);
      let fresh = false;
      request.onupgradeneeded = () => {
        fresh = true;
        request.transaction?.abort();
      };
      request.onsuccess = () => {
        const db = request.result;
        db.onversionchange = () => db.close();
        yes(db);
      };
      request.onerror = event => {
        event.preventDefault();
        no(fresh ? new Error('This database is gone') : request.error);
      };
    });
  };
  const write = (value: any, parts: unknown[], most = Infinity): string => {
    const seen = new Set<unknown>();
    let long = 0;
    const put = (text: string): string => {
      long += text.length;
      if (long > most) {
        throw seen;
      }
      return text;
    };
    const out: string[] = [];
    const say = (text: string): void => {
      out.push(text);
      put(text);
    };
    const part = (what: unknown, name: string): void => {
      parts.push(what);
      const [begin, end] = ['/' + '*', '*' + '/'];
      say(`kept[${parts.length - 1}] ${begin} ${name.replaceAll(end, '')} ${end}`);
    };
    const list = (items: Iterable<unknown>): void => {
      let first = true;
      for (const item of items) {
        if (!first) {
          say(', ');
        }
        first = false;
        visit(item);
      }
    };
    const visit = (one: any): void => {
      switch (typeof one) {
        case 'string':
          say(JSON.stringify(one));
          return;
        case 'number':
          say(Object.is(one, -0) ? '-0' : String(one));
          return;
        case 'bigint':
          say(`${one}n`);
          return;
        case 'boolean':
        case 'undefined':
          say(String(one));
          return;
        case 'object':
          break;
        default:
          part(one, typeof one);
          return;
      }
      if (one === null) {
        say('null');
        return;
      }
      const kind = Object.prototype.toString.call(one).slice(8, -1);
      if (kind === 'Date') {
        say(isNaN(one) ? 'new Date(NaN)' : `new Date("${one.toISOString()}")`);
        return;
      }
      if (kind === 'RegExp') {
        const source = JSON.stringify(one.source).replaceAll('(', '\\u0028').replaceAll(')', '\\u0029');
        say(`new RegExp(${source}, "${one.flags}")`);
        return;
      }
      if (seen.has(one)) {
        part(one, 'the same object again');
        return;
      }
      seen.add(one);
      if (ArrayBuffer.isView(one) && kind !== 'DataView') {
        say(`new ${kind}([`);
        list(one as unknown as Iterable<unknown>);
        say('])');
      } else if (Array.isArray(one)) {
        say('[');
        list(one);
        say(']');
      } else if (kind === 'Map') {
        say('new Map([');
        list(one);
        say('])');
      } else if (kind === 'Set') {
        say('new Set([');
        list(one);
        say('])');
      } else if (kind === 'Object') {
        say('{');
        let first = true;
        for (const [key, item] of Object.entries(one)) {
          say(`${first ? '' : ', '}${JSON.stringify(key)}: `);
          first = false;
          visit(item);
        }
        say('}');
      } else if (kind === 'Blob' || kind === 'File') {
        part(one, `${kind}${one.name ? ' ' + one.name : ''} ${one.type || 'without a type'}, ${one.size} bytes`);
      } else if (kind === 'ArrayBuffer') {
        part(one, `ArrayBuffer, ${one.byteLength} bytes`);
      } else {
        part(one, kind);
      }
      seen.delete(one);
    };
    try {
      visit(value);
    } catch (wrong) {
      if (wrong !== seen) {
        throw wrong;
      }
      return out.join('').slice(0, most);
    }
    return out.join('');
  };
  const short = (value: unknown): string => write(value, [], 400);
  const text = (value: unknown): string => write(value, []);
  const hold = (what: unknown): number => {
    home.bin.set(home.next, what);
    return home.next++;
  };
  const caching = (): CacheStorage => {
    if (typeof caches === 'undefined') {
      throw new Error('Only https sites have a cache storage');
    }
    return caches;
  };
  const root = async(): Promise<any> => await (navigator.storage as any).getDirectory();
  const reach = async(path: string, create = false): Promise<[any, string]> => {
    const names = path.split('/');
    const last = names.pop() as string;
    let folder = await root();
    for (const name of names) {
      folder = await folder.getDirectoryHandle(name, {create});
    }
    return [folder, last];
  };
  const toText = (data: Uint8Array): {text: string, base64: boolean} => {
    try {
      const open = new TextDecoder('utf-8', {fatal: true, ignoreBOM: true}).decode(data);
      if (!/[\x00-\x08\x0e-\x1a]/.test(open.slice(0, 4000))) {
        return {text: open, base64: false};
      }
    } catch {
    }
    let binary = '';
    for (let at = 0; at < data.length; at += 8192) {
      binary += String.fromCharCode(...data.subarray(at, at + 8192));
    }
    return {text: btoa(binary), base64: true};
  };
  const exact = (): {ignoreVary: boolean} => ({ignoreVary: true});

  switch (op) {
    case 'stores': {
      const out: unknown[] = [];
      const buckets = [''];
      try {
        buckets.push(...await (navigator as any).storageBuckets.keys());
      } catch {
      }
      for (const bucket of buckets) {
        const source = await factory(bucket);
        for (const {name, version} of await source.databases()) {
          if (name === undefined) {
            continue;
          }
          const db = await enter(name, bucket);
          const names = [...db.objectStoreNames];
          if (names.length) {
            const deal = db.transaction(names);
            for (const store of names) {
              const box = deal.objectStore(store);
              out.push({
                db: name,
                version,
                store,
                keyPath: box.keyPath,
                auto: box.autoIncrement,
                indexes: [...box.indexNames].map(one => {
                  const index = box.index(one);
                  return `${one} (${[index.keyPath].flat().join(', ')}${index.unique ? ', unique' : ''}${
                      index.multiEntry ? ', each entry' : ''})`;
                }),
                count: await done(box.count()),
                bucket,
              });
            }
          } else {
            out.push({db: name, version, store: '', keyPath: null, auto: false, indexes: [], count: 0, bucket});
          }
          db.close();
        }
      }
      return out;
    }
    case 'records': {
      const db = await enter(a.db, a.bucket);
      const box = db.transaction(a.store).objectStore(a.store);
      let range: IDBKeyRange|undefined;
      if (a.skip) {
        const at: any = await new Promise((yes, no) => {
          const request = box.openKeyCursor();
          let moved = false;
          request.onsuccess = () => {
            if (!request.result || moved) {
              yes(request.result);
            } else {
              moved = true;
              request.result.advance(a.skip);
            }
          };
          request.onerror = () => no(request.error);
        });
        if (!at) {
          db.close();
          return [];
        }
        range = IDBKeyRange.lowerBound(at.primaryKey);
      }
      const [keys, values] = await Promise.all([done(box.getAllKeys(range, a.take)), done(box.getAll(range, a.take))]);
      db.close();
      return keys.map((key, index) => ({key: text(key), value: short(values[index])}));
    }
    case 'seek': {
      const db = await enter(a.db, a.bucket);
      const box = db.transaction(a.store).objectStore(a.store);
      const need = a.query.toLowerCase();
      const found: unknown[] = [];
      const after = home.bin.get(a.after);
      home.bin.delete(a.after);
      let range = after ? IDBKeyRange.lowerBound(after.key, true) : undefined;
      let seen = 0;
      let next = 0;
      const begun = performance.now();
      while (true) {
        const [keys, values] = await Promise.all([done(box.getAllKeys(range, 200)), done(box.getAll(range, 200))]);
        keys.forEach((key, index) => {
          const name = text(key);
          const whole = text(values[index]);
          const at = whole.toLowerCase().indexOf(need);
          if (at >= 0 || name.toLowerCase().includes(need)) {
            found.push({key: name, value: at > 300 ? whole.slice(at - 60, at + 340) : whole.slice(0, 400)});
          }
        });
        seen += keys.length;
        if (keys.length < 200) {
          break;
        }
        range = IDBKeyRange.lowerBound(keys[keys.length - 1], true);
        if (performance.now() - begun > 40 || found.length > 2000) {
          next = hold({key: keys[keys.length - 1]});
          break;
        }
      }
      db.close();
      return {found, seen, after: next};
    }
    case 'read': {
      const db = await enter(a.db, a.bucket);
      const value = await done(db.transaction(a.store).objectStore(a.store).get(home.value as IDBValidKey));
      db.close();
      const parts: unknown[] = [];
      const out = write(value, parts);
      home.parts = parts;
      return {text: out, gone: value === undefined};
    }
    case 'put': {
      const [key, value, other] = home.value as [IDBValidKey | undefined, unknown, IDBValidKey | undefined];
      const db = await enter(a.db, a.bucket);
      const deal = db.transaction(a.store, 'readwrite');
      const over = ended(deal);
      over.catch(() => {});
      const box = deal.objectStore(a.store);
      const inside = box.keyPath !== null;
      const before: unknown[] = [];
      const keep = async(one: IDBValidKey): Promise<void> => {
        before.push([one, await done(box.count(one)) ? await done(box.get(one)) : undefined]);
      };
      if (key !== undefined) {
        await keep(key);
      }
      if (other !== undefined && !inside) {
        if (indexedDB.cmp(other, key as IDBValidKey)) {
          await keep(other);
          box.delete(key as IDBValidKey);
        }
        const now = await done(box.put(value, other));
        await over;
        db.close();
        return {key: text(now), undo: hold({...a, before})};
      }
      let now: IDBValidKey;
      try {
        now = await done(a.add ? inside || key === undefined ? box.add(value) : box.add(value, key) :
                                 inside ? box.put(value) :
                                          box.put(value, key));
      } catch (wrong) {
        db.close();
        throw wrong;
      }
      if (key === undefined) {
        before.push([now, undefined]);
      } else if (inside && !a.add && indexedDB.cmp(now, key)) {
        box.delete(key);
        before.push([now, undefined]);
      }
      await over;
      db.close();
      return {key: text(now), undo: hold({...a, before})};
    }
    case 'twin': {
      const db = await enter(a.db, a.bucket);
      const deal = db.transaction(a.store, 'readwrite');
      const over = ended(deal);
      const box = deal.objectStore(a.store);
      const key = home.value as IDBValidKey;
      const value: any = await done(box.get(key));
      const path = typeof box.keyPath === 'string' ? box.keyPath : null;
      const last: any = (await done(box.openKeyCursor(null, 'prev')))?.primaryKey;
      const fresh = typeof key === 'number' && typeof last === 'number' ? Math.floor(last) + 1 :
          typeof key === 'string'                                       ? `${key} copy` :
                                                                          undefined;
      let now: IDBValidKey;
      if (path && !path.includes('.')) {
        if (box.autoIncrement) {
          delete value[path];
        } else if (fresh !== undefined) {
          value[path] = fresh;
        }
        now = await done(box.add(value));
      } else {
        now = await done(box.autoIncrement || fresh === undefined ? box.add(value) : box.add(value, fresh));
      }
      await over;
      db.close();
      return {key: text(now), undo: hold({...a, before: [[now, undefined]]})};
    }
    case 'remove': {
      const db = await enter(a.db, a.bucket);
      const deal = db.transaction(a.store, 'readwrite');
      const over = ended(deal);
      const box = deal.objectStore(a.store);
      const keys = a.every ? await done(box.getAllKeys()) : home.value as IDBValidKey[];
      const before: unknown[] = [];
      for (const key of keys) {
        before.push([key, await done(box.get(key))]);
      }
      if (a.every) {
        box.clear();
      } else {
        for (const key of keys) {
          box.delete(key);
        }
      }
      await over;
      db.close();
      return {undo: hold({...a, before})};
    }
    case 'back': {
      const was = home.bin.get(a.undo);
      if (!was) {
        throw new Error('The page was loaded again, so this can no longer be undone');
      }
      home.bin.delete(a.undo);
      const db = await enter(was.db, was.bucket);
      const deal = db.transaction(was.store, 'readwrite');
      const over = ended(deal);
      const box = deal.objectStore(was.store);
      for (const [key, value] of was.before) {
        if (value === undefined) {
          box.delete(key);
        }
      }
      for (const [key, value] of was.before) {
        if (value !== undefined) {
          if (box.keyPath === null) {
            box.put(value, key);
          } else {
            box.put(value);
          }
        }
      }
      await over;
      db.close();
      return {};
    }
    case 'drop': {
      const db = await enter(a.db, a.bucket);
      const names = [...db.objectStoreNames];
      const stores: unknown[] = [];
      if (names.length) {
        const deal = db.transaction(names);
        for (const store of names) {
          const box = deal.objectStore(store);
          stores.push({
            name: store,
            keyPath: box.keyPath,
            auto: box.autoIncrement,
            indexes: [...box.indexNames].map(one => {
              const index = box.index(one);
              return [one, index.keyPath, {unique: index.unique, multiEntry: index.multiEntry}];
            }),
            keys: await done(box.getAllKeys()),
            values: await done(box.getAll()),
          });
        }
      }
      const version = db.version;
      db.close();
      const source = await factory(a.bucket);
      await new Promise<void>((yes, no) => {
        const request = source.deleteDatabase(a.db);
        request.onsuccess = () => yes();
        request.onerror = () => no(request.error);
        request.onblocked = () => setTimeout(
            () => no(new Error('The page has this database open, it goes as soon as the page lets go of it')), 1500);
      });
      return {undo: hold({db: a.db, bucket: a.bucket, version, stores})};
    }
    case 'rebuild': {
      const was = home.bin.get(a.undo);
      if (!was) {
        throw new Error('The page was loaded again, so this can no longer be undone');
      }
      const source = await factory(was.bucket);
      await new Promise<void>((yes, no) => {
        const request = source.open(was.db, was.version);
        request.onupgradeneeded = () => {
          for (const store of was.stores) {
            const box = request.result.createObjectStore(
                store.name,
                store.keyPath === null ? {autoIncrement: store.auto} :
                                         {keyPath: store.keyPath, autoIncrement: store.auto});
            for (const [name, path, options] of store.indexes) {
              box.createIndex(name, path, options);
            }
            store.values.forEach((value: unknown, index: number) => {
              if (store.keyPath === null) {
                box.put(value, store.keys[index]);
              } else {
                box.put(value);
              }
            });
          }
        };
        request.onsuccess = () => {
          request.result.close();
          yes();
        };
        request.onerror = () => no(request.error);
      });
      return {};
    }
    case 'caches': {
      const out: unknown[] = [];
      if (typeof caches === 'undefined') {
        return out;
      }
      for (const cache of await caches.keys()) {
        out.push({cache, count: (await (await caches.open(cache)).keys()).length});
      }
      return out;
    }
    case 'cached': {
      const cache = await caching().open(a.cache);
      const keys = (await cache.keys()).slice(a.skip, a.skip + a.take);
      return await Promise.all(keys.map(async one => {
        const response = await cache.match(one, {...exact(), ignoreMethod: true});
        return {
          url: one.url,
          method: one.method,
          status: response?.status ?? 0,
          type: response?.headers.get('content-type') ?? '',
          size: Number(response?.headers.get('content-length') ?? -1),
        };
      }));
    }
    case 'seekCached': {
      const cache = await caching().open(a.cache);
      const need = a.query.toLowerCase();
      const out: unknown[] = [];
      for (const one of await cache.keys()) {
        const response = await cache.match(one, {...exact(), ignoreMethod: true});
        const type = response?.headers.get('content-type') ?? '';
        const texts = /text|json|javascript|xml/.test(type);
        if (one.url.toLowerCase().includes(need) || (texts && (await response?.text())?.toLowerCase().includes(need))) {
          out.push({
            url: one.url,
            method: one.method,
            status: response?.status ?? 0,
            type,
            size: Number(response?.headers.get('content-length') ?? -1),
          });
        }
        if (out.length >= 2000) {
          break;
        }
      }
      return out;
    }
    case 'cachedBody': {
      const cache = await caching().open(a.cache);
      const response = await cache.match(a.url, {...exact(), ignoreMethod: true});
      if (!response) {
        throw new Error('This entry is gone');
      }
      const data = new Uint8Array(await response.arrayBuffer());
      return {status: response.status, words: response.statusText, headers: [...response.headers], ...toText(data)};
    }
    case 'cachePut': {
      const cache = await caching().open(a.cache);
      const old = await cache.match(a.url, {...exact(), ignoreMethod: true});
      const headers = new Headers(a.headers);
      headers.delete('content-encoding');
      const body = new TextEncoder().encode(a.text);
      if (headers.has('content-length')) {
        headers.set('content-length', String(body.length));
      }
      await cache.put(a.url, new Response([101, 204, 205, 304].includes(a.status) ? null : body,
                                          {status: a.status, statusText: a.words, headers}));
      return {undo: hold({cache: a.cache, before: [[new Request(a.url), old]]})};
    }
    case 'cacheRemove': {
      const cache = await caching().open(a.cache);
      const before: unknown[] = [];
      for (const url of a.urls) {
        before.push([new Request(url), await cache.match(url, {...exact(), ignoreMethod: true})]);
        await cache.delete(url, {...exact(), ignoreMethod: true});
      }
      return {undo: hold({cache: a.cache, before})};
    }
    case 'cacheDrop': {
      const cache = await caching().open(a.cache);
      const before: unknown[] = [];
      for (const one of await cache.keys()) {
        before.push([one, await cache.match(one, exact())]);
      }
      await caching().delete(a.cache);
      return {undo: hold({cache: a.cache, before})};
    }
    case 'cacheBack': {
      const was = home.bin.get(a.undo);
      if (!was) {
        throw new Error('The page was loaded again, so this can no longer be undone');
      }
      const cache = await caching().open(was.cache);
      for (const [request, response] of was.before) {
        if (response) {
          await cache.put(request, response);
        } else {
          await cache.delete(request, exact());
        }
      }
      return {};
    }
    case 'files': {
      const out: unknown[] = [];
      const walk = async(folder: any, path: string): Promise<void> => {
        for await (const [name, one] of folder.entries()) {
          if (one.kind === 'directory') {
            await walk(one, `${path}${name}/`);
          } else if (out.length < 5000) {
            const file = await one.getFile();
            out.push({path: path + name, size: file.size, changed: file.lastModified});
          }
        }
      };
      try {
        await walk(await root(), '');
      } catch {
      }
      return out;
    }
    case 'file': {
      const [folder, name] = await reach(a.path);
      const file = await (await folder.getFileHandle(name)).getFile();
      return {type: file.type, size: file.size,
              ...toText(new Uint8Array(await file.slice(0, 20_000_000).arrayBuffer()))};
    }
    case 'fileWrite': {
      const [folder, name] = await reach(a.path, true);
      const was = await folder.getFileHandle(name).then((one: any) => one.getFile())
                      .then((one: File) => one.arrayBuffer())
                      .catch(() => null);
      const out = await (await folder.getFileHandle(name, {create: true})).createWritable();
      await out.write(a.undo ? home.bin.get(a.undo).data : a.text);
      await out.close();
      return {undo: hold({data: was})};
    }
    case 'fileRemove': {
      const [folder, name] = await reach(a.path);
      const data = await (await (await folder.getFileHandle(name)).getFile()).arrayBuffer();
      await folder.removeEntry(name);
      return {undo: hold({data})};
    }
  }
  throw new Error(op);
}

const WORK = `async function(op, text) { return await (${work.toString()})(op, JSON.parse(text)); }`;

export class World {
  readonly key: string;
  readonly origin: string;
  readonly main: boolean;
  #frame: SDK.ResourceTreeModel.ResourceTreeFrame;
  #context: Promise<Protocol.Runtime.ExecutionContextId>|null = null;
  #turn: Promise<unknown> = Promise.resolve();

  constructor(key: string, frame: SDK.ResourceTreeModel.ResourceTreeFrame, main: boolean) {
    this.key = key;
    this.#frame = frame;
    this.main = main;
    this.origin = SDK.StorageKeyManager.parseStorageKey(key).origin.replace(/\/$/, '');
  }

  get target(): SDK.Target.Target {
    return this.#frame.resourceTreeModel().target();
  }

  get url(): string {
    return this.#frame.url;
  }

  #enter(): Promise<Protocol.Runtime.ExecutionContextId> {
    this.#context ??= this.target.pageAgent().invoke_createIsolatedWorld({frameId: this.#frame.id, worldName: NAME})
                          .then(answer => {
                            if (answer.getError()) {
                              throw new Error('The page is not there any more');
                            }
                            return answer.executionContextId;
                          });
    return this.#context;
  }

  async #value(text: string): Promise<void> {
    const answer = await this.target.runtimeAgent().invoke_evaluate({
      expression: `globalThis.kept ??= {bin: new Map(), next: 1, parts: [], value: undefined};
globalThis.kept.value = (kept => (${text}
))(globalThis.kept.parts); 1`,
      contextId: await this.#enter(),
      silent: true,
      returnByValue: true,
      allowUnsafeEvalBlockedByCSP: true,
    });
    const wrong = answer.exceptionDetails?.exception?.description?.split('\n')[0];
    if (answer.getError() || wrong) {
      throw new Error(wrong ?? 'The page is not there any more');
    }
  }

  async do<T = Answer>(op: string, args: Record<string, unknown> = {}, value?: string): Promise<T> {
    const turn = this.#turn.then(async () => {
      if (value !== undefined) {
        await this.#value(value);
      }
      const answer = await this.target.runtimeAgent().invoke_callFunctionOn({
        functionDeclaration: WORK,
        executionContextId: await this.#enter(),
        arguments: [{value: op}, {value: JSON.stringify(args)}],
        awaitPromise: true,
        returnByValue: true,
        silent: true,
      });
      const error = answer.getError();
      if (error) {
        this.#context = null;
        throw new Error(error);
      }
      const wrong = answer.exceptionDetails?.exception;
      if (wrong) {
        throw new Error(String(wrong.description ?? wrong.value ?? 'It did not work').split('\n')[0]);
      }
      return answer.result.value as T;
    });
    this.#turn = turn.catch(() => {});
    return await turn;
  }
}
