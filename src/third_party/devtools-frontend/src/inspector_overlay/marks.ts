import {contrastRatio, contrastRatioAPCA, getAPCAThreshold, getContrastThreshold} from '../front_end/core/common/ColorUtils.js';

import {createChild, createElement, type PathCommands} from './common.js';
import {formatColor} from './highlight_common.js';
import type {ElementInfo} from './tool_highlight.js';

type Rgb = [number, number, number];
type Spot = [number, number];
type Box = [Spot, Spot, Spot, Spot];
type Tone = 'padding'|'margin'|'gap';

export interface Marks {
  key: number;
  leads: boolean;
  still: boolean;
  behind: Rgb;
  ground: Rgb;
  inside: Rgb;
  picture: boolean;
  filled: boolean;
  size?: number[];
  radii?: number[];
  margin?: number[];
  padding?: number[];
  lines?: number[][];
  near?: number[][];
}

interface NamedPath {
  path: PathCommands;
  fillColor: string;
  name?: string;
}

interface Wanted {
  marks: Marks;
  paths: NamedPath[];
  elementInfo?: ElementInfo;
  colorFormat: string;
}

interface Label {
  text: string;
  left: number;
  top: number;
  wide: number;
}

interface Shape {
  boxes: Box[];
  radii: Spot[];
}

const MOVE = 90;
const NAMES = ['margin', 'border', 'padding', 'content'];
const WHITE: Rgb = [255, 255, 255];
const BLACK: Rgb = [0, 0, 0];
const INK: Rgb = [23, 23, 23];
const BLUES: Rgb[] = [[10, 99, 230], [77, 163, 255], [176, 216, 255]];
const GREENS: Rgb[] = [[12, 130, 74], [84, 208, 146], [190, 245, 215]];
const AMBERS: Rgb[] = [[186, 96, 0], [255, 178, 88], [255, 226, 184]];
const VIOLETS: Rgb[] = [[122, 62, 200], [190, 150, 255], [226, 208, 255]];
const DEEP: Record<Tone, Rgb> = {
  padding: [6, 84, 46],
  margin: [122, 62, 0],
  gap: [78, 34, 140],
};
const TINT: Rgb = [150, 104, 238];
const LEAST = 4;
const READS = 4.5;
const CLEAR = 9;
const INTERACTIVE =
    new Set(['button', 'link', 'textbox', 'checkbox', 'radio', 'combobox', 'slider', 'switch', 'menuitem', 'tab']);
const NAMED = new Set([...INTERACTIVE, 'image', 'img']);

const NUMBER = '500 10px system-ui, sans-serif';

let card = {ground: [32, 32, 33] as Rgb, dark: true};

function part(value: number): number {
  const at = value / 255;
  return at <= .04045 ? at / 12.92 : ((at + .055) / 1.055) ** 2.4;
}

function light([r, g, b]: Rgb): number {
  return .2126 * part(r) + .7152 * part(g) + .0722 * part(b);
}

function contrast(a: Rgb, b: Rgb): number {
  const [one, two] = [light(a), light(b)];
  return (Math.max(one, two) + .05) / (Math.min(one, two) + .05);
}

function isDark([r, g, b]: Rgb): boolean {
  return .3 * r + .59 * g + .11 * b < 133;
}

function pick(from: Rgb[], ground: Rgb, least = LEAST): Rgb {
  return from.find(one => contrast(one, ground) >= least) ??
      from.reduce((best, one) => contrast(one, ground) > contrast(best, ground) ? one : best);
}

function mix(a: Rgb, b: Rgb, share: number): Rgb {
  return a.map((one, at) => one + (b[at] - one) * share) as Rgb;
}

function css(color: Rgb, alpha = 1): string {
  return `rgb(${color.map(one => Math.round(one)).join(' ')} / ${alpha})`;
}

function choose(ground: Rgb): void {
  const dark = isDark(ground);
  const plain = Math.min(...ground) > 245;
  const ink = dark ? WHITE : INK;
  let paper = plain ? WHITE : mix(ground, WHITE, dark ? .09 : .45);
  for (let share = .1; contrast(paper, ink) < CLEAR && share < 1; share += .1) {
    paper = mix(ground, dark ? BLACK : WHITE, share);
  }
  card = {ground: paper, dark};
}

