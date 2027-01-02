const TRAVEL = 'cubic-bezier(0.19, 1, 0.22, 1)';
const OUT = 'cubic-bezier(0.22, 1, 0.36, 1)';
const AHEAD = 600;
const AT_ONCE = 60;

interface Span {
  top: number;
  right: number;
  bottom: number;
  left: number;
}

interface Glide {
  from: Span;
  to: Span;
  ground: HTMLElement;
  parts: Animation[];
}

const calm = window.matchMedia('(prefers-reduced-motion: reduce)');
const glides = new WeakMap<HTMLElement, Glide>();
const running = new WeakMap<Element, Animation>();
let touched = -Infinity;
let looking = false;
let carried = -Infinity;

for (const kind of ['mousedown', 'click', 'keydown']) {
  window.addEventListener(kind, () => {
    touched = performance.now();
  }, true);
}

export function ready(ahead: number = AHEAD): boolean {
  return !calm.matches && performance.now() - touched < ahead;
}

export function still(element: Element): boolean {
  const one = running.get(element);
  running.delete(element);
  one?.cancel();
  return Boolean(one);
}

export function play(element: Element, frames: Keyframe[], duration: number, easing: string = OUT): Animation {
  still(element);
  const one = element.animate(frames, {duration, easing});
  running.set(element, one);
  one.onfinish = () => {
    if (running.get(element) === one) {
      running.delete(element);
    }
  };
  return one;
}

const clip = (span: Span): string =>
    `inset(${span.top}px ${span.right}px ${span.bottom}px ${span.left}px round 9px)`;

function span(row: HTMLElement, one: HTMLElement): Span {
  const [outer, inner] = [row.getBoundingClientRect(), one.getBoundingClientRect()];
  return {
    top: inner.top - outer.top,
    right: outer.right - inner.right,
    bottom: outer.bottom - inner.bottom,
    left: inner.left - outer.left,
  };
}

function reached(glide: Glide): Span {
  const part = glide.parts[0]?.effect?.getComputedTiming().progress ?? 1;
  const at = (side: keyof Span): number => glide.from[side] + (glide.to[side] - glide.from[side]) * part;
  return {top: at('top'), right: at('right'), bottom: at('bottom'), left: at('left')};
}

const nameOf = (tab: HTMLElement): HTMLElement|null => tab.querySelector('.tabbed-pane-header-tab-title');

function rest(row: HTMLElement): void {
  const glide = glides.get(row);
  glides.delete(row);
  glide?.ground.remove();
  glide?.parts.forEach(part => part.cancel());
  row.classList.remove('moving');
  row.querySelectorAll('.folding').forEach(tab => tab.classList.remove('folding'));
}

export function carry(element: Element, from: DOMRect): void {
  if (!ready()) {
    return;
  }
  carried = performance.now();
  const to = element.getBoundingClientRect();
  play(element, [{transform: `translateY(${from.top - to.top}px)`}, {transform: 'none'}], 240);
}

export function enter(element: Element, way: number): void {
  play(element, [{opacity: 0.25, transform: `translateX(${way * 12}px)`}, {opacity: 1, transform: 'none'}], 170);
}

const empty = (element: HTMLElement): boolean => !element.childElementCount && !element.shadowRoot?.childElementCount;

function arrive(content: HTMLElement, left: HTMLElement|undefined, way: number): void {
  const come = (): void => {
    if (performance.now() - carried > 50) {
      enter(content, way);
    }
  };
  const place = content.parentElement;
  const kept = left?.isConnected;
  if (!empty(content) || !left || !place || (kept && !left.classList.contains('hidden'))) {
    come();
    return;
  }
  left.classList.add('staying');
  left.inert = true;
  if (kept) {
    left.classList.remove('hidden');
  } else {
    place.append(left);
  }
  const until = performance.now() + 700;
  const look = (): void => {
    if (content.isConnected && left.classList.contains('staying') && empty(content) && performance.now() < until) {
      requestAnimationFrame(look);
      return;
    }
    if (left.classList.contains('staying')) {
      release(left);
      if (kept) {
        left.classList.add('hidden');
      } else {
        left.remove();
      }
    }
    if (content.isConnected) {
      come();
    }
  };
  requestAnimationFrame(look);
}

export function release(element: HTMLElement): void {
  if (element.classList.contains('staying')) {
    element.classList.remove('staying');
    element.inert = false;
  }
}

