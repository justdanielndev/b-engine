import * as ThemeSupport from '../../ui/legacy/theme_support/theme_support.js';

type Colour = [number, number, number];

const INK: Record<'light'|'dark', Colour> = {light: [23, 23, 23], dark: [255, 255, 255]};
const CODE: Record<'light'|'dark', Record<string, string>> = {
  light: {
    rose: 'a62a5c',
    ochre: '875200',
    green: '1d6b4a',
    blue: '1f5fae',
    violet: '6a45b5',
    bad: 'c72929',
    warn: '9a5b00',
  },
  dark: {
    rose: 'f59ac0',
    ochre: 'e6bd7a',
    green: '8fd6b0',
    blue: '8fc1ff',
    violet: 'c6afff',
    bad: 'ff7870',
    warn: 'f2b45a',
  },
};
const LEAST = 4.6;
const DARK = '1c1c1d';

let now = '';
let beside: Document|null = null;

const read = (text: string): Colour => [0, 2, 4].map(at => parseInt(text.slice(at, at + 2), 16)) as Colour;
const write = (colour: Colour): string =>
    `#${colour.map(one => Math.round(one).toString(16).padStart(2, '0')).join('')}`;
const mix = (one: Colour, other: Colour, share: number): Colour =>
    one.map((value, at) => value * share + other[at] * (1 - share)) as Colour;

function light(colour: Colour): number {
  const [red, green, blue] = colour.map(one => {
    const part = one / 255;
    return part <= 0.04045 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
}

function contrast(one: Colour, other: Colour): number {
  const [low, high] = [light(one), light(other)].sort((a, b) => a - b);
  return (high + 0.05) / (low + 0.05);
}

function clear(colour: Colour, ink: Colour, under: Colour[]): string {
  let share = 1;
  let out = colour;
  while (share > 0 && under.some(one => contrast(out, one) < LEAST)) {
    share -= 0.04;
    out = mix(colour, ink, Math.max(0, share));
  }
  return write(out);
}

function copy(): void {
  if (beside) {
    const {style, classList} = document.documentElement;
    beside.documentElement.style.cssText = style.cssText;
    beside.documentElement.classList.toggle('theme-with-dark-background', classList.contains('theme-with-dark-background'));
  }
}

export function join(other: Document|null): void {
  beside = other;
  copy();
}

export function paint(text: string): void {
  const code = text.replace('#', '').toLowerCase();
  if (!/^[0-9a-f]{6}$/.test(code) || code === now) {
    return;
  }
  now = code;
  const ground = read(code);
  const way = light(ground) > 0.4 ? 'light' : 'dark';
  const ink = INK[way];
  const soft = mix(ink, ground, way === 'dark' ? 0.1 : 0.06);
  const over = mix(ink, ground, way === 'dark' ? 0.16 : 0.11);
  const colours = CODE[way];
  const wrong = mix(read(colours.bad), ground, way === 'dark' ? 0.16 : 0.08);
  const careful = mix(way === 'dark' ? read(colours.warn) : [217, 145, 0], ground, way === 'dark' ? 0.15 : 0.13);
  const root = document.documentElement;
  const set = (name: string, value: string): void => root.style.setProperty(`--own-${name}`, value);
  set('ground', write(ground));
  set('ink', write(ink));
  root.style.background = write(ground);
  root.style.removeProperty('color-scheme');
  for (const [name, value] of Object.entries(colours)) {
    set(name, clear(read(value), ink, [ground, soft, over, wrong, careful]));
  }
  set('second', clear(mix(ink, ground, 0.65), ink, [ground, soft, over]));
  set('third', clear(mix(ink, ground, 0.5), ink, [ground, soft]));
  root.classList.toggle('theme-with-dark-background', way === 'dark');
  if (ThemeSupport.ThemeSupport.hasInstance()) {
    ThemeSupport.ThemeSupport.instance().refresh();
  }
  copy();
}

let told = '';

const api = (window as unknown as {DevToolsAPI?: {ground?: (text: string) => void}}).DevToolsAPI;
if (api) {
  api.ground = text => {
    told = text;
  };
}

export function begin(config: object): void {
  paint(told || (config as {ground?: string}).ground || DARK);
  if (api) {
    api.ground = paint;
  }
}