function toBox(path: PathCommands, scale: number): Box|null {
  const numbers = path.filter(one => typeof one === 'number').map(one => one * scale);
  if (numbers.length !== 8) {
    return null;
  }
  return [0, 2, 4, 6].map(at => [numbers[at], numbers[at + 1]]) as Box;
}

function isStraight([a, b, c, d]: Box): boolean {
  const near = (one: number, two: number): boolean => Math.abs(one - two) < .01;
  return near(a[1], b[1]) && near(b[0], c[0]) && near(c[1], d[1]) && near(d[0], a[0]);
}

function isLevel([a, b]: Box): boolean {
  return Math.abs(a[0] - b[0]) < .01 || Math.abs(a[1] - b[1]) < .01;
}

function blend(a: Shape, b: Shape, share: number): Shape {
  const point = (one: Spot, two: Spot): Spot =>
      [one[0] + (two[0] - one[0]) * share, one[1] + (two[1] - one[1]) * share];
  return {
    boxes: b.boxes.map((box, n) => box.map((spot, at) => point((a.boxes[n] ?? a.boxes[0])[at], spot)) as Box),
    radii: b.radii.map((spot, at) => point(a.radii[at], spot)),
  };
}

function edges(boxes: Box[]): {left: number, top: number, right: number, bottom: number} {
  const all = boxes.flat();
  return {
    left: Math.min(...all.map(one => one[0])),
    top: Math.min(...all.map(one => one[1])),
    right: Math.max(...all.map(one => one[0])),
    bottom: Math.max(...all.map(one => one[1])),
  };
}

function between(a: Spot, b: Spot, share: number): Spot {
  return [a[0] + (b[0] - a[0]) * share, a[1] + (b[1] - a[1]) * share];
}

function length(a: Spot, b: Spot): number {
  return Math.hypot(a[0] - b[0], a[1] - b[1]);
}

function trace(path: Path2D, box: Box, radii: Spot[]): void {
  const round = .5523;
  for (let at = 0; at < 4; at++) {
    const here = box[at];
    const before = box[(at + 3) % 4];
    const after = box[(at + 1) % 4];
    const flat = at % 2 === 0;
    const into = between(here, before, flat ? radii[at][1] : radii[at][0]);
    const out = between(here, after, flat ? radii[at][0] : radii[at][1]);
    if (at) {
      path.lineTo(...into);
    } else {
      path.moveTo(...into);
    }
    if (radii[at][0] || radii[at][1]) {
      path.bezierCurveTo(...between(into, here, round), ...between(out, here, round), ...out);
    }
  }
  path.closePath();
}

function grown(box: Box, by: number): Box {
  const along = (from: Spot, to: Spot): Spot => {
    const far = length(from, to) || 1;
    return [(to[0] - from[0]) / far * by, (to[1] - from[1]) / far * by];
  };
  return box.map((spot, at) => {
    const one = along(box[(at + 1) % 4], spot);
    const two = along(box[(at + 3) % 4], spot);
    return [spot[0] + one[0] + two[0], spot[1] + one[1] + two[1]];
  }) as Box;
}

function widened(box: Box, radii: Spot[], by: number): Spot[] {
  const wide = length(box[0], box[1]);
  const high = length(box[1], box[2]);
  return radii.map(
      ([x, y]) => x && y ? [(x * wide + by) / (wide + 2 * by), (y * high + by) / (high + 2 * by)] : [0, 0]);
}

function say(value: number): string {
  return String(Math.round(value * 10) / 10);
}

function place(
    context: CanvasRenderingContext2D, value: number, box: Box, wide: number, high: number, flat: boolean): Label|null {
  const all = edges([box]);
  const left = Math.max(all.left, 0);
  const top = Math.max(all.top, 0);
  const right = Math.min(all.right, wide);
  const bottom = Math.min(all.bottom, high);
  const text = say(value);
  context.save();
  context.font = NUMBER;
  const across = Math.ceil(context.measureText(text).width);
  context.restore();
  const room = isLevel(box) ? [right - left, bottom - top] : [
    length(between(box[0], box[3], .5), between(box[1], box[2], .5)),
    length(between(box[0], box[1], .5), between(box[2], box[3], .5)),
  ];
  if (!isLevel(box) && !flat) {
    room.reverse();
  }
  const leans = isLevel(box) ? 0 : 4;
  if (room[0] < across + 5 + leans || room[1] < 11 + leans || right <= left || bottom <= top) {
    return null;
  }
  return {text, left: (left + right - across) / 2, top: (top + bottom) / 2 - 6, wide: across};
}

