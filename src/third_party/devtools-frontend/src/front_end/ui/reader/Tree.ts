import {Json, Kind, plain} from './Json.js';
import {isTimeName} from './Decode.js';
import {around, command, copy, glyph, make, mark, menu, moment, put} from './Kit.js';
import {close, mayOpen, open, type Opened} from './Layers.js';
import * as Reads from './Reads.js';
import {Rows} from './Rows.js';
import * as Said from './Said.js';

const HIGH = 20;
const STEP = 14;
const SPAN = 2 ** 32;

interface Page {
  json: Json|null;
  lines: string[];
  deep: number;
  opened: Opened|null;
  page: number;
  node: number;
}

export interface Find {
  at: number;
  all: number;
}

export class Tree {
  readonly element: HTMLElement;
  readonly #rows: Rows;
  #pages: Page[] = [];
  #list: number[] = [];
  #open = new Set<number>();
  #inner = new Map<number, number>();
  #chosen = 0;
  #query = '';
  #hits: number[] = [];
  #hit = -1;
  #wide = 7.23;
  #touched = false;
  #tallest = 0;
  #field: HTMLInputElement|null = null;
  edit: ((text: string) => void)|null = null;
  found: ((find: Find) => void)|null = null;
  tell: Record<string, Said.Told>|null = null;