export function glide(row: HTMLElement, old: HTMLElement|null|undefined, next: HTMLElement):
    ((content?: HTMLElement, left?: HTMLElement) => void)|null {
  if (!ready() || !old?.offsetWidth || !next.offsetWidth || old === next) {
    rest(row);
    return null;
  }
  const before = glides.get(row);
  const from = before ? reached(before) : span(row, old);
  const [oldName, nextName] = [nameOf(old), nameOf(next)];
  const oldWidth = oldName?.getBoundingClientRect().width ?? 0;
  const nextWidth = nextName?.getBoundingClientRect().width ?? 0;
  const way = old.compareDocumentPosition(next) & Node.DOCUMENT_POSITION_FOLLOWING ? 1 : -1;
  rest(row);
  row.classList.add('moving');
  return (content, left) => {
    if (content) {
      arrive(content, left, way);
    }
    requestAnimationFrame(() => {
      if (glides.has(row) || !row.classList.contains('moving')) {
        return;
      }
      if (!next.offsetWidth) {
        rest(row);
        return;
      }
      const to = span(row, next);
      const wide = nextName?.getBoundingClientRect().width ?? 0;
      const folds = oldName && oldWidth && !oldName.offsetWidth;
      const ground = document.createElement('i');
      ground.className = 'moving-ground';
      row.append(ground);
      const timing = {duration: 380, easing: TRAVEL};
      const parts = [ground.animate([{clipPath: clip(from)}, {clipPath: clip(to)}], timing)];
      if (nextName && Math.abs(wide - nextWidth) > 1) {
        parts.push(nextName.animate([{width: `${nextWidth}px`}, {width: `${wide}px`}], timing));
      }
      if (folds) {
        old.classList.add('folding');
        parts.push(oldName.animate([{width: `${oldWidth}px`, opacity: 1}, {width: 0, opacity: 0}], timing));
      }
      glides.set(row, {from, to, ground, parts});
      parts[0].onfinish = () => rest(row);
    });
  };
}

interface Box {
  x: number;
  y: number;
  width: number;
  height: number;
}

export function open(element: HTMLElement, from: Box|null): void {
  if (calm.matches) {
    return;
  }
  const box = element.getBoundingClientRect();
  const middle = (at: number, size: number, low: number, high: number): number =>
      Math.min(high, Math.max(low, at + size / 2)) - low;
  const x = from ? middle(from.x, from.width, box.left, box.right) : box.width / 2;
  const y = from ? middle(from.y, from.height, box.top, box.bottom) : box.height / 2;
  element.style.transformOrigin = `${x}px ${y}px`;
  play(element, [{opacity: 0, transform: 'scale(0.94)'}, {opacity: 1, transform: 'none'}], from ? 160 : 240);
}

export function leave(element: HTMLElement, moved: HTMLElement): void {
  if (calm.matches) {
    return;
  }
  document.body.append(element);
  element.inert = true;
  element.style.pointerEvents = 'none';
  const end = (): void => {
    element.inert = false;
    element.style.removeProperty('pointer-events');
  };
  const one = play(moved, [{opacity: 1}, {opacity: 0}], 130, 'ease-out');
  one.onfinish = () => {
    running.delete(moved);
    end();
    element.remove();
  };
  one.oncancel = () => {
    end();
    element.remove();
  };
}

function below(list: Element, top: Element): Element[] {
  const out: Element[] = [];
  const end = window.innerHeight;
  for (let at: Element|null = list; at && at !== top; at = at.parentElement) {
    for (let next = at.nextElementSibling; next; next = next.nextElementSibling) {
      const box = next.getBoundingClientRect();
      if (box.top > end || out.length > 80) {
        return out;
      }
      if (box.height) {
        out.push(next);
      }
    }
  }
  return out;
}

export function unfold(list: HTMLElement, top: Element): void {
  if (!ready(AT_ONCE)) {
    return;
  }
  if (looking) {
    return;
  }
  looking = true;
  let tries = 0;
  const look = (): void => {
    looking = false;
    const size = Math.min(list.offsetHeight, window.innerHeight);
    if (!size) {
      if (++tries < 12 && list.isConnected) {
        requestAnimationFrame(look);
      }
      return;
    }
    const tall = list.offsetHeight;
    play(list,
         [
           {opacity: 0.2, clipPath: `inset(0 -9999px ${tall}px -9999px)`},
           {opacity: 1, clipPath: `inset(0 -9999px ${tall - size}px -9999px)`},
         ],
         240);
    for (const one of below(list, top)) {
      play(one, [{transform: `translateY(${- size}px)`}, {transform: 'none'}], 240);
    }
  };
  requestAnimationFrame(look);
}

export function fold(list: HTMLElement, top: Element): (() => void)|null {
  if (!ready(AT_ONCE)) {
    return null;
  }
  const size = Math.min(list.offsetHeight, window.innerHeight);
  return () => {
    still(list);
    if (size) {
      requestAnimationFrame(() => {
        for (const one of below(list, top)) {
          play(one, [{transform: `translateY(${size}px)`}, {transform: 'none'}], 240);
        }
      });
    }
  };
}

export function side(element: HTMLElement, across: boolean, last: boolean, out: boolean, done: () => void): void {
  if (!ready()) {
    done();
    return;
  }
  const size = Math.min(across ? element.offsetWidth : element.offsetHeight, 64) * (last ? 1 : -1);
  const away = {transform: across ? `translateX(${size}px)` : `translateY(${size}px)`, opacity: 0};
  const here = {transform: 'none', opacity: 1};
  const one = play(element, out ? [here, away] : [away, here], out ? 130 : 240, out ? 'ease-out' : OUT);
  one.onfinish = () => {
    running.delete(element);
    done();
  };
}