function write(context: CanvasRenderingContext2D, label: Label, tone: Tone, ground: Rgb|null): void {
  const from = [...{padding: GREENS, margin: AMBERS, gap: VIOLETS}[tone], DEEP[tone], WHITE, INK];
  const bare = ground && contrast(pick(from, ground, READS), ground) >= READS;
  const {text, left, top, wide} = label;
  context.save();
  context.font = NUMBER;
  if (!bare) {
    context.fillStyle = css(card.ground);
    context.beginPath();
    context.roundRect(left - 2, Math.round(top), wide + 4, 12, 3);
    context.fill();
  }
  context.fillStyle = css(pick(from, bare ? ground : card.ground, READS));
  context.textAlign = 'center';
  context.textBaseline = 'alphabetic';
  context.fillText(text, left + wide / 2, Math.round(top) + 9.5);
  context.restore();
}

function shortened(names: string, most: number): string {
  if (names.length <= most) {
    return names;
  }
  const parts = names.split(/(?=\.)/);
  const last = parts.length > 1 ? parts.pop() as string : '';
  let text = '';
  while (parts.length && text.length + parts[0].length + last.length < most) {
    text += parts.shift();
  }
  const whole = `${text}…${last}`;
  return whole.length <= most + 2 && text ? whole : `${names.slice(0, most / 2)}…${names.slice(-most / 2 + 1)}`;
}

function untold(name: string, values: number[]|undefined, told: boolean[]): string {
  const all = (values ?? [0, 0, 0, 0]).map(say);
  const open = all.map((one, at) => one !== '0' && !told[at]);
  const names = ['top', 'right', 'bottom', 'left'];
  if (open.every((one, at) => one || all[at] === '0') && open.includes(true)) {
    const [top, right, bottom, left] = all;
    const short = left !== right ? all : top !== bottom ? [top, right, bottom] : top === right ? [top] : [top, right];
    return `${name} ${short.join(' ')}`;
  }
  const parts: string[] = [];
  for (const [one, two, both] of [[0, 2, 'block'], [3, 1, 'inline']] as Array<[number, number, string]>) {
    if (open[one] && open[two] && all[one] === all[two]) {
      parts.push(`${name}-${both} ${all[one]}`);
    } else {
      parts.push(...[one, two].filter(at => open[at]).map(at => `${name}-${names[at]} ${all[at]}`));
    }
  }
  return parts.join('  ');
}

