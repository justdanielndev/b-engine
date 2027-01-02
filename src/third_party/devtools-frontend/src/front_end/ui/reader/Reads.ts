import type * as UI from '../legacy/legacy.js';

import {read, type Read, sure} from './Decode.js';
import {copy, make, menu, put} from './Kit.js';
import readsStyles from './reads.css.js';

export interface Sign {
  text: string;
  name?: string;
  header?: boolean;
  show?: (() => void)|null;
  shown?: () => boolean;
  changed?: () => void;
}

const REST = 250;
const LEAVE = 180;
const signs = new WeakMap<Element, Sign>();
const blocks = new WeakMap<Element, HTMLElement>();
const handled = new WeakSet<Event>();

export function sign(element: Element, one: Sign): boolean {
  if (!sure(one.text, one.name, one.header)) {
    return false;
  }
  signs.set(element, one);
  element.classList.add('r-reads');
  return true;
}

function signed(event: Event): Element|null {
  return event.composedPath().find((one): one is Element => one instanceof Element && signs.has(one)) ?? null;
}

function opened(one: Sign): Read|null {
  return read(one.text, one.name, one.header);
}

export function rows(from: Read): HTMLElement[] {
  return from.rows.map(row => {
    const name = make('span', 'name', row.name);
    name.style.setProperty('--r-deep', String(row.deep ?? 0));
    const line = make('div', row.name ? 'line' : 'line whole', row.name && name,
                      make('div', 'value', row.value, row.value && row.note && ' ', row.note && make('span', ['note', row.bad && 'bad', !row.value && 'alone'].filter(Boolean).join(' '), row.note)));
    return line;
  });
}

function shaded(name: string, ...inside: HTMLElement[]): HTMLElement {
  const host = make('div', name);
  const root = host.attachShadow({mode: 'open'});
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(readsStyles);
  root.adoptedStyleSheets = [sheet];
  root.append(...inside);
  return host;
}

export function headline(from: Read): string {
  return [from.kind, from.aside && from.aside[0].toLowerCase() + from.aside.slice(1)].filter(Boolean).join(', ');
}

function toggle(element: Element, one: Sign): void {
  const have = blocks.get(element);
  blocks.delete(element);
  have?.remove();
  const now = have ? null : opened(one);
  if (now) {
    const raw = make('button', 'raw', 'Raw');
    raw.addEventListener('click', event => {
      event.stopPropagation();
      toggle(element, one);
    });
    const block = shaded('r-opened', make('div', 'block', make('div', 'head', headline(now), raw), ...rows(now)));
    blocks.set(element, block);
    element.append(block);
  }
  one.changed?.();
}

export function items(list: UI.ContextMenu.ContextMenu, event: Event): void {
  const element = signed(event);
  const one = element && signs.get(element);
  const now = one && opened(one);
  if (!element || !one || !now) {
    return;
  }
  card.hide();
  const section = list.debugSection();
  if (one.show !== null) {
    const shown = one.shown?.() ?? blocks.has(element);
    section.appendItem(shown ? 'Show raw' : 'Show decoded', () => one.show ? one.show() : toggle(element, one),
                       {jslogContext: 'decode'});
  }
  section.appendItem('Copy decoded', () => copy(now.text), {jslogContext: 'copy'});
}

class Card {
  #host: HTMLElement|null = null;
  readonly #box = make('div', 'card');
  #element: Element|null = null;
  #next: Element|null = null;
  #timer = 0;
  #leaving = 0;
  #point = {x: 0, y: 0};

