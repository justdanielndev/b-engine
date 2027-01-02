import {count, far} from './Kit.js';
import * as Layers from './Layers.js';

export interface Row {
  name: string;
  value: string;
  note?: string;
  bad?: boolean;
  deep?: number;
}

export interface Read {
  kind: string;
  aside: string;
  rows: Row[];
  text: string;
  json?: string;
  first?: boolean;
}

const LONGEST = 200_000;
const MOST = 200;
const DEEPEST = 4;
const SENTRY: Record<string, string> = {
  trace_id: 'ID of the trace',
  public_key: 'of the site’s Sentry project',
  org_id: 'of the site’s Sentry organization',
  sample_rate: 'share of traces kept',
  sample_rand: 'drawn once for each trace',
  sampled: 'whether Sentry keeps this trace',
  release: 'the site’s version',
  environment: 'set in the site’s options',
  transaction: 'where the trace began',
};
const CLAIMS: Record<string, string> = {
  iss: 'who issued it',
  sub: 'who it is about',
  aud: 'who it is for',
  jti: 'ID of the token',
  scope: 'what it allows',
  alg: 'how it is signed',
  kid: 'which key signed it',
};
const WORDS = new Set([
  'ts', 'time', 'timestamp', 'stamp', 'date', 'exp', 'iat', 'nbf', 'expires', 'expiry', 'expiration', 'created', 'updated',
  'modified', 'issued', 'since', 'until', 'start', 'started', 'end', 'ended', 'at', 'epoch', 'activity', 'seen', 'reset',
]);
const MARKS: Record<string, string> = {
  secure: 'only over HTTPS',
  httponly: 'scripts can’t read it',
  partitioned: 'kept apart for each site',
};
const known = new Map<string, boolean>();
let held = 0;

export function read(text: string, name = '', header = false): Read|null {
  return text && text.length <= LONGEST ? find(text, name, header, 0) : null;
}

export function sure(text: string, name = '', header = false): boolean {
  if (text.length < 6 || text.length > LONGEST) {
    return false;
  }
  const id = `${header ? 1 : 0}${name}\n${text}`;
  let out = known.get(id);
  if (out === undefined) {
    out = read(text, name, header) !== null;
    held += id.length;
    if (known.size > 2000 || held > 4_000_000) {
      known.clear();
      held = id.length;
    }
    known.set(id, out);
  }
  return out;
}

function find(text: string, name: string, header: boolean, deep: number): Read|null {
  return (header ? packed(text, name.toLowerCase()) : null) ?? timed(text, name) ?? made(text) ?? token(text, deep) ??
      layered(text, deep);
}

export function short(ms: number): string {
  const years = Math.round(ms / 31536000000);
  return ms >= 31536000000 ? `${years} year${years === 1 ? '' : 's'}` : far(ms).replace(/ minutes?$/, ' min').replace(/ seconds?$/, ' s');
}

function ago(ms: number): string {
  const by = ms - Date.now();
  return by > 0 ? `in ${short(by)}` : `${short(-by)} ago`;
}

function local(ms: number): string {
  const date = new Date(ms);
  const time = date.toLocaleTimeString('en-GB');
  return date.toDateString() === new Date().toDateString() ?
      time :
      `${date.toLocaleDateString('en-GB', {day: 'numeric', month: 'short', year: 'numeric'})}, ${time}`;
}

function asTime(ms: number, text: string, kind = 'Time'): Read {
  const date = new Date(ms);
  const rows = [
    {name: 'local', value: `${date.toLocaleDateString('en-GB', {weekday: 'short', day: 'numeric', month: 'short', year: 'numeric'})}, ${date.toLocaleTimeString('en-GB')}`},
    {name: 'UTC', value: date.toISOString()},
  ];
  return {kind, aside: ago(ms), rows, text: kind === 'Time' ? date.toISOString() : `${text}\n${date.toISOString()}`};
}

export function isTimeName(name: string): boolean {
  const words = name.replace(/([a-z])([A-Z])/g, '$1 $2').toLowerCase().split(/[^a-z]+/).filter(Boolean);
  return WORDS.has(words[words.length - 1] ?? '');
}