function describe(info: ElementInfo, marks: Marks, colorFormat: string, spaces: string[]): HTMLElement {
  const all = createElement('div', 'mark-card');
  const head = createChild(all, 'div', 'mark-head');
  const name = createChild(head, 'span', 'mark-name');
  createChild(name, 'b').textContent = info.tagName;
  const id = info.idValue ? `#${shortened(info.idValue, 24)}` : '';
  createChild(name, 'span').textContent = id + shortened(info.className ?? '', Math.max(12, 30 - id.length - info.tagName.length));
  createChild(head, 'span', 'mark-size').textContent = `${say(Number(info.nodeWidth))} × ${say(Number(info.nodeHeight))}`;

  const line = (text?: string): HTMLElement => {
    const row = createChild(all, 'div', 'mark-row');
    if (text) {
      row.textContent = text;
    }
    return row;
  };
  const style = info.style ?? {};
  if (info.isLockedAncestor) {
    line('Showing content-visibility ancestor');
  }
  if (info.isLocked) {
    line('Descendants are skipped due to content-visibility');
  }
  const font = style['font-family'];
  const size = style['font-size'];
  const role = info.accessibleRole ?? '';
  const nameless = NAMED.has(role) && !info.accessibleName;
  const fault = !info.showAccessibilityInfo ? '' :
      nameless                              ? `${role} without a name` :
      INTERACTIVE.has(role) && !info.isKeyboardFocusable ? `${role}, not reached by keyboard` :
                                              '';
  if (fault) {
    line(fault).classList.add('mark-fails');
  } else if (font && size && size !== '0px') {
    const high = style['line-height'];
    const weight = info.contrast?.fontWeight;
    line([high && high !== 'normal' ? `${size}/${high}` : size, weight, font].filter(Boolean).join(' '));
  }
  const rest = spaces.filter(Boolean).join('  ');
  if (rest) {
    const row = all.childElementCount > 1 ? all.lastElementChild as HTMLElement : line();
    const text = row.textContent ?? '';
    row.textContent = '';
    row.classList.add('mark-wide');
    createChild(row, 'span').textContent = text;
    createChild(row, 'span', 'mark-spaces').textContent = rest;
  }
  const color = style['color'];
  const ink = style['color-unclamped-rgba'];
  const under = style['background-color'];
  const paper = style['background-color-unclamped-rgba'];
  const inked = Boolean(color && ink?.[3]);
  const papered = Boolean(under && paper?.[3]);
  if (inked || papered) {
    const row = line();
    row.classList.add('mark-colors');
    const swatch = (value: string, text: string): void => {
      const one = createChild(row, 'span', 'mark-color');
      createChild(one, 'i').style.backgroundColor = value;
      createChild(one, 'span').textContent = text;
    };
    if (inked) {
      const exact = style['color-css-text'];
      swatch(exact ?? color as string, exact ?? formatColor(color as string, colorFormat));
    }
    if (papered) {
      const exact = style['background-color-css-text'];
      swatch(exact ?? under as string, exact ?? formatColor(under as string, colorFormat));
    }
    const given = info.contrast;
    const known = !marks.picture && (!papered || paper?.[3] === 1);
    if (inked && ink && known && given?.backgroundColorUnclampedRgba?.[3]) {
      const front = ink.slice() as [number, number, number, number];
      front[3] *= given.textOpacity;
      const back = given.backgroundColorUnclampedRgba;
      let text;
      let fails;
      if (given.contrastAlgorithm === 'apca') {
        const share = contrastRatioAPCA(front, back);
        const least = getAPCAThreshold(given.fontSize, given.fontWeight);
        text = `${Math.floor(share * 10) / 10}%`;
        fails = least === null || Math.abs(share) < least;
      } else {
        const ratio = contrastRatio(front, back);
        const least = getContrastThreshold(given.fontSize, given.fontWeight);
        fails = ratio < least.aa;
        text = `${Math.floor(ratio * 10) / 10} ${fails ? 'below AA' : ratio < least.aaa ? 'AA' : 'AAA'}`;
      }
      createChild(row, 'span', fails ? 'mark-contrast mark-fails' : 'mark-contrast').textContent = text;
    }
  }
  return all;
}

export class MarksView {
  #canvas!: HTMLCanvasElement;
  #card!: HTMLElement;
  #context!: CanvasRenderingContext2D;
  #shown: Shape|null = null;
  #from: Shape|null = null;
  #place: Spot|null = null;
  #placeFrom: Spot|null = null;
  #start = 0;
  #key = 0;
  #told = '';
  #gaps: string[] = [];
  #drawn = false;
  #wide = 0;
  #high = 0;
  #ratio = 1;

