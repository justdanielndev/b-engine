import {Json, Kind, plain} from './Json.js';

export interface Layer {
  name: string;
  encode: (text: string) => string;
  note?: string;
}

export interface Opened {
  layers: Layer[];
  text: string;
  tree: boolean;
}

interface Step extends Layer {
  text: string;
}

const LONGEST = 2_000_000;

function decode(text: string): string|null {
  try {
    return decodeURIComponent(text);
  } catch {
    return null;
  }
}

function latin(bytes: Uint8Array): string {
  let out = '';
  for (let at = 0; at < bytes.length; at += 8192) {
    out += String.fromCharCode(...bytes.subarray(at, at + 8192));
  }
  return out;
}

export function fromBase64(text: string): string|null {
  try {
    const binary = atob(text.replaceAll('-', '+').replaceAll('_', '/'));
    return new TextDecoder('utf-8', {fatal: true}).decode(Uint8Array.from(binary, one => one.charCodeAt(0)));
  } catch {
    return null;
  }
}

export function toBase64(text: string, like = ''): string {
  let out = btoa(latin(new TextEncoder().encode(text)));
  if (/[-_]/.test(like)) {
    out = out.replaceAll('+', '-').replaceAll('/', '_');
  }
  return like && !like.endsWith('=') ? out.replace(/=+$/, '') : out;
}

export function looksLikeJson(text: string): boolean {
  return /^\s*[[{]/.test(text) && /[\]}]\s*$/.test(text);
}

function isJson(text: string): boolean {
  return looksLikeJson(text) && !Json.parse(text).flaw;
}

function jwt(text: string): Step|null {
  const parts = /^(ey[\w-]{8,})\.([\w-]{2,})\.([\w-]*)$/.exec(text);
  const header = parts && fromBase64(parts[1]);
  const payload = parts && fromBase64(parts[2]);
  if (!parts || !header || !payload || !isJson(header) || !isJson(payload)) {
    return null;
  }
  return {
    name: 'JWT',
    text: `{"header":${header},"payload":${payload},"signature":${JSON.stringify(parts[3])}}`,
    note: 'The signature no longer fits once the contents change.',
    encode(next) {
      const json = Json.parse(next);
      const found = new Map<string, number>();
      for (let node = 1; node < json.length; node = json.next(node)) {
        found.set(json.key(node), node);
      }
      const part = (name: string): string => {
        const node = found.get(name);
        return node === undefined ? '' : toBase64(json.compact(node), '-');
      };
      const signature = found.get('signature');
      return `${part('header')}.${part('payload')}.${signature === undefined ? '' : json.string(signature)}`;
    },
  };
}

export function formToJson(text: string): string {
  const pairs = text.split('&').filter(Boolean).map(one => {
    const cut = one.indexOf('=');
    const [name, value] = cut < 0 ? [one, ''] : [one.slice(0, cut), one.slice(cut + 1)];
    const open = (part: string): string => decode(part.replaceAll('+', ' ')) ?? part;
    return `${JSON.stringify(open(name))}:${JSON.stringify(open(value))}`;
  });
  return `{${pairs.join(',')}}`;
}

export function jsonToForm(text: string, plus = false): string {
  const json = Json.parse(text);
  const out: string[] = [];
  const write = (part: string): string => {
    const done = encodeURIComponent(part);
    return plus ? done.replaceAll('%20', '+') : done;
  };
  for (let node = 1; node < json.length; node = json.next(node)) {
    const value = json.kind(node) === Kind.STRING ? json.string(node) : json.compact(node);
    out.push(`${write(json.key(node))}=${write(value)}`);
  }
  return out.join('&');
}

function form(text: string): Step|null {
  if (!/^[\w.[\]%$+-]+=[^&\s=]*(?:&[\w.[\]%$+-]+=[^&\s]*)+$/.test(text)) {
    return null;
  }
  const plus = text.includes('+');
  return {name: 'Form', text: formToJson(text), encode: next => jsonToForm(next, plus)};
}