  constructor() {
    this.#rows = new Rows(HIGH, (index, row) => this.#draw(index, row));
    this.element = this.#rows.element;
    this.element.classList.add('r-tree');
    this.element.setAttribute('role', 'tree');
    let wide = 0;
    new ResizeObserver(() => {
      if (!this.#field?.isConnected && Math.abs(this.element.clientWidth - wide) > 4) {
        wide = this.element.clientWidth;
        this.#rows.redraw();
      }
    }).observe(this.element);
    Reads.watch(this.element);
    this.element.addEventListener('mousedown', event => this.#press(event));
    this.element.addEventListener('dblclick', event => this.#double(event));
    this.element.addEventListener('contextmenu', event => this.#menu(event));
    this.element.addEventListener('keydown', event => this.#key(event));
    this.element.addEventListener('copy', event => this.#copy(event));
  }

  fit(tallest: number): void {
    this.#tallest = tallest;
    this.element.style.flex = 'none';
    this.#size();
  }

  #size(): void {
    if (this.#tallest) {
      this.element.style.maxHeight = `${this.#tallest}px`;
      this.element.style.height = this.#free() ? 'auto' : `${Math.min(this.#tallest, this.#list.length * HIGH)}px`;
    }
  }

  #free(): boolean {
    return Boolean(this.#tallest && this.tell && Object.keys(this.tell).length) && this.#list.length <= 300;
  }

  get json(): Json|null {
    return this.#pages[0]?.json ?? null;
  }

  set(json: Json, keep = false): void {
    const paths = keep ? this.#paths() : null;
    const top = this.element.scrollTop;
    this.#pages = [{json, lines: [], deep: 0, opened: null, page: -1, node: -1}];
    this.#inner.clear();
    this.#open.clear();
    this.#field = null;
    if (paths) {
      this.#reopen(paths);
    } else {
      this.#first(json);
      this.#chosen = 0;
      this.#touched = false;
    }
    this.#list = this.#below(0, 0, true);
    this.#chosen = Math.min(this.#chosen, this.#list.length - 1);
    this.#size();
    this.#rows.fill(this.#list.length, this.#free());
    this.element.scrollTop = keep ? top : 0;
    if (this.#query) {
      void this.find(this.#query, false);
    }
  }

  openAll(): void {
    const json = this.json;
    if (!json) {
      return;
    }
    for (let node = 0; node < json.length; ++node) {
      if (json.holds(node) && json.count(node)) {
        this.#open.add(node);
      }
    }
    this.#refill();
  }

  closeAll(): void {
    this.#open.clear();
    this.#open.add(0);
    this.#refill();
  }

  async find(query: string, go = true): Promise<void> {
    this.#query = query;
    this.#hits = [];
    this.#hit = -1;
    const json = this.json;
    if (query && json) {
      const need = query.toLowerCase();
      const written = JSON.stringify(query).slice(1, -1).toLowerCase();
      const size = 4_000_000;
      let last = -1;
      for (let begin = 0; begin < json.text.length; begin += size) {
        const part = json.text.slice(begin, begin + size + written.length).toLowerCase();
        for (const one of new Set([need, written])) {
          for (let at = part.indexOf(one); at >= 0 && at < size; at = part.indexOf(one, at + 1)) {
            const node = json.at(begin + at);
            const real = json.holds(node) ? begin + at < json.start(node) : begin + at < json.end(node);
            if (real && node !== last) {
              this.#hits.push(node);
              last = node;
            }
          }
        }
        if (begin + size < json.text.length) {
          await new Promise(next => setTimeout(next));
          if (this.#query !== query) {
            return;
          }
        }
      }
    }
    if (this.#hits.length && go) {
      this.step(1);
    } else {
      this.#rows.redraw();
      this.found?.({at: 0, all: this.#hits.length});
    }
  }

  step(by: number): void {
    if (!this.#hits.length) {
      return;
    }
    this.#hit = (this.#hit + by + this.#hits.length) % this.#hits.length;
    this.show(this.#hits[this.#hit]);
    this.found?.({at: this.#hit + 1, all: this.#hits.length});
  }

  show(node: number): void {
    const json = this.json;
    if (!json) {
      return;
    }
    let changed = false;
    for (let up = json.parent(node); up >= 0; up = json.parent(up)) {
      if (!this.#open.has(up)) {
        this.#open.add(up);
        changed = true;
      }
    }
    if (changed) {
      this.#list = this.#below(0, 0, true);
      this.#size();
    this.#rows.fill(this.#list.length, this.#free());
    }
    this.#touched = true;
    this.#chosen = this.#list.indexOf(node);
    this.#rows.reveal(this.#chosen, true);
    this.#rows.redraw();
  }

  #first(json: Json): void {
    if (json.length <= 300) {
      for (let node = 0; node < json.length; ++node) {
        if (json.holds(node)) {
          this.#open.add(node);
        } else if (json.kind(node) === Kind.STRING && json.end(node) - json.start(node) < 6000 &&
                   json.key(node) !== 'signature' && this.#opens(this.#pages[0], node) === 'value') {
          this.#enter(node, 'value');
        }
      }
      return;
    }
    let room = 400;
    let level = [0];
    while (level.length && room > 0) {
      const next: number[] = [];
      for (const node of level) {
        if (!json.holds(node) || (node && json.count(node) > room)) {
          continue;
        }
        this.#open.add(node);
        room -= json.count(node);
        for (let at = node + 1; at < json.next(node) && next.length < 400; at = json.next(at)) {
          next.push(at);
        }
      }
      level = next;
    }
  }

  #paths(): Set<string> {
    const json = this.json;
    return new Set(json ? [...this.#open].filter(id => id < SPAN).map(id => json.path(id)) : []);
  }

  #reopen(paths: Set<string>): void {
    const json = this.json;
    if (!json) {
      return;
    }
    const visit = (node: number): void => {
      if (!paths.has(json.path(node))) {
        return;
      }
      const way = this.#opens(this.#pages[0], node);
      if (!way) {
        return;
      }
      this.#enter(node, way);
      for (let at = node + 1; at < json.next(node); at = json.next(at)) {
        visit(at);
      }
    };
    visit(0);
  }

  #split(id: number): [Page, number, number] {
    const page = Math.floor(id / SPAN);
    return [this.#pages[page], id - page * SPAN, page];
  }

  #below(page: number, node: number, self: boolean): number[] {
    const out: number[] = [];
    const json = this.#pages[page].json;
    if (!json) {
      return this.#pages[page].lines.map((_, index) => page * SPAN + index);
    }
    const stop = json.next(node);
    let at = self ? node : node + 1;
    while (at < stop) {
      if (json.labels.size && json.count(at) === 2 && json.pair(json.next(at + 1)) >= 0) {
        at = json.next(at + 1);
      }
      const id = page * SPAN + at;
      out.push(id);
      if (!this.#open.has(id)) {
        at = json.next(at);
        continue;
      }
      const inner = this.#inner.get(id);
      if (inner !== undefined) {
        for (const one of this.#below(inner, 0, !this.#pages[inner].json?.holds(0))) {
          out.push(one);
        }
      }
      ++at;
    }
    return out;
  }

  #refill(): void {
    const chosen = this.#list[this.#chosen];
    this.#list = this.#below(0, 0, true);
    this.#chosen = Math.max(0, this.#list.indexOf(chosen));
    this.#size();
    this.#rows.fill(this.#list.length, this.#free());
  }

  #deep(page: Page, node: number): number {
    const json = page.json;
    let deep = page.deep + (json?.depth(node) ?? 0);
    for (let up = json?.labels.size ? node : -1; json && up >= 0; up = json.parent(up)) {
      deep -= json.pair(up) >= 0 ? 1 : 0;
    }
    return deep;
  }

  #lined(page: Page, node: number): boolean {
    const json = page.json as Json;
    if (!this.element.clientWidth) {
      return false;
    }
    const long = json.end(node) - json.start(node);
    const room = this.element.clientWidth - this.#deep(page, node) * STEP - 40 -
        (json.hasKey(node) ? (json.keyRange(node)[1] - json.keyRange(node)[0]) * this.#wide : 24);
    return long * this.#wide > room || json.text.slice(json.start(node), json.start(node) + 2000).includes('\\n');
  }

  #opens(page: Page, node: number): 'holds'|'value'|'lines'|null {
    const json = page.json;
    if (!json) {
      return null;
    }
    if (json.holds(node)) {
      return json.count(node) ? 'holds' : null;
    }
    if (json.kind(node) !== Kind.STRING) {
      return null;
    }
    const long = json.end(node) - json.start(node);
    if (long > 8 && long < 300_000 && mayOpen(json.string(node))) {
      const opened = open(json.string(node));
      if (opened.layers.length || opened.tree) {
        return 'value';
      }
    }
    return this.#lined(page, node) ? 'lines' : null;
  }

  #toggle(index: number): void {
    const id = this.#list[index];
    const [page, node] = this.#split(id);
    const way = this.#opens(page, node);
    if (!way) {
      return;
    }
    if (this.#open.has(id)) {
      this.#open.delete(id);
      this.#inner.delete(id);
    } else {
      this.#enter(id, way);
    }
    this.#chosen = index;
    const before = this.#list.length;
    this.#refill();
    this.#rows.shift(index, this.#list.length - before);
  }

  #enter(id: number, way: 'holds'|'value'|'lines'): void {
    const [page, node, number] = this.#split(id);
    this.#open.add(id);
    if (way === 'holds') {
      return;
    }
    const text = (page.json as Json).string(node);
    const opened = way === 'value' ? open(text) : null;
    const json = opened?.tree ? Json.parse(opened.text) : null;
    const deep = this.#deep(page, node) + (json?.holds(0) ? 0 : 1);
    this.#pages.push({
      json,
      lines: json ? [] : this.#break(opened?.text ?? text, deep),
      deep,
      opened,
      page: number,
      node,
    });
    const inner = this.#pages.length - 1;
    this.#inner.set(id, inner);
    this.#open.add(inner * SPAN);
    for (let at = 0; json && at < json.length && json.length < 300; ++at) {
      if (json.holds(at)) {
        this.#open.add(inner * SPAN + at);
      }
    }
  }

  #break(text: string, deep: number): string[] {
    const wide = Math.max(20, Math.floor((this.element.clientWidth - deep * STEP - 44) / this.#wide));
    const out: string[] = [];
    for (const line of text.split('\n')) {
      let at = 0;
      do {
        let end = at + wide;
        if (end < line.length) {
          const space = line.lastIndexOf(' ', end);
          end = space > at + wide / 2 ? space + 1 : end;
        }
        out.push(line.slice(at, end));
        at = end;
      } while (at < line.length);
    }
    return out;
  }

  #draw(index: number, row: HTMLElement): void {
    const id = this.#list[index];
    const [page, node] = this.#split(id);
    const json = page.json;
    const deep = this.#deep(page, node);
    row.style.paddingLeft = `${8 + deep * STEP}px`;
    row.setAttribute('role', 'treeitem');
    row.toggleAttribute('data-chosen', this.#touched && index === this.#chosen);
    if (!json) {
      row.classList.add('r-line');
      put(row, make('span', 'r-space'), make('span', 'r-string', ...mark(page.lines[node], this.#query)));
      return;
    }
    const way = this.#opens(page, node);
    const isOpen = this.#open.has(id) && way !== null;
    const chevron = make('button', 'r-chevron', way && glyph('chevron-right'));
    chevron.tabIndex = -1;
    chevron.toggleAttribute('data-open', isOpen);
    if (way) {
      chevron.setAttribute('aria-label', isOpen ? 'Close' : 'Open');
      row.setAttribute('aria-expanded', String(isOpen));
    }
    const named = json.parent(node) >= 0;
    const pair = json.pair(node);
    const key = pair >= 0 ?
        make('span', 'r-pair', ...mark(json.kind(pair) === Kind.STRING ? json.string(pair) : say(json.raw(pair)), this.#query)) :
        named && make('span', json.hasKey(node) ? 'r-key' : 'r-number-key', ...mark(json.key(node), this.#query));
    put(row, chevron, key, named && make('span', 'r-colon', pair >= 0 ? ' \u2192' : ':'), this.#value(page, node, way, isOpen));
  }

  #value(page: Page, node: number, way: string|null, isOpen: boolean): HTMLElement {
    const json = page.json as Json;
    const kind = json.kind(node);
    if (kind <= Kind.ARRAY) {
      const label = json.labels.get(node) ?? '';
      const many = json.count(node);
      const size = make('span', 'r-size', kind === Kind.OBJECT ? `{${many}}` : `${label}[${many}]`);
      if (isOpen || !many) {
        return make('span', 'r-value', size);
      }
      const end = Math.min(json.end(node), json.start(node) + 400);
      const peek = json.text.slice(json.start(node) + (label ? label.length + 6 : 1), end).replace(/\s+/g, ' ')
                       .replace(/[\]}]\)?$/, '');
      return make('span', 'r-value', size, make('span', 'r-peek', ...mark(peek, this.#query)));
    }
    if (kind === Kind.STRING) {
      const all = json.string(node);
      const text = make('span', 'r-string', ...mark((all.length > 3000 ? all.slice(0, 3000) : all).replace(/\s*\n\s*/g, ' '), this.#query));
      Reads.sign(text, {
        text: all,
        name: this.#called(json, node),
        show: way === 'value' ? () => this.#toggle(this.#list.indexOf(this.#pages.indexOf(page) * SPAN + node)) : null,
        shown: () => isOpen,
      });
      return make('span', 'r-value', text, !all && make('span', 'r-size', 'empty'), this.#note(page, node));
    }
    const raw = json.raw(node);
    const date = kind === Kind.SPECIAL ? /^new Date\("([^"]+)"/.exec(raw) : null;
    const time = date ? Date.parse(date[1]) : kind === Kind.NUMBER && isTimeName(this.#called(json, node)) ? moment(raw) : null;
    const name = ['', '', '', 'r-number', 'r-word', 'r-word', 'r-special'][kind];
    return make('span', 'r-value', make('span', name, ...mark(kind === Kind.SPECIAL ? say(raw) : raw, this.#query)),
                time !== null && make('span', 'r-hint', around(time)), this.#note(page, node));
  }

  #called(json: Json, node: number): string {
    let at = node;
    while (at > 0 && !json.hasKey(at)) {
      at = json.parent(at);
    }
    return at > 0 ? json.key(at) : '';
  }

  #note(page: Page, node: number): HTMLElement|null {
    const json = page.json;
    if (!this.tell || !json || page !== this.#pages[0] || !json.hasKey(node)) {
      return null;
    }
    const up = json.parent(node);
    const holder = up > 0 ? json.parent(up) : -1;
    const top = up === 0 || holder === 0 && json.kind(0) === Kind.ARRAY;
    const key = json.key(node);
    if (!top || !Object.hasOwn(this.tell, key)) {
      return null;
    }
    const hint = Said.hold(make('span', 'r-hint r-note', make('span', '', Said.textOf(this.tell[key])), Said.sign(this.tell[key])), this.tell[key]);
    hint.title = Said.textOf(this.tell[key]);
    return hint;
  }

  #press(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    if (index < 0 || event.button === 2 && index === this.#chosen) {
      return;
    }
    if (event.composedPath().some(one => one instanceof HTMLInputElement)) {
      return;
    }
    const chevron = event.composedPath().some(one => one instanceof HTMLElement && one.matches('.r-chevron, .r-size, .r-chip'));
    this.choose(index);
    if (chevron && event.button === 0) {
      event.preventDefault();
      this.element.focus();
      this.#toggle(index);
    }
  }

  choose(index: number): void {
    this.#touched = true;
    this.#rows.row(this.#chosen)?.removeAttribute('data-chosen');
    this.#chosen = Math.max(0, Math.min(index, this.#list.length - 1));
    this.#rows.row(this.#chosen)?.setAttribute('data-chosen', '');
  }

  #double(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const target = event.composedPath()[0];
    if (index < 0 || !(target instanceof HTMLElement) || !this.edit) {
      return;
    }
    const [page, node] = this.#split(this.#list[index]);
    if (!page.json) {
      return;
    }
    if (target.closest('.r-key')) {
      event.preventDefault();
      this.#type(index, true);
    } else if (!page.json.holds(node) && target.closest('.r-value')) {
      event.preventDefault();
      this.#type(index, false);
    }
  }

  #type(index: number, name: boolean): void {
    this.#rows.reveal(index);
    const row = this.#rows.row(index);
    const [page, node, number] = this.#split(this.#list[index]);
    const json = page.json;
    const part = row?.querySelector(name ? '.r-key' : '.r-value');
    if (!row || !json || !part || !this.edit || (name && !json.hasKey(node))) {
      return;
    }
    const isText = name || json.kind(node) === Kind.STRING;
    const before = name ? json.key(node) : isText ? json.string(node) : json.raw(node);
    const field = make('input', 'r-type');
    field.value = before;
    field.spellcheck = false;
    field.style.width = `${Math.min(before.length + 3, 200)}ch`;
    this.#field = field;
    part.replaceWith(field);
    field.focus();
    field.select();
    let over = false;
    const end = (apply: boolean): void => {
      if (over) {
        return;
      }
      const now = field.value;
      if (apply && now !== before) {
        const raw = isText ? JSON.stringify(now) : now.trim();
        if (!isText && Json.parse(raw, json.typed).flaw) {
          field.toggleAttribute('data-bad', true);
          field.title = 'Not a value. Text needs quotes.';
          return;
        }
        over = true;
        const [begin, stop] = name ? json.keyRange(node) : [json.start(node), json.end(node)];
        this.#write(number, begin, stop, raw);
        return;
      }
      over = true;
      this.#field = null;
      this.#rows.redraw();
      this.element.focus();
    };
    field.addEventListener('keydown', event => {
      event.stopPropagation();
      if (event.key === 'Enter' || (event.key === 's' && command(event))) {
        event.preventDefault();
        end(true);
      } else if (event.key === 'Escape') {
        event.preventDefault();
        end(false);
      }
    });
    field.addEventListener('blur', () => {
      if (field.hasAttribute('data-bad')) {
        end(false);
      } else {
        end(true);
      }
      if (!over) {
        end(false);
      }
    });
  }

  #write(number: number, begin: number, stop: number, raw: string): void {
    const page = this.#pages[number];
    const text = (page.json as Json).text;
    const next = text.slice(0, begin) + raw + text.slice(stop);
    if (page.page < 0) {
      this.edit?.(next);
      this.element.focus();
      return;
    }
    const outer = this.#pages[page.page].json as Json;
    this.#write(page.page, outer.start(page.node), outer.end(page.node),
                JSON.stringify(close(page.opened as Opened, next)));
  }

  #remove(index: number): void {
    const [page, node, number] = this.#split(this.#list[index]);
    const json = page.json;
    if (!json || json.parent(node) < 0) {
      return;
    }
    const up = json.parent(node);
    const last = json.index(node) === json.count(up) - 1;
    let begin = json.from(node);
    let stop = json.end(node);
    if (!last) {
      stop = json.from(json.next(node));
    } else if (json.index(node)) {
      while (json.text[begin] !== ',') {
        --begin;
      }
    }
    this.#write(number, begin, stop, '');
  }

  #add(index: number, same: boolean): void {
    const [page, node, number] = this.#split(this.#list[index]);
    const json = page.json;
    if (!json) {
      return;
    }
    const inside = !same && json.holds(node);
    const up = inside ? node : json.parent(node);
    if (up < 0) {
      return;
    }
    const object = json.kind(up) === Kind.OBJECT;
    let name = same ? json.key(node) + ' copy' : 'name';
    const names = new Set<string>();
    for (let at = up + 1; at < json.next(up); at = json.next(at)) {
      names.add(json.key(at));
    }
    for (let many = 2; names.has(name); ++many) {
      name = `${same ? json.key(node) + ' copy' : 'name'} ${many}`;
    }
    const raw = (object ? JSON.stringify(name) + ':' : '') + (same ? json.raw(node) : '""');
    if (inside) {
      const label = json.labels.get(node);
      const begin = json.start(node) + (label ? label.length + 6 : 1);
      this.#write(number, begin, begin, raw + (json.count(node) ? ',' : ''));
      this.#open.add(this.#list[index]);
    } else {
      this.#write(number, json.end(node), json.end(node), ',' + raw);
    }
  }

  whole(index: number = this.#chosen): string {
    const [page, node, number] = this.#split(this.#list[index]);
    if (!page.json) {
      const outer = this.#pages[page.page].json as Json;
      return number ? outer.string(page.node) : '';
    }
    return page.json.kind(node) === Kind.STRING ? page.json.string(node) : page.json.pretty(node);
  }

  #path(index: number): string {
    const [page, node] = this.#split(this.#list[index]);
    const own = page.json?.path(node) ?? '';
    if (page.page < 0) {
      return own;
    }
    const outer = this.#pages[page.page].json as Json;
    return [outer.path(page.node), own].filter(Boolean).join(own.startsWith('[') ? '' : '.');
  }

  #menu(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    if (index < 0) {
      return;
    }
    const [page, node] = this.#split(this.#list[index]);
    const json = page.json;
    const root = this.element.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null};
    const marked = root.getSelection?.()?.toString() ?? '';
    this.choose(index);
    menu(event, list => {
      Said.items(list, event);
      const clip = list.clipboardSection();
      if (marked) {
        clip.appendItem('Copy selection', () => copy(marked), {jslogContext: 'copy'});
      }
      clip.appendItem('Copy value', () => copy(this.whole(index)), {jslogContext: 'copy'});
      if (json) {
        if (json.holds(node)) {
          clip.appendItem('Copy on one line', () => copy(json.compact(node)), {jslogContext: 'copy'});
        }
        if (json.hasKey(node)) {
          clip.appendItem('Copy name', () => copy(json.key(node)), {jslogContext: 'copy'});
        }
        clip.appendItem('Copy path', () => copy(this.#path(index)), {jslogContext: 'copy'});
      }
      Reads.items(list, event);
      if (!json || !this.edit) {
        return;
      }
      const change = list.editSection();
      if (!json.holds(node)) {
        change.appendItem('Edit value', () => this.#type(index, false), {jslogContext: 'edit'});
      }
      if (json.hasKey(node)) {
        change.appendItem('Rename', () => this.#type(index, true), {jslogContext: 'edit'});
      }
      if (json.holds(node)) {
        change.appendItem('Add inside', () => this.#add(index, false), {jslogContext: 'edit'});
      }
      if (json.parent(node) >= 0) {
        change.appendItem('Duplicate', () => this.#add(index, true), {jslogContext: 'edit'});
        change.appendItem('Delete', () => this.#remove(index), {jslogContext: 'edit'});
      }
    });
  }

  #copy(event: ClipboardEvent): void {
    const root = this.element.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null};
    const selection = root.getSelection?.();
    if (selection && !selection.isCollapsed) {
      return;
    }
    event.preventDefault();
    event.stopPropagation();
    event.clipboardData?.setData('text/plain', this.whole());
  }

  #key(event: KeyboardEvent): void {
    if (this.#field && event.composedPath()[0] === this.#field) {
      return;
    }
    const id = this.#list[this.#chosen];
    const isOpen = this.#open.has(id);
    const move = (to: number): void => {
      this.choose(to);
      this.#rows.reveal(this.#chosen);
    };
    switch (event.key) {
      case 'ArrowDown':
        move(this.#chosen + 1);
        break;
      case 'ArrowUp':
        move(this.#chosen - 1);
        break;
      case 'PageDown':
        move(this.#chosen + this.#rows.page());
        break;
      case 'PageUp':
        move(this.#chosen - this.#rows.page());
        break;
      case 'Home':
        move(0);
        break;
      case 'End':
        move(this.#list.length - 1);
        break;
      case 'ArrowRight': {
        const [page, node] = this.#split(id);
        if (isOpen) {
          move(this.#chosen + 1);
        } else if (this.#opens(page, node)) {
          this.#toggle(this.#chosen);
        }
        break;
      }
      case 'ArrowLeft': {
        if (isOpen) {
          this.#toggle(this.#chosen);
          break;
        }
        const [page, node] = this.#split(id);
        const up = page.json?.parent(node) ?? -1;
        const number = this.#pages.indexOf(page);
        move(this.#list.indexOf(up >= 0 && (up > 0 || number === 0) ? number * SPAN + up :
                                                                       Math.max(0, page.page) * SPAN +
                                     Math.max(0, page.node)));
        break;
      }
      case 'Enter':
      case 'F2':
        if (!this.edit) {
          return;
        }
        this.#type(this.#chosen, event.key === 'F2');
        break;
      case 'Delete':
      case 'Backspace':
        if (!this.edit) {
          return;
        }
        this.#remove(this.#chosen);
        break;
      default:
        return;
    }
    event.preventDefault();
    event.stopPropagation();
  }
}

function say(raw: string): string {
  const date = /^new Date\("([^"]+)"\)/.exec(raw);
  if (date) {
    return date[1];
  }
  const part = /^kept\[\d+\] \/\* (.*) \*\/$/.exec(raw);
  if (part) {
    return part[1];
  }
  const pattern = /^new RegExp\((".*"), "(\w*)"\)$/.exec(raw);
  return pattern ? `/${plain(pattern[1])}/${pattern[2]}` : raw;
}