  install(document: Document): void {
    this.#canvas = document.createElement('canvas');
    this.#canvas.classList.add('fill', 'mark-canvas');
    this.#context = this.#canvas.getContext('2d') as CanvasRenderingContext2D;
    this.#card = document.createElement('div');
    this.#card.id = 'mark-holder';
    document.body.append(this.#canvas, this.#card);
    this.#told = '';
    this.#drawn = true;
  }

  forget(): void {
    this.#shown = null;
    this.#from = null;
    this.#place = null;
    this.#key = 0;
  }

  reset(wide: number, high: number, ratio: number): void {
    if (!this.#drawn) {
      this.forget();
    }
    this.#drawn = false;
    this.#wide = wide;
    this.#high = high;
    this.#ratio = ratio;
    this.#canvas.width = wide * ratio;
    this.#canvas.height = high * ratio;
    this.#canvas.style.width = `${wide}px`;
    this.#canvas.style.height = `${high}px`;
    this.#context.scale(ratio, ratio);
    this.#card.hidden = true;
  }

  look(marks: Marks): void {
    this.#gaps = [];
    choose(marks.ground);
  }

  draw(wanted: Wanted, scale: number): boolean {
    const {marks} = wanted;
    const target = this.#shape(wanted, scale);
    if (!target) {
      return true;
    }
    let share = 1;
    let shape = target;
    if (marks.leads) {
      this.#drawn = true;
      const now = performance.now();
      if (this.#key !== marks.key) {
        this.#from = this.#key && !marks.still ? this.#shown : null;
        this.#placeFrom = this.#from ? this.#place : null;
        this.#start = now;
        this.#key = marks.key;
      }
      if (this.#from && target.boxes.length === 4) {
        const at = Math.min(1, (now - this.#start) / MOVE);
        share = 1 - (1 - at) ** 3;
        shape = share < 1 ? blend(this.#from, target, share) : target;
      }
      this.#shown = shape;
    }
    this.#paint(wanted, shape, share === 1);
    if (marks.leads && wanted.elementInfo) {
      this.#describe(wanted, target, share);
    }
    return share === 1;
  }

  gapGround(paths: PathCommands[], color: string, scale: number): void {
    const all = new Path2D();
    for (const path of paths) {
      const numbers = path.filter(one => typeof one === 'number').map(one => one * scale);
      for (let at = 0; at + 8 <= numbers.length; at += 8) {
        all.moveTo(numbers[at], numbers[at + 1]);
        all.lineTo(numbers[at + 2], numbers[at + 3]);
        all.lineTo(numbers[at + 4], numbers[at + 5]);
        all.lineTo(numbers[at + 6], numbers[at + 7]);
        all.closePath();
      }
    }
    this.#context.fillStyle = color;
    this.#context.fill(all, 'nonzero');
  }

  expect(
      marks: Marks, border: PathCommands|undefined, path: PathCommands, down: boolean, scale: number,
      across: PathCommands = []): void {
    const {labels, untold: rest} = this.#gapLabels(marks, border, path, down, scale, across);
    const name = down ? 'row-gap' : 'column-gap';
    this.#gaps.push(...[...rest].filter(one => !labels.some(label => label.text === one)).map(one => `${name} ${one}`));
  }

  gaps(
      marks: Marks, border: PathCommands|undefined, path: PathCommands, down: boolean, scale: number,
      across: PathCommands = []): void {
    const ground = marks.picture || marks.filled ? null : mix(marks.inside, TINT, .34);
    for (const label of this.#gapLabels(marks, border, path, down, scale, across).labels) {
      write(this.#context, label, 'gap', ground);
    }
  }

  #gapLabels(
      marks: Marks, border: PathCommands|undefined, path: PathCommands, down: boolean, scale: number,
      across: PathCommands): {labels: Label[], untold: Set<string>} {
    const labels: Label[] = [];
    const untold = new Set<string>();
    const whole = border && toBox(border, scale);
    if (!whole || !marks.size) {
      return {labels, untold};
    }
    const ratio = down ? length(whole[1], whole[2]) / marks.size[1] : length(whole[0], whole[1]) / marks.size[0];
    const numbers = path.filter(one => typeof one === 'number').map(one => one * scale);
    const crossed = across.filter(one => typeof one === 'number').slice(0, 8).map(one => one * scale);
    const until = Math.min(...[1, 3, 5, 7].map(at => crossed[at] ?? Infinity));
    for (let at = 0; at + 8 <= numbers.length; at += 8) {
      const box = [0, 2, 4, 6].map(one => [numbers[at + one], numbers[at + one + 1]]) as Box;
      const size = (down ? length(box[1], box[2]) : length(box[0], box[1])) / ratio;
      if (isStraight(box) && until > box[0][1] && until < box[2][1]) {
        box[2][1] = box[3][1] = until;
      }
      if (!(size > .05) || labels.some(one => one.text === say(size))) {
        continue;
      }
      const label = place(this.#context, size, box, this.#wide, this.#high, true);
      if (label) {
        labels.push(label);
      } else if (untold.size < 2) {
        untold.add(say(size));
      }
    }
    return {labels, untold};
  }

  #shape(wanted: Wanted, scale: number): Shape|null {
    const {marks, paths} = wanted;
    const named = new Map(paths.filter(one => one.name).map(one => [one.name as string, toBox(one.path, scale)]));
    let boxes = NAMES.map(name => named.get(name)).filter(Boolean) as Box[];
    if (boxes.length !== 4) {
      boxes = paths.filter(one => !one.name).map(one => toBox(one.path, scale)).filter(Boolean) as Box[];
    }
    if (!boxes.length) {
      return null;
    }
    const snap = (at: number): number => Math.round(at * this.#ratio) / this.#ratio;
    boxes = boxes.map(box => isStraight(box) ? box.map(([x, y]) => [snap(x), snap(y)]) as Box : box);
    const [wide, high] = marks.size ?? [1, 1];
    const given = marks.radii ?? [];
    const radii = [0, 2, 4, 6].map(at => [(given[at] ?? 0) / (wide || 1), (given[at + 1] ?? 0) / (high || 1)] as Spot);
    return {boxes, radii};
  }

  #paint(wanted: Wanted, shape: Shape, rests: boolean): void {
    const {marks, paths} = wanted;
    const context = this.#context;
    const shows = (name: string): boolean => {
      const color = paths.find(one => one.name === name)?.fillColor;
      return Boolean(color) && color !== 'transparent' && !/,\s*0\)$/.test(color as string);
    };
    const all = NAMES.every(shows);
    const whole = shape.boxes.length === 4;
    const [outer, border, inner, content] = shape.boxes;
    const lines = marks.lines?.map(one => [0, 2, 4, 6].map(at => [one[at], one[at + 1]]) as Box);
    const solid = new Path2D();
    if (whole && !lines) {
      trace(solid, border, shape.radii);
    }

    if (whole && !lines) {
      const tint = pick(GREENS, marks.inside);
      if (!all && (shows('content') || shows('border'))) {
        const one = shows('content') ? content : border;
        const path = new Path2D();
        trace(path, one, shows('content') ? [[0, 0], [0, 0], [0, 0], [0, 0]] : shape.radii);
        if (!shows('content')) {
          trace(path, inner, [[0, 0], [0, 0], [0, 0], [0, 0]]);
        }
        context.fillStyle = css(pick(BLUES, marks.inside), .28);
        context.fill(path, 'evenodd');
      }
      if (shows('padding')) {
        this.#band(inner, content, marks.padding, solid, side => {
          context.fillStyle = css(tint, marks.filled ? .42 : .24);
          context.fill(side);
        });
      }
      if (shows('margin')) {
        const tone = css(pick(AMBERS, marks.behind), marks.picture ? .7 : .42);
        const labels = rests ? this.#labels(outer, border, marks.margin) : [];
        this.#band(outer, border, marks.margin, null, side => this.#hatch(side, outer, tone, marks.picture ? [] : labels));
      }
    }

    this.#outline(marks, lines ?? (whole ? [border] : shape.boxes), whole && !lines ? shape.radii : null);
    if (rests && whole && !lines) {
      if (shows('padding')) {
        const ground = marks.picture || marks.filled ? null : mix(marks.inside, pick(GREENS, marks.inside), .24);
        for (const label of this.#labels(inner, content, marks.padding)) {
          write(context, label, 'padding', ground);
        }
      }
      if (shows('margin')) {
        for (const label of this.#labels(outer, border, marks.margin)) {
          write(context, label, 'margin', marks.picture ? null : marks.behind);
        }
      }
    }
  }

  #band(
      outer: Box, inner: Box, values: number[]|undefined, within: Path2D|null,
      fill: (side: Path2D) => void): void {
    const context = this.#context;
    for (let at = 0; at < 4; at++) {
      if (!((values?.[at] ?? 0) > 0)) {
        continue;
      }
      const next = (at + 1) % 4;
      const path = new Path2D();
      path.moveTo(...outer[at]);
      path.lineTo(...outer[next]);
      path.lineTo(...inner[next]);
      path.lineTo(...inner[at]);
      path.closePath();
      context.save();
      if (within) {
        context.clip(within);
      }
      fill(path);
      context.restore();
    }
  }