function url(text: string): Step|null {
  if (!/%[0-9a-f]{2}/i.test(text) || /\s/.test(text)) {
    return null;
  }
  const open = decode(text);
  if (open === null || open === text) {
    return null;
  }
  const ways: Array<(next: string) => string> = [
    encodeURIComponent,
    encodeURI,
    next => encodeURIComponent(next).replaceAll('%20', '+'),
    next => encodeURIComponent(next).replace(/%3A|%2C|%2F|%5B|%5D/g, one => decodeURIComponent(one)),
    next => encodeURIComponent(next).replace(/%..|[!'()*]/g,
                                             one => one.length === 3 ? one.toLowerCase() : one),
    next => encodeURIComponent(next).replace(/[!'()*]/g, one => '%' + one.charCodeAt(0).toString(16).toUpperCase()),
  ];
  return {name: 'URL-encoded', text: open, encode: ways.find(way => way(open) === text) ?? encodeURIComponent};
}

function base64(text: string): Step|null {
  if (text.length < 12 || !/^[\w+/-]+={0,2}$/.test(text) || (text.endsWith('=') && text.length % 4)) {
    return null;
  }
  const open = fromBase64(text);
  if (!open || open.length < 6) {
    return null;
  }
  const odd = open.match(/[^\x20-\x7e\n\t\u00a0-\u024f]/g)?.length ?? 0;
  if (!isJson(open) && (odd > 0 || (!text.endsWith('=') && text.length < 24 && !/\d/.test(text)))) {
    return null;
  }
  return {name: 'Base64', text: open, encode: next => toBase64(next, text)};
}

function quoted(text: string): Step|null {
  if (!/^\s*"/.test(text) || !/"\s*$/.test(text)) {
    return null;
  }
  const json = Json.parse(text);
  if (json.flaw || json.kind(0) !== Kind.STRING) {
    return null;
  }
  return {name: 'JSON text', text: plain(text.trim()), encode: next => JSON.stringify(next)};
}

function marked(text: string): Step|null {
  if (!/^[js]:/.test(text) || (text[0] === 'j' && !isJson(text.slice(2)))) {
    return null;
  }
  if (text[0] === 's') {
    const cut = text.lastIndexOf('.');
    if (cut < 3 || text.length - cut < 40) {
      return null;
    }
    const end = text.slice(cut);
    return {
      name: 'Signed',
      text: text.slice(2, cut),
      encode: next => `s:${next}${end}`,
      note: 'The signature no longer fits once the contents change.',
    };
  }
  return {name: 'Express', text: text.slice(2), encode: next => `j:${next}`};
}

function bearer(text: string): Step|null {
  const parts = /^(Bearer|Basic|Token|JWT) ([\w.~+/=-]{6,})$/i.exec(text);
  if (!parts) {
    return null;
  }
  const inner = parts[1].toLowerCase() === 'basic' ? fromBase64(parts[2]) : null;
  return inner ? {name: 'Basic', text: inner, encode: next => `${parts[1]} ${toBase64(next, parts[2])}`} :
      jwt(parts[2])                                                ? {name: parts[1], text: parts[2], encode: next => `${parts[1]} ${next}`} :
                                                                     null;
}

export function open(text: string): Opened {
  const layers: Layer[] = [];
  let now = text;
  if (text.length <= LONGEST) {
    for (let round = 0; round < 6; ++round) {
      if (looksLikeJson(now) && isJson(now)) {
        return {layers, text: now, tree: true};
      }
      const step = jwt(now) ?? bearer(now) ?? quoted(now) ?? marked(now) ?? form(now) ?? url(now) ?? base64(now);
      if (!step) {
        break;
      }
      layers.push(step);
      now = step.text;
    }
  }
  return {layers, text: now, tree: false};
}

export function close(opened: Opened, text: string): string {
  return opened.layers.reduceRight((inner, layer) => layer.encode(inner), text);
}

export function mayOpen(text: string): boolean {
  return text.length <= LONGEST && /^\s*[[{"]|%[0-9a-f]{2}|^ey[\w-]+\.|^(?:bearer|basic|token|jwt) |^[js]:|^[\w+/-]{12,}={0,2}$|=[^&]*&/i.test(text);
}
