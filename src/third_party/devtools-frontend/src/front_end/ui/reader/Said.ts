import type * as UI from '../legacy/legacy.js';

import {glyph, make} from './Kit.js';

export interface Said {
  text: string;
  sure: boolean|null;
  tip: string;
  items?: (list: UI.ContextMenu.ContextMenu, write: (done: (text: string) => void) => void) => void;
}

export type Told = string|Said;

const held = new WeakMap<Element, Said>();
let open = false;

export function textOf(told: Told|null|undefined): string {
  return typeof told === 'string' ? told : told?.text ?? '';
}

export function pick(own: string|null|undefined, said: Told|null|undefined): Told {
  return own ? own : textOf(said) ? said as Told : '';
}

export function hold<T extends Element>(element: T, told: Told): T {
  if (typeof told !== 'string') {
    held.set(element, told);
  }
  return element;
}

export function heldBy(event: Event): Said|null {
  for (const one of event.composedPath()) {
    const said = one instanceof Element ? held.get(one) : null;
    if (said) {
      return said;
    }
  }
  return null;
}

function textIn(place: HTMLElement): HTMLElement {
  const text = place.matches('.r-said') ? place.previousElementSibling : place.matches('.r-hint') ? place.firstElementChild : null;
  return text instanceof HTMLElement ? text : place;
}

export function items(list: UI.ContextMenu.ContextMenu, event: Event): void {
  const said = heldBy(event);
  const place = event.composedPath().filter(one => one instanceof HTMLElement && held.get(one) === said).at(-1) as HTMLElement;
  said?.items?.(list, done => write(textIn(place), said.text, done));
}

export function sign(told: Told): HTMLElement|null {
  if (typeof told === 'string' || !told.text || told.sure === null) {
    return null;
  }
  const mark = make('span', 'r-said', glyph(told.sure ? 'r-sparkles' : 'r-unsure'));
  mark.title = told.tip;
  mark.setAttribute('role', 'img');
  mark.setAttribute('aria-label', told.tip);
  return hold(mark, told);
}

export function writing(): boolean {
  return open;
}

export function write(element: HTMLElement, text: string, done: (text: string) => void): void {
  const before = [...element.childNodes];
  const input = make('input', 'r-write');
  input.type = 'text';
  input.value = text;
  input.spellcheck = false;
  input.style.width = `${Math.max(120, Math.ceil(element.getBoundingClientRect().width) + 24)}px`;
  let over = false;
  const end = (keep: boolean): void => {
    if (over) {
      return;
    }
    over = true;
    open = false;
    element.replaceChildren(...before);
    if (keep && input.value.trim() !== text) {
      done(input.value.trim());
    }
  };
  for (const kind of ['mousedown', 'click', 'dblclick', 'contextmenu', 'keyup', 'keypress']) {
    input.addEventListener(kind, event => event.stopPropagation());
  }
  input.addEventListener('keydown', event => {
    event.stopPropagation();
    if (event.isComposing || event.key !== 'Enter' && event.key !== 'Escape') {
      return;
    }
    event.preventDefault();
    end(event.key === 'Enter');
  });
  input.addEventListener('blur', () => end(true));
  open = true;
  element.replaceChildren(input);
  input.focus();
  input.select();
}

const ICONS: Record<string, string> = {
  sparkles: 'M14 6a9.3 9.3 0 0 0 1.516 -.546c.911 -.438 1.494 -1.015 1.937 -1.932c.207 -.428 .382 -.928 .547 -1.522c.165 .595 .34 1.095 .547 1.521c.443 .918 1.026 1.495 1.937 1.933c.426 .205 .925 .38 1.516 .546a9.3 9.3 0 0 0 -1.516 .547c-.911 .438 -1.494 1.015 -1.937 1.932a9 9 0 0 0 -.547 1.521c-.165 -.594 -.34 -1.095 -.547 -1.521c-.443 -.918 -1.026 -1.494 -1.937 -1.932a9 9 0 0 0 -1.516 -.547 M3 14a21 21 0 0 0 1.652 -.532c2.542 -.953 3.853 -2.238 4.816 -4.806a20 20 0 0 0 .532 -1.662a20 20 0 0 0 .532 1.662c.963 2.567 2.275 3.853 4.816 4.806q .75 .28 1.652 .532a21 21 0 0 0 -1.652 .532c-2.542 .953 -3.854 2.238 -4.816 4.806a20 20 0 0 0 -.532 1.662a20 20 0 0 0 -.532 -1.662c-.963 -2.568 -2.275 -3.853 -4.816 -4.806a21 21 0 0 0 -1.652 -.532',
  unsure: 'M8 8a3.5 3 0 0 1 3.5 -3h1a3.5 3 0 0 1 3.5 3a3 3 0 0 1 -2 3a3 4 0 0 0 -2 4 M12 19l0 .01',
};

for (const [name, path] of Object.entries(ICONS)) {
  const svg =
      `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="black" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="${
          path}"/></svg>`;
  document.documentElement.style.setProperty(`--image-file-r-${name}`,
                                             `url("data:image/svg+xml,${encodeURIComponent(svg)}")`);
}