  over(element: Element|null, event: PointerEvent): void {
    this.#point = {x: event.clientX, y: event.clientY};
    window.clearTimeout(this.#leaving);
    if (element && element === this.#element) {
      window.clearTimeout(this.#timer);
      this.#next = null;
      return;
    }
    if (element !== this.#next) {
      this.#next = element;
      this.#wait();
    }
    if (this.#element) {
      this.#leave();
    }
  }

  move(event: PointerEvent): void {
    if (this.#next && Math.hypot(event.clientX - this.#point.x, event.clientY - this.#point.y) > 3) {
      this.#point = {x: event.clientX, y: event.clientY};
      this.#wait();
    }
  }

  #wait(): void {
    window.clearTimeout(this.#timer);
    if (this.#next) {
      this.#timer = window.setTimeout(() => this.#show(), REST);
    }
  }

  #leave(): void {
    window.clearTimeout(this.#leaving);
    this.#leaving = window.setTimeout(() => this.hide(), LEAVE);
  }

  hide(): void {
    window.clearTimeout(this.#timer);
    window.clearTimeout(this.#leaving);
    this.#next = null;
    this.#element = null;
    if (this.#host?.matches(':popover-open')) {
      this.#host.hidePopover();
    }
  }

  #make(): HTMLElement {
    const host = shaded('r-card', this.#box);
    host.popover = 'manual';
    host.addEventListener('pointerenter', () => window.clearTimeout(this.#leaving));
    host.addEventListener('pointerleave', event => {
      if (!event.buttons) {
        this.#leave();
      }
    });
    host.addEventListener('contextmenu', event => {
      const now = this.#element && signs.get(this.#element);
      const marked = (host.shadowRoot as ShadowRoot & {getSelection?: () => Selection | null}).getSelection?.()?.toString();
      const from = now && opened(now);
      if (!now || !from) {
        return;
      }
      this.hide();
      menu(event, list => {
        const clip = list.clipboardSection();
        marked && clip.appendItem('Copy selection', () => copy(marked), {jslogContext: 'copy'});
        clip.appendItem('Copy value', () => copy(now.text), {jslogContext: 'copy'});
        clip.appendItem('Copy decoded', () => copy(from.text), {jslogContext: 'copy'});
      });
    });
    document.body.append(host);
    const away = (event: Event): void => {
      if (this.#element && !event.composedPath().includes(host)) {
        this.hide();
      }
    };
    window.addEventListener('wheel', away, {capture: true, passive: true});
    window.addEventListener('pointerdown', away, {capture: true});
    window.addEventListener('blur', () => this.hide());
    window.addEventListener('resize', () => this.hide());
    window.addEventListener('keydown', event => {
      if (event.key === 'Escape' && this.#element) {
        event.preventDefault();
        event.stopPropagation();
        this.hide();
      }
    }, {capture: true});
    return host;
  }

  #show(): void {
    const element = this.#next;
    const one = element && signs.get(element);
    const now = one && element.isConnected ? opened(one) : null;
    this.#next = null;
    if (!element || !now) {
      return;
    }
    this.#host ??= this.#make();
    const host = this.#host;
    if (host.matches(':popover-open')) {
      host.hidePopover();
    }
    this.#element = element;
    put(this.#box, make('div', 'top', make('b', '', now.kind), make('span', '', now.aside)),
        make('div', 'lines', ...rows(now)));
    host.showPopover();
    const all = [...element.getClientRects()].filter(box => box.width && box.height);
    const box = element.getBoundingClientRect();
    const line = all.find(part => this.#point.y >= part.top && this.#point.y <= part.bottom) ?? box;
    const [wide, high] = [this.#box.offsetWidth, this.#box.offsetHeight];
    const below = window.innerHeight - line.bottom - 12;
    const up = below < high && line.top > below;
    const left = Math.max(8, Math.min(Math.max(line.left - 13, this.#point.x - wide + 40), window.innerWidth - wide - 8));
    const top = up ? Math.max(8, line.top - high - 4) : Math.min(line.bottom + 4, Math.max(8, window.innerHeight - high - 8));
    host.style.left = `${Math.round(left)}px`;
    host.style.top = `${Math.round(top)}px`;
    host.toggleAttribute('data-up', up);
  }
}

const card = new Card();

export function hide(): void {
  card.hide();
}

export function watch(root: HTMLElement): void {
  root.addEventListener('pointerover', event => {
    if (handled.has(event)) {
      return;
    }
    handled.add(event);
    card.over(event.buttons ? null : signed(event), event);
  });
  root.addEventListener('pointermove', event => card.move(event));
  root.addEventListener('pointerleave', event => card.over(null, event));
}