function timed(text: string, name: string): Read|null {
  if (/^(1[2-9]|2[01])\d{8}(\d{3})?$/.test(text)) {
    return isTimeName(name) ? asTime(Number(text) * (text.length === 10 ? 1000 : 1), text) : null;
  }
  if (/^(Mon|Tue|Wed|Thu|Fri|Sat|Sun), \d\d [A-Z][a-z]{2} \d{4} \d\d:\d\d:\d\d GMT$/.test(text) ||
      /^\d{4}-\d\d-\d\dT\d\d:\d\d(:\d\d(\.\d{1,9})?)?(Z|[+-]\d\d:?\d\d)$/.test(text)) {
    const ms = Date.parse(text);
    return isNaN(ms) ? null : asTime(ms, text);
  }
  return null;
}

function made(text: string): Read|null {
  const sane = (ms: number): boolean => ms > Date.UTC(2010, 0) && ms < Date.now() + 86400000;
  const uuid = /^([0-9a-f]{8})-([0-9a-f]{4})-([17])([0-9a-f]{3})-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.exec(text);
  if (uuid) {
    const ms = uuid[3] === '7' ? parseInt(uuid[1] + uuid[2], 16) :
                                 Number((BigInt(`0x${uuid[4]}${uuid[2]}${uuid[1]}`) - 0x01b21dd213814000n) / 10000n);
    return sane(ms) ? asTime(ms, text, `UUID v${uuid[3]}`) : null;
  }
  if (/^[0-7][0-9A-HJKMNP-TV-Z]{25}$/.test(text) && /\d/.test(text.slice(1)) && /[A-Z]/.test(text)) {
    const ms = [...text.slice(0, 10)].reduce((sum, one) => sum * 32 + '0123456789ABCDEFGHJKMNPQRSTVWXYZ'.indexOf(one), 0);
    return sane(ms) ? asTime(ms, text, 'ULID') : null;
  }
  return null;
}

