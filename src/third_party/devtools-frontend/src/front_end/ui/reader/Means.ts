import {bytes, count} from './Kit.js';
import {short} from './Decode.js';

type Say = string|((value: string, sent: boolean) => string);

const CACHE: Array<[RegExp, (found: RegExpExecArray, sent: boolean) => string]> = [
  [/(?:^|[\s,])no-store\b/i, () => 'not stored anywhere'],
  [/(?:^|[\s,])no-cache\b/i, (_, sent) => sent ? 'wants it checked with the server' : 'checked with the server before each use'],
  [/(?:^|[\s,])max-age=0\b/i, (_, sent) => sent ? 'wants it checked with the server' : 'old at once'],
  [/(?:^|[\s,])max-age="?(\d+)/i, (found, sent) => `${sent ? 'not older than' : 'kept for'} ${seconds(found[1])}`],
  [/(?:^|[\s,])s-maxage="?(\d+)/i, found => `in shared caches for ${seconds(found[1])}`],
  [/(?:^|[\s,])private\b/i, () => 'only in this browser'],
  [/(?:^|[\s,])immutable\b/i, () => 'never changes meanwhile'],
  [/(?:^|[\s,])stale-while-revalidate="?(\d+)/i, found => `old one used ${seconds(found[1])} longer while a new one loads`],
  [/(?:^|[\s,])stale-if-error="?(\d+)/i, found => `old one used ${seconds(found[1])} longer if the server fails`],
  [/(?:^|[\s,])no-transform\b/i, () => 'not to be changed on the way'],
];

const PACKS: Record<string, string> = {
  gzip: 'packed with gzip',
  br: 'packed with Brotli',
  zstd: 'packed with Zstandard',
  deflate: 'packed with zlib',
};

function seconds(text: string): string {
  return short(Number(text) * 1000);
}

function of(words: Record<string, string>): Say {
  return value => words[value.trim().toLowerCase()] ?? '';
}

const MEANS: Record<string, Say> = {
  'age': value => /^\d+$/.test(value) ? `in a cache for ${seconds(value)}` : '',
  'accept-ranges': of({bytes: 'parts of it can be asked for', none: 'only whole'}),
  'access-control-allow-credentials': of({true: 'with cookies too'}),
  'access-control-allow-origin': value => value === '*' ? 'any site may read it' : /^https?:/.test(value) ? 'only this site may read it' : '',
  'access-control-max-age': value => /^\d+$/.test(value) ? `the OPTIONS answer counts for ${seconds(value)}` : '',
  'alt-svc': value => {
    const age = /\bma=(\d+)/.exec(value);
    return value.trim() === 'clear' ? 'forget other ways to reach it' :
        /\bh3=/.test(value)         ? `HTTP/3 works too${age ? `, for ${seconds(age[1])}` : ''}` :
                                      '';
  },
  'cache-control': (value, sent) => {
    const all = CACHE.map(([test, say]) => {
                       const found = test.exec(value);
                       return found ? say(found, sent) : '';
                     }).filter(Boolean);
    return all[0] === 'not stored anywhere' ? all[0] : [...new Set(all)].join(', ');
  },
  'clear-site-data': value => {
    const words: Record<string, string> = {cache: 'cache', cookies: 'cookies', storage: 'storage'};
    const all = value.includes('"*"') ? ['everything'] : [...value.matchAll(/"(\w+)"/g)].map(one => words[one[1]] ?? '').filter(Boolean);
    return all.length ? `deletes the site’s ${all.join(', ')}`.replace('the site’s everything', 'everything of the site') : '';
  },
  'content-disposition': value => /^attachment/i.test(value) ? 'saved as a file' : /^inline/i.test(value) ? 'shown in the page' : '',
  'content-encoding': of(PACKS),
  'content-range': value => {
    const found = /^bytes (\d+)-(\d+)\/(\d+)$/.exec(value);
    return found ? `${bytes(Number(found[2]) - Number(found[1]) + 1)} of ${bytes(Number(found[3]))}` : '';
  },
  'cross-origin-embedder-policy': of({
    'require-corp': 'loads from other sites only what allows it',
    'credentialless': 'loads from other sites without cookies',
    'unsafe-none': 'loads from other sites as usual',
  }),
  'cross-origin-opener-policy': of({
    'same-origin': 'windows of other sites can’t reach this page',
    'same-origin-allow-popups': 'windows it opens can still reach it',
    'unsafe-none': 'windows of other sites can reach it',
  }),
  'cross-origin-resource-policy': of({
    'same-origin': 'only this origin may load it',
    'same-site': 'only this site may load it',
    'cross-origin': 'any site may load it',
  }),
  'dnt': of({1: 'asks not to be tracked'}),
  'etag': value => /^W\//.test(value) ? 'version, much the same counts as equal' : 'version of this file',
  'if-none-match': 'sent only if the version is another',
  'if-modified-since': 'sent only if it changed since',
  'origin-agent-cluster': of({'?1': 'runs apart from the site’s other origins'}),
  'priority': value => {
    const found = /\bu=([0-7])\b/.exec(value);
    return [found && `${found[1]} of 0 to 7, lower is sooner`, /(^|,)\s*i\b/.test(value) && 'usable while it arrives'].filter(Boolean).join(', ');
  },
  'range': value => {
    const found = /^bytes=(\d+)-(\d+)$/.exec(value);
    return found ? bytes(Number(found[2]) - Number(found[1]) + 1) : '';
  },
  'referrer-policy': of({
    'no-referrer': 'never says where the visitor came from',
    'origin': 'says only the origin, not the page',
    'origin-when-cross-origin': 'other origins see only the origin, not the page',
    'same-origin': 'other origins see nothing',
    'strict-origin': 'says only the origin, nothing over HTTP',
    'strict-origin-when-cross-origin': 'other origins see only the origin, nothing over HTTP',
    'unsafe-url': 'says the whole address to everyone',
  }),
  'retry-after': value => /^\d+$/.test(value) ? `try again in ${seconds(value)}` : '',
  'sec-fetch-site': of({
    'cross-site': 'asked by another site',
    'same-origin': 'asked by the same origin',
    'same-site': 'asked by the same site',
    'none': 'asked by the person',
  }),
  'sec-fetch-user': of({'?1': 'after a click or key'}),
  'sec-gpc': of({1: 'asks not to sell or share data'}),
  'sec-ch-ua-mobile': of({'?0': 'not a phone', '?1': 'a phone'}),
  'strict-transport-security': value => {
    const found = /max-age="?(\d+)/i.exec(value);
    return !found               ? '' :
        Number(found[1]) === 0 ? 'HTTPS is no longer forced' :
                                  `only over HTTPS for ${seconds(found[1])}${/includesubdomains/i.test(value) ? ', subdomains too' : ''}`;
  },
  'timing-allow-origin': value => value === '*' ? 'any site may see its timing' : '',
  'upgrade-insecure-requests': of({1: 'prefers HTTPS'}),
  'vary': value => value.trim() === '*' ? 'never answered from a cache' : `cached apart for each ${value.toLowerCase().split(',').map(one => one.trim()).filter(Boolean).slice(0, 3).join(', ')}${value.split(',').length > 3 ? ` and ${count(value.split(',').length - 3)} more` : ''}`,
  'x-content-type-options': of({nosniff: 'the browser doesn’t guess the type'}),
  'x-dns-prefetch-control': of({on: 'looks up linked addresses ahead', off: 'doesn’t look up linked addresses ahead'}),
  'x-frame-options': of({deny: 'no page may frame it', sameorigin: 'only its own origin may frame it'}),
  'x-robots-tag': value => /\bnone\b|\bnoindex\b/i.test(value) ? 'kept out of search engines' : '',
};

export function means(name: string, value: string, sent: boolean): string {
  const say = Object.hasOwn(MEANS, name.toLowerCase()) ? MEANS[name.toLowerCase()] : '';
  return typeof say === 'string' ? say : say(value, sent);
}
