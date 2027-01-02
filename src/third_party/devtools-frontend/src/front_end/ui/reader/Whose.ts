import {around, glyph, make} from './Kit.js';
import * as Layers from './Layers.js';
import {LOGOS} from './Logos.js';
import {type Known, type Owner, OWNERS} from './Owners.js';

export interface Found {
  owner: Owner;
  known: Known;
}

const MASK = /^data:image\/(png|svg\+xml);base64,[A-Za-z0-9+/]+={0,2}$/;
const named = new Map<string, Found[]>();

export function whose(at: string, name: string, value: string, host: string): Found|null {
  const id = `${at} ${name}`;
  let all = named.get(id);
  if (!all) {
    all = name.length > 300 ? [] :
                              OWNERS.flatMap(owner => (owner.keys ?? [])
                                                          .filter(known => known.at.split(' ').includes(at) && known.name.test(name))
                                                          .map(known => ({owner, known})));
    if (named.size > 20000) {
      named.clear();
    }
    named.set(id, all);
  }
  return all.find(({known}) => (!known.on || known.on.test(host)) && (!known.holds || known.holds.test(opened(value)))) ?? null;
}

function opened(value: string): string {
  return value.length < 20000 ? Layers.open(value).text : '';
}

export function parts({known}: Found, value: string): Array<[string, string, ''|'s'|'ms']> {
  const found = value.length < 2000 && known.shape?.exec(value);
  return found ? (known.parts ?? []).map(([name, kind], at) => {
    const text = found[at + 1] ?? '';
    return [name, kind ? around(Number(text) * (kind === 's' ? 1000 : 1)) : text, kind];
  }) :
                 [];
}

export function logo(owner: Owner): HTMLElement {
  return owner.logo ? glyph(`logo-${owner.logo}`, 'r-logo') : make('i', 'r-logo');
}

export function picture(mask: string): HTMLElement|null {
  if (!MASK.test(mask)) {
    return null;
  }
  const element = glyph('', 'r-logo');
  element.style.setProperty('--r-glyph', `url("${mask}")`);
  return element;
}

for (const [name, path] of Object.entries(LOGOS)) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="${path}"/></svg>`;
  document.documentElement.style.setProperty(`--image-file-logo-${name}`,
                                             `url("data:image/svg+xml,${encodeURIComponent(svg)}")`);
}