function parse(text: string|null): unknown {
  try {
    return text === null ? undefined : JSON.parse(text);
  } catch {
    return undefined;
  }
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function token(text: string, deep: number): Read|null {
  const parts = text.replace(/^(Bearer|JWT|Token) +/i, '').split('.');
  if ((parts.length !== 3 && parts.length !== 5) || !/^ey[\w-]{8,}$/.test(parts[0]) ||
      !parts.every(one => /^[\w-]*$/.test(one))) {
    return null;
  }
  const header = parse(Layers.fromBase64(parts[0]));
  if (!isObject(header)) {
    return null;
  }
  const head = flatten(header, deep).map(row => ({...row, note: row.deep ? row.note : CLAIMS[row.name] ?? row.note}));
  if (parts.length === 5) {
    return typeof header.enc === 'string' ?
        {kind: 'JWE', aside: 'Encrypted', rows: head, text: JSON.stringify(header, null, 2)} :
        null;
  }
  const claims = parse(Layers.fromBase64(parts[1]));
  if (!isObject(claims)) {
    return null;
  }
  const rows = flatten(claims, deep).map(row => {
    const time = !row.deep && /^\d{9,11}(\.\d+)?$/.test(row.value) ? Number(row.value) * 1000 : NaN;
    if (isNaN(time) || !['exp', 'iat', 'nbf', 'auth_time'].includes(row.name)) {
      return {...row, note: row.deep ? row.note : CLAIMS[row.name] ?? row.note};
    }
    const past = time < Date.now();
    const word = row.name === 'exp' ? past ? 'expired' : 'expires' :
        row.name === 'nbf'          ? 'valid from' :
        row.name === 'iat'          ? 'issued' :
                                      'signed in';
    return {
      ...row,
      note: row.name === 'nbf' ? `valid from ${local(time)}, ${ago(time)}` : `${word} ${ago(time)}, ${local(time)}`,
      bad: row.name === 'exp' && past || row.name === 'nbf' && !past,
    };
  });
  return {
    kind: 'JWT',
    aside: 'Signature not checked',
    rows: [...rows, ...head],
    text: JSON.stringify({header, payload: claims}, null, 2),
  };
}

function layered(text: string, deep: number): Read|null {
  if (!Layers.mayOpen(text)) {
    return null;
  }
  const opened = Layers.open(text);
  const names = opened.layers.map(one => one.name).filter(one => one !== 'JSON text');
  if (!names.length && !opened.tree) {
    return null;
  }
  if (!opened.tree) {
    const letters = opened.text.match(/[\p{L}\d\s]/gu)?.length ?? 0;
    if (names.includes('Base64') && (letters < opened.text.length * 0.7 || text.length < 16 && !text.endsWith('='))) {
      return null;
    }
    return {kind: names.join(', '), aside: '', rows: [{name: '', value: opened.text.slice(0, 4000)}], text: opened.text};
  }
  const value = parse(opened.text);
  if (typeof value !== 'object' || value === null) {
    return null;
  }
  return {
    kind: [...names.filter(one => one !== 'Form'), names.includes('Form') ? 'Form' : 'JSON'].join(', '),
    aside: '',
    rows: flatten(value, deep),
    text: JSON.stringify(value, null, 2),
    json: opened.text,
  };
}

function flatten(value: object, deep: number): Row[] {
  const rows: Row[] = [];
  let over = 0;
  const add = (row: Row): void => {
    if (rows.length < MOST) {
      rows.push(row);
    } else {
      ++over;
    }
  };
  const visit = (one: unknown, name: string, at: number): void => {
    if (rows.length >= MOST) {
      ++over;
      return;
    }
    if (typeof one === 'object' && one !== null) {
      const list = Object.entries(one);
      const simple = Array.isArray(one) && one.every(item => typeof item !== 'object') && JSON.stringify(one).length < 200;
      if (simple || !list.length || at + deep >= DEEPEST) {
        add({name, value: simple && list.length ? one.join(', ') : JSON.stringify(one).slice(0, 2000), deep: at});
        return;
      }
      add({name, value: '', note: count(list.length), deep: at});
      for (const [key, item] of list) {
        visit(item, key, at + 1);
      }
      return;
    }
    const text = String(one);
    const inner = at + deep < DEEPEST && typeof one !== 'boolean' && text.length < 20000 ? find(text, name, false, deep + at + 1) :
                                                                                          null;
    if (inner && (inner.kind === 'Time' || /^U/.test(inner.kind) && inner.rows.length === 2)) {
      add({name, value: text, note: inner.aside + (inner.kind === 'Time' ? `, ${inner.rows[0].value}` : ''), deep: at});
    } else if (inner) {
      add({name, value: '', note: [inner.kind, inner.aside.toLowerCase()].filter(Boolean).join(', '), deep: at});
      for (const row of inner.rows) {
        add({...row, deep: at + 1 + (row.deep ?? 0)});
      }
    } else {
      add({name, value: text.slice(0, 2000), deep: at});
    }
  };
  for (const [key, item] of Object.entries(value)) {
    visit(item, key, 0);
  }
  if (over) {
    rows.push({name: '', value: '', note: `${count(over)} more`});
  }
  return rows;
}

function plain(text: string): string {
  try {
    return decodeURIComponent(text);
  } catch {
    return text;
  }
}

function pairs(text: string, by: RegExp): Array<[string, string]> {
  return text.split(by).map(one => one.trim()).filter(Boolean).slice(0, MOST).map(one => {
    const cut = one.indexOf('=');
    return cut < 0 ? [one, ''] : [one.slice(0, cut).trim(), one.slice(cut + 1).trim()];
  });
}

function table(kind: string, aside: string, rows: Row[], first = false): Read|null {
  return rows.length ? {kind, aside, rows, text: rows.map(row => row.value ? `${row.name}: ${row.value}` : row.name).join('\n'), first} :
                       null;
}

function many(list: unknown[], word: string): string {
  return `${count(list.length)} ${list.length === 1 ? word : word.replace(/y$/, 'ie') + 's'}`;
}

function packed(text: string, name: string): Read|null {
  switch (name) {
    case 'baggage': {
      const rows = pairs(text, /,/).filter(one => one[1]).map(([key, value]): Row => {
        const own = key.replace(/^sentry-/, '');
        return {name: own, value: plain(value.split(';')[0]), note: own !== key ? SENTRY[own] : undefined};
      });
      return table(/(^|,)\s*sentry-/.test(text) ? 'Sentry' : 'Baggage', many(rows, 'entry'), rows, true);
    }
    case 'sentry-trace': {
      const parts = /^([0-9a-f]{32})-([0-9a-f]{16})(?:-([01]))?$/.exec(text);
      return parts && table('Sentry', '', [
        {name: 'trace', value: parts[1], note: 'ID of the trace'},
        {name: 'span', value: parts[2], note: 'the step that made this request'},
        ...(parts[3] ? [{name: 'sampled', value: parts[3], note: parts[3] === '1' ? 'kept' : 'not kept'}] : []),
      ]);
    }
    case 'traceparent': {
      const parts = /^([0-9a-f]{2})-([0-9a-f]{32})-([0-9a-f]{16})-([0-9a-f]{2})$/.exec(text);
      return parts && table('Trace', '', [
        {name: 'version', value: parts[1]},
        {name: 'trace', value: parts[2], note: 'ID of the trace'},
        {name: 'parent', value: parts[3], note: 'the step that made this request'},
        {name: 'flags', value: parts[4], note: parseInt(parts[4], 16) & 1 ? 'recorded' : 'perhaps not recorded'},
      ]);
    }
    case 'cookie': {
      const rows = pairs(text, /;/).map(([key, value]) => ({name: key, value}));
      return rows.length > 1 ? table('Cookies', many(rows, 'cookie'), rows) : null;
    }
    case 'set-cookie': {
      if (text.includes('\n')) {
        return null;
      }
      const list = pairs(text, /;/);
      const rows = list.map(([key, value], at): Row => {
        const low = key.toLowerCase();
        const time = low === 'expires' ? Date.parse(value) : NaN;
        const note = !at                                         ? undefined :
            low === 'max-age' && /^-?\d+$/.test(value)            ? Number(value) > 0 ? `kept for ${short(Number(value) * 1000)}` : 'deleted at once' :
            !isNaN(time)                                         ? time > Date.now() ? `${ago(time)}` : 'in the past, deletes it' :
            low === 'samesite' && /^strict$/i.test(value)         ? 'sent only from the site itself' :
            low === 'samesite' && /^lax$/i.test(value)            ? 'from other sites only when a link is followed' :
            low === 'samesite' && /^none$/i.test(value)           ? 'sent from other sites too' :
                                                                   MARKS[low];
        return {name: key, value, note};
      });
      return rows.length > 1 ? table('Cookie', '', rows) : null;
    }
    case 'content-security-policy':
    case 'content-security-policy-report-only': {
      const rows = text.split(';').map(one => one.trim()).filter(Boolean).slice(0, MOST).map(one => {
        const cut = one.search(/\s/);
        return cut < 0 ? {name: one, value: ''} : {name: one.slice(0, cut), value: one.slice(cut).trim()};
      });
      return rows.length > 1 ? table('Policy', many(rows, 'rule'), rows) : null;
    }
    case 'cache-control': {
      const rows = pairs(text, /,/).map(([key, value]) => ({
                                          name: key,
                                          value,
                                          note: /^\d+$/.test(value) ? short(Number(value) * 1000) : undefined,
                                        }));
      return rows.length > 1 ? table('Cache', '', rows) : null;
    }
    case 'server-timing': {
      const rows = text.split(/,(?=(?:[^"]*"[^"]*")*[^"]*$)/).map(one => one.trim()).filter(Boolean).slice(0, MOST).map(one => {
        const [metric, ...rest] = one.split(';').map(part => part.trim());
        const all = new Map(rest.map(part => pairs(part, /\n/)[0]).filter(Boolean));
        const long = all.get('dur');
        return {name: metric, value: long ? `${long} ms` : '', note: all.get('desc')?.replace(/^"|"$/g, '')};
      });
      return table('Times', '', rows);
    }
  }
  return null;
}
