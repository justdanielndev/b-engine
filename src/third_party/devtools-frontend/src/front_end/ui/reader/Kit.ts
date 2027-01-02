import * as Host from '../../core/host/host.js';
import * as UI from '../legacy/legacy.js';

export type Kid = Node|string|null|undefined|false;

export function make<K extends keyof HTMLElementTagNameMap>(tag: K, name = '', ...kids: Kid[]): HTMLElementTagNameMap[K] {
  const element = document.createElement(tag);
  if (name) {
    element.className = name;
  }
  put(element, ...kids);
  return element;
}

export function put(element: Element, ...kids: Kid[]): void {
  element.replaceChildren(...kids.filter(kid => kid !== null && kid !== undefined && kid !== false));
}

export function glyph(name: string, kind = ''): HTMLElement {
  const element = make('i', 'r-glyph ' + kind);
  element.style.setProperty('--r-glyph', `var(--image-file-${name})`);
  return element;
}

export function press(title: string, icon: string, go: (event: MouseEvent) => void): HTMLButtonElement {
  const button = make('button', 'r-press', glyph(icon));
  button.title = title;
  button.setAttribute('aria-label', title);
  button.addEventListener('click', go);
  return button;
}

export function act(name: string, go: (event: MouseEvent) => void, kind = ''): HTMLButtonElement {
  const button = make('button', 'r-act ' + kind, name);
  button.addEventListener('click', go);
  return button;
}

export function check(name: string, on: boolean, go: (on: boolean) => void): HTMLButtonElement {
  const button = make('button', 'r-check', make('span', 'r-box', glyph('r-checkmark')), name);
  button.setAttribute('role', 'checkbox');
  button.setAttribute('aria-checked', String(on));
  button.addEventListener('click', () => {
    const next = button.getAttribute('aria-checked') !== 'true';
    button.setAttribute('aria-checked', String(next));
    go(next);
  });
  return button;
}

export function seek(hint: string, go: (text: string) => void): HTMLInputElement {
  const input = make('input', 'r-seek');
  input.type = 'text';
  input.placeholder = hint;
  input.spellcheck = false;
  input.setAttribute('aria-label', hint);
  input.addEventListener('input', () => go(input.value));
  return input;
}

export function choose(options: ReadonlyArray<[string, string]>, now: string, go: (id: string) => void): HTMLElement {
  const row = make('div', 'r-choose');
  row.setAttribute('role', 'tablist');
  for (const [id, name] of options) {
    const button = make('button', '', name);
    button.setAttribute('role', 'tab');
    button.setAttribute('aria-selected', String(id === now));
    button.addEventListener('click', () => {
      const glide = UI.Motion.glide(row, row.querySelector<HTMLElement>('[aria-selected="true"]'), button);
      for (const one of row.children) {
        one.setAttribute('aria-selected', String(one === button));
      }
      glide?.();
      go(id);
    });
    row.append(button);
  }
  return row;
}

export function menu(event: MouseEvent, fill: (menu: UI.ContextMenu.ContextMenu) => void): void {
  event.preventDefault();
  event.stopPropagation();
  const target = event.currentTarget;
  const box = target instanceof HTMLElement && event.type === 'click' ? target.getBoundingClientRect() : null;
  const menu = new UI.ContextMenu.ContextMenu(event, box ? {useSoftMenu: true, x: box.left, y: box.bottom + 4} :
                                                           {useSoftMenu: true});
  fill(menu);
  void menu.show();
}

export function copy(text: string): void {
  Host.InspectorFrontendHost.InspectorFrontendHostInstance.copyText(text);
}

export function save(name: string, text: string, binary = false): void {
  const bytes = binary ? Uint8Array.from(atob(text), one => one.charCodeAt(0)) : text;
  const url = URL.createObjectURL(new Blob([bytes]));
  const link = make('a');
  link.href = url;
  link.download = name;
  link.click();
  window.setTimeout(() => URL.revokeObjectURL(url), 10000);
}

export function bytes(size: number): string {
  if (size < 1000) {
    return `${Math.round(size)} B`;
  }
  const units = ['kB', 'MB', 'GB', 'TB'];
  let unit = -1;
  while (size >= 999.5 && unit < 3) {
    size /= 1000;
    ++unit;
  }
  return `${size < 9.95 ? size.toFixed(1) : Math.round(size)} ${units[unit]}`;
}

export function count(value: number): string {
  return value.toLocaleString('en-US');
}

export function lasting(ms: number): string {
  if (ms < 1) {
    return `${ms.toFixed(1)} ms`;
  }
  return ms < 1000 ? `${Math.round(ms)} ms` : ms < 60000 ? `${(ms / 1000).toFixed(ms < 10000 ? 2 : 1)} s` : far(ms);
}