  #untold(marks: Marks, shape: Shape): string[] {
    if (shape.boxes.length !== 4 || marks.lines) {
      return this.#gaps;
    }
    const [outer, border, inner, content] = shape.boxes;
    const told = (out: Box, into: Box, values: number[]|undefined): boolean[] => {
      const one = [0, 1, 2, 3].map(side => this.#label(out, into, values, side) !== null);
      const same = (a: number, b: number): boolean => say(values?.[a] ?? 0) === say(values?.[b] ?? 0);
      return one.map((has, at) => has || (same(at, (at + 2) % 4) && one[(at + 2) % 4]));
    };
    return [
      untold('padding', marks.padding, told(inner, content, marks.padding)),
      untold('margin', marks.margin?.map(one => Math.max(one, 0)), told(outer, border, marks.margin)),
      ...this.#gaps,
    ];
  }

  #label(outer: Box, inner: Box, values: number[]|undefined, side: number): Label|null {
    const value = values?.[side] ?? 0;
    const next = (side + 1) % 4;
    return value > 0 ? place(this.#context, value, [outer[side], outer[next], inner[next], inner[side]], this.#wide,
                             this.#high, side % 2 === 0) :
                       null;
  }

  #labels(outer: Box, inner: Box, values: number[]|undefined): Label[] {
    const at = (side: number): Label|null => this.#label(outer, inner, values, side);
    const same = (one: number, two: number): boolean => say(values?.[one] ?? 0) === say(values?.[two] ?? 0);
    return [[0, 2], [3, 1]].flatMap(([one, two]) => same(one, two) ? [at(one) ?? at(two)] : [at(one), at(two)])
        .filter(one => one !== null);
  }

  #hatch(side: Path2D, box: Box, color: string, holes: Label[]): void {
    const context = this.#context;
    const all = edges([box]);
    const left = Math.max(0, all.left);
    const right = Math.min(this.#wide, all.right);
    const top = Math.max(0, all.top);
    const bottom = Math.min(this.#high, all.bottom);
    if (right <= left || bottom <= top) {
      return;
    }
    context.clip(side);
    for (const one of holes) {
      const hole = new Path2D();
      hole.rect(-10, -10, this.#wide + 20, this.#high + 20);
      hole.roundRect(one.left - 3, one.top - 1, one.wide + 6, 14, 3);
      context.clip(hole, 'evenodd');
    }
    context.beginPath();
    for (let at = Math.floor((left - bottom) / 6) * 6; at < right - top; at += 6) {
      context.moveTo(at + bottom, bottom);
      context.lineTo(at + top, top);
    }
    context.strokeStyle = color;
    context.lineWidth = 1;
    context.stroke();
  }

  #outline(marks: Marks, boxes: Box[], radii: Spot[]|null): void {
    const context = this.#context;
    const best = pick(BLUES, marks.behind);
    const faint = !marks.picture && contrast(best, marks.behind) < LEAST;
    const blue = marks.picture ? BLUES[1] : faint ? BLUES[0] : best;
    const edge = marks.picture || (!faint && isDark(marks.behind)) ? css(BLACK) : css(WHITE);
    const thin = Math.max(1, Math.round(this.#ratio * .75)) / this.#ratio;
    const width = Math.max(1, Math.round(this.#ratio * 1.75)) / this.#ratio;
    const none: Spot[] = [[0, 0], [0, 0], [0, 0], [0, 0]];
    const kept = boxes.map(box => this.#inView(box, thin + width));
    const ring = (by: number, color: string): void => {
      const path = new Path2D();
      for (const box of kept) {
        trace(path, grown(box, by), radii ? widened(box, radii, by) : none);
      }
      context.fillStyle = color;
      context.fill(path, 'nonzero');
    };
    context.save();
    const outside = new Path2D();
    outside.rect(-10, -10, this.#wide + 20, this.#high + 20);
    for (const box of kept) {
      const hole = new Path2D(outside);
      trace(hole, box, radii ?? none);
      context.clip(hole, 'evenodd');
    }
    if (marks.picture || faint) {
      ring(thin * 2 + width, faint ? edge : css(BLACK, .55));
    }
    ring(thin + width, css(blue));
    ring(thin, edge);
    context.restore();
  }

  #inView(box: Box, by: number): Box {
    if (!isStraight(box)) {
      return box;
    }
    const near = (at: number, edge: number): boolean => Math.abs(at - edge) < by;
    return box.map(([x, y]) => [
      near(x, 0) ? by : near(x, this.#wide) ? this.#wide - by : x,
      near(y, 0) ? by : near(y, this.#high) ? this.#high - by : y,
    ]) as Box;
  }

  #describe(wanted: Wanted, target: Shape, share: number): void {
    const info = wanted.elementInfo as ElementInfo;
    const holder = this.#card;
    const spaces = this.#untold(wanted.marks, target);
    const told = JSON.stringify([info, spaces, wanted.marks.picture, wanted.colorFormat, card]);
    if (told !== this.#told) {
      this.#told = told;
      holder.replaceChildren(describe(info, wanted.marks, wanted.colorFormat, spaces));
      const ink = card.dark ? WHITE : INK;
      holder.style.setProperty('--mark-ground', css(card.ground));
      holder.style.setProperty('--mark-ink', css(ink));
      holder.style.setProperty('--mark-second', css(mix(ink, card.ground, .3)));
      holder.style.setProperty('--mark-line', css(ink, .14));
      holder.style.setProperty('--mark-bad', card.dark ? '#ff8f88' : '#b3261e');
      holder.style.maxWidth = `${Math.min(340, this.#wide - 8)}px`;
    }
    holder.hidden = false;
    const wide = holder.offsetWidth;
    const high = holder.offsetHeight;
    const place = this.#placed(wanted.marks, target, wide, high);
    const shown = this.#placeFrom && share < 1 ? between(this.#placeFrom, place, share) : place;
    this.#place = shown;
    holder.style.transform = `translate(${Math.round(shown[0])}px, ${Math.round(shown[1])}px)`;
  }

  #placed(marks: Marks, shape: Shape, wide: number, high: number): Spot {
    const gap = 8;
    const side = 4;
    const body = edges(shape.boxes.length === 4 ? [shape.boxes[1]] : shape.boxes);
    const around = shape.boxes.length === 4 && !marks.lines ? edges(shape.boxes.slice(0, 2)) : body;
    const within = (at: number, most: number): number => Math.max(side, Math.min(at, most - side));
    const x = within(body.left, this.#wide - wide);
    const y = within(body.top, this.#high - high);
    const fits = (left: number, top: number): boolean =>
        left >= side && top >= side && left + wide <= this.#wide - side && top + high <= this.#high - side &&
        (left >= body.right || left + wide <= body.left || top >= body.bottom || top + high <= body.top);
    const near = (marks.near ?? []).map(([x, y, width, height]) => ({left: x, top: y, right: x + width, bottom: y + height}));
    const shared = (left: number, top: number, other: {left: number, top: number, right: number, bottom: number}): number =>
        Math.max(0, Math.min(left + wide, other.right) - Math.max(left, other.left)) *
        Math.max(0, Math.min(top + high, other.bottom) - Math.max(top, other.top));
    let best: Spot|null = null;
    let least = Infinity;
    let order = 0;
    const attempt = (left: number, top: number): void => {
      top = top + high < 0 ? side : top > this.#high ? this.#high - side - high : top;
      order++;
      if (!fits(left, top)) {
        return;
      }
      const cost = near.reduce((sum, one) => sum + shared(left, top, one), shared(left, top, around) / 2) + order * 20;
      if (cost < least) {
        least = cost;
        best = [left, top];
      }
    };
    const end = within(body.right - wide, this.#wide - wide);
    const foot = within(body.bottom - high, this.#high - high);
    for (const one of [around, body]) {
      for (const left of [x, end]) {
        attempt(left, one.bottom + gap);
        attempt(left, one.top - gap - high);
      }
      for (const top of [y, foot]) {
        attempt(one.right + gap, top);
        attempt(one.left - gap - wide, top);
      }
    }
    if (best) {
      return best;
    }
    const left = within(Math.max(body.left, 0) + gap, this.#wide - wide);
    return [left, within(Math.min(body.bottom, this.#high) - gap - high, this.#high - high)];
  }
}
