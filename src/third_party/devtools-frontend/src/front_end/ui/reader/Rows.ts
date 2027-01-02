import * as UI from '../legacy/legacy.js';

import {make} from './Kit.js';

const TALLEST = 30_000_000;

export class Rows {
  readonly element: HTMLElement;
  readonly #high: number;
  readonly #draw: (index: number, row: HTMLElement) => void;
  readonly #room: HTMLElement = make('div', 'r-room');
  readonly #seen: Map<number, HTMLElement> = new Map();
  #count = 0;
  #frame = 0;
  #isFree = false;

  constructor(high: number, draw: (index: number, row: HTMLElement) => void) {
    this.#high = high;
    this.#draw = draw;
    this.element = make('div', 'r-rows', this.#room);
    this.element.tabIndex = 0;
    this.element.addEventListener('scroll', () => this.#later());
    new ResizeObserver(() => this.#later()).observe(this.element);
    this.element.addEventListener('copy', event => this.#copy(event));
  }

  get count(): number {
    return this.#count;
  }

  fill(count: number, free = false): void {
    this.#count = count;
    this.#isFree = free;
    this.element.classList.toggle('r-free', free);
    this.#room.style.height = free ? '' : `${Math.min(TALLEST, count * this.#high)}px`;
    for (const row of this.#seen.values()) {
      row.remove();
    }
    this.#seen.clear();
    this.#show();
  }

  shift(from: number, many: number): void {
    if (!many || !UI.Motion.ready()) {
      return;
    }
    const size = Math.min(Math.abs(many) * this.#high, this.element.clientHeight) * Math.sign(many);
    for (const [index, row] of this.#seen) {
      if (index > from + Math.max(0, many)) {
        UI.Motion.play(row, [{transform: `translateY(${- size}px)`}, {transform: 'none'}], 240);
      } else if (index > from) {
        UI.Motion.play(row, [{opacity: 0}, {opacity: 0, offset: 0.25}, {opacity: 1}], 240);
      }
    }
  }

  redraw(): void {
    for (const [index, row] of this.#seen) {
      row.className = 'r-row';
      row.removeAttribute('style');
      this.#place(row, index);
      this.#draw(index, row);
    }
  }

  row(index: number): HTMLElement|undefined {
    return this.#seen.get(index);
  }

  indexOf(event: Event): number {
    for (const one of event.composedPath()) {
      if (one instanceof HTMLElement && one.parentElement === this.#room) {
        return Number(one.dataset.at);
      }
    }
    return -1;
  }

  reveal(index: number, middle = false): void {
    const box = this.element;
    if (this.#isFree) {
      const row = this.#seen.get(index);
      if (row && (row.offsetTop < box.scrollTop || row.offsetTop + row.offsetHeight > box.scrollTop + box.clientHeight)) {
        row.scrollIntoView({block: middle ? 'center' : 'nearest'});
      }
      return;
    }
    const top = index * this.#high;
    const room = box.clientHeight - parseFloat(getComputedStyle(box).paddingBottom || '0');
    const at = this.#offset();
    if (middle && (top < at || top + this.#high > at + room)) {
      this.#scroll(top - room / 2);
    } else if (top < at) {
      this.#scroll(top);
    } else if (top + this.#high > at + room) {
      this.#scroll(top + this.#high - room);
    }
    this.#show();
  }

  page(): number {
    return Math.max(1, Math.floor(this.element.clientHeight / this.#high) - 1);
  }

  #ratio(): number {
    const full = this.#count * this.#high - this.element.clientHeight;
    return full + this.element.clientHeight <= TALLEST ? 1 : full / (TALLEST - this.element.clientHeight);
  }

  #offset(): number {
    return this.element.scrollTop * this.#ratio();
  }

  #scroll(to: number): void {
    this.element.scrollTop = Math.max(0, to) / this.#ratio();
  }

  #place(row: HTMLElement, index: number): void {
    row.dataset.at = String(index);
    if (this.#isFree) {
      return;
    }
    row.style.height = `${this.#high}px`;
    row.style.top = `${index * this.#high - this.#offset() + this.element.scrollTop}px`;
  }

  #later(): void {
    this.#frame ||= requestAnimationFrame(() => this.#show());
  }

  #selection(): Selection|null {
    const root = this.element.getRootNode();
    return root instanceof ShadowRoot && 'getSelection' in root ?
        (root.getSelection as () => Selection | null).call(root) :
        document.getSelection();
  }

  #copy(event: ClipboardEvent): void {
    const selection = this.#selection();
    if (!selection || selection.isCollapsed || !selection.rangeCount) {
      return;
    }
    const range = selection.getRangeAt(0);
    const rows = [...this.#seen].filter(([, row]) => range.intersectsNode(row)).sort((a, b) => a[0] - b[0]);
    if (!rows.length) {
      return;
    }
    const table = this.element.classList.contains('k-rows');
    const lines = rows.map(([, row]) => {
      const part = range.cloneRange();
      if (!row.contains(range.startContainer)) {
        part.setStart(row, 0);
      }
      if (!row.contains(range.endContainer)) {
        part.setEnd(row, row.childNodes.length);
      }
      const pieces = part.cloneContents();
      for (const colon of pieces.querySelectorAll('.r-colon')) {
        colon.append(' ');
      }
      const deep = row.contains(range.startContainer) ? 0 : Math.round((parseFloat(row.style.paddingLeft || '8') - 8) / 14);
      const text = table ? [...pieces.childNodes].map(one => one.textContent?.trim()).join('\t') : pieces.textContent ?? '';
      return '  '.repeat(Math.max(0, deep)) + text;
    });
    event.preventDefault();
    event.stopPropagation();
    event.clipboardData?.setData('text/plain', lines.join('\n'));
  }

  #held(): [number, number]|null {
    const selection = this.#selection();
    if (!selection || selection.isCollapsed || !selection.anchorNode || !selection.focusNode) {
      return null;
    }
    const ends = [selection.anchorNode, selection.focusNode].map(node => {
      let at: Node|null = node;
      while (at && at.parentNode !== this.#room) {
        at = at.parentNode;
      }
      return at instanceof HTMLElement ? Number(at.dataset.at) : -1;
    });
    return ends[0] < 0 || ends[1] < 0 ? null : [Math.min(...ends), Math.max(...ends)];
  }

  #show(): void {
    cancelAnimationFrame(this.#frame);
    this.#frame = 0;
    const offset = this.#offset();
    const first = this.#isFree ? 0 : Math.max(0, Math.floor(offset / this.#high) - 8);
    const last = this.#isFree ? this.#count :
                                Math.min(this.#count, Math.ceil((offset + this.element.clientHeight) / this.#high) + 8);
    const held = this.#held();
    const keep = (index: number): boolean => (index >= first && index < last) ||
        Boolean(held && index >= held[0] && index <= held[1] && held[1] - held[0] < 5000);
    for (const [index, row] of this.#seen) {
      if (!keep(index)) {
        row.remove();
        this.#seen.delete(index);
      }
    }
    const scaled = !this.#isFree && this.#ratio() !== 1;
    for (let index = first; index < last; ++index) {
      const have = this.#seen.get(index);
      if (have) {
        if (scaled) {
          this.#place(have, index);
        }
        continue;
      }
      const row = make('div', 'r-row');
      this.#place(row, index);
      this.#draw(index, row);
      this.#seen.set(index, row);
      let after: HTMLElement|null = null;
      for (let next = index + 1; next < last && !after; ++next) {
        after = this.#seen.get(next) ?? null;
      }
      this.#room.insertBefore(row, after);
    }
  }
}