export function far(ms: number): string {
  const steps: Array<[number, string]> =
      [[31557600000, 'year'], [2629800000, 'month'], [86400000, 'day'], [3600000, 'hour'], [60000, 'minute']];
  for (const [size, name] of steps) {
    const many = Math.round(ms / size);
    if (ms >= size) {
      return `${many} ${name}${many === 1 ? '' : 's'}`;
    }
  }
  const many = Math.max(0, Math.round(ms / 1000));
  return `${many} second${many === 1 ? '' : 's'}`;
}

export function from(ms: number, now: number = Date.now()): string {
  return ms > now ? `in ${far(ms - now)}` : `${far(now - ms)} ago`;
}

export function when(ms: number): string {
  const date = new Date(ms);
  return isNaN(ms) ? 'no time' :
                     date.toLocaleString('en-GB', {
                       day: 'numeric',
                       month: 'short',
                       year: 'numeric',
                       hour: '2-digit',
                       minute: '2-digit',
                       second: '2-digit',
                     });
}

export function around(ms: number): string {
  const date = new Date(ms);
  return `${from(ms)}, ${date.toLocaleString('en-GB', {day: 'numeric', month: 'short', year: 'numeric', hour: '2-digit', minute: '2-digit'})}`;
}

export function moment(text: string): number|null {
  if (/^1[2-9]\d{8}$|^2[01]\d{8}$/.test(text)) {
    return Number(text) * 1000;
  }
  return /^1[2-9]\d{11}$|^2[01]\d{11}$/.test(text) ? Number(text) : null;
}

export function mark(text: string, query: string): Array<Node|string> {
  if (!query) {
    return [text];
  }
  const low = text.toLowerCase();
  const need = query.toLowerCase();
  const out: Array<Node|string> = [];
  let done = 0;
  for (let at = low.indexOf(need); at >= 0 && out.length < 400; at = low.indexOf(need, done)) {
    out.push(text.slice(done, at), make('mark', '', text.slice(at, at + need.length)));
    done = at + need.length;
  }
  out.push(text.slice(done));
  return out;
}

export function grip(tall: () => boolean, size: () => number, go: (size: number) => void): HTMLElement {
  const element = make('div', 'r-grip');
  element.addEventListener('pointerdown', event => {
    event.preventDefault();
    element.setPointerCapture(event.pointerId);
    const begun = size();
    const [x, y] = [event.clientX, event.clientY];
    const move = (next: PointerEvent): void => go(begun + (tall() ? y - next.clientY : x - next.clientX));
    element.addEventListener('pointermove', move);
    element.addEventListener('lostpointercapture', () => element.removeEventListener('pointermove', move),
                             {once: true});
  });
  return element;
}

export function command(event: KeyboardEvent|MouseEvent): boolean {
  return Host.Platform.isMac() ? event.metaKey && !event.ctrlKey : event.ctrlKey && !event.metaKey;
}

export function typing(event: Event): boolean {
  const target = event.composedPath()[0];
  return target instanceof HTMLElement && (target.isContentEditable || target.matches('input, textarea, select'));
}

const MORE: Record<string, string> = {
  'checkmark': 'M5 12l5 5l10 -10',
  'triangle-right': 'M9 6l6 6l-6 6',
  'triangle-down': 'M6 9l6 6l6 -6',
  'sort-up': 'M6 15l6 -6l6 6',
  'sort-down': 'M6 9l6 6l6 -6',
  'compare': 'M4 5h6v14h-6z M14 5h6v14h-6z',
  'send': 'M10 14l11 -11 M21 3l-6.5 18a.55 .55 0 0 1 -1 0l-3.5 -7l-7 -3.5a.55 .55 0 0 1 0 -1l18 -6.5',
  'wrap': 'M4 6l16 0 M4 18l5 0 M4 12h13a3 3 0 0 1 0 6h-4l2 -2m0 4l-2 -2',
  'open-all': 'M7 15l5 5l5 -5 M7 9l5 -5l5 5',
  'close-all': 'M7 20l5 -5l5 5 M7 4l5 5l5 -5',
  'sent': 'M17 7l-10 10 M8 7l9 0l0 9',
  'got': 'M7 7l10 10 M17 8l0 9l-9 0',
  'back': 'M15 6l-6 6l6 6',
  'reach': 'M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0 M10 16.5l2 -3l2 3m-2 -3v-2l3 -1m-6 0l3 1 M12 7.5h.01',
  'twin': 'M7 9.667a2.667 2.667 0 0 1 2.667 -2.667h8.666a2.667 2.667 0 0 1 2.667 2.667v8.666a2.667 2.667 0 0 1 -2.667 2.667h-8.666a2.667 2.667 0 0 1 -2.667 -2.667z M4.012 16.737a2 2 0 0 1 -1.012 -1.737v-10c0 -1.1 .9 -2 2 -2h10c.75 0 1.158 .385 1.5 1 M11 14h6 M14 11v6',
};

for (const [name, path] of Object.entries(MORE)) {
  const svg =
      `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="black" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="${
          path}"/></svg>`;
  document.documentElement.style.setProperty(`--image-file-r-${name}`,
                                             `url("data:image/svg+xml,${encodeURIComponent(svg)}")`);
}
