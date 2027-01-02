export interface Crumb {
  name: string;
  value: string;
  domain: string;
  path: string;
  expires?: number;
  secure: boolean;
  httpOnly: boolean;
  sameSite?: string;
  partition?: string;
}

const SITE = 'the request comes from another site';

export function refused(reason: string, one: Partial<Crumb> = {}, url = ''): string {
  const host = hostOf(url);
  switch (reason) {
    case 'SecureOnly':
      return 'It is marked Secure, but the answer came over http.';
    case 'SameSiteStrict':
    case 'SchemefulSameSiteStrict':
      return `It is SameSite=Strict, and ${SITE}. To allow that: SameSite=None; Secure.`;
    case 'SameSiteLax':
    case 'SchemefulSameSiteLax':
      return `It is SameSite=Lax, and ${SITE}. To allow that: SameSite=None; Secure.`;
    case 'SameSiteUnspecifiedTreatedAsLax':
    case 'SchemefulSameSiteUnspecifiedTreatedAsLax':
      return `It names no SameSite, which counts as Lax, and ${SITE}. To allow that: SameSite=None; Secure.`;
    case 'SameSiteNoneInsecure':
      return 'SameSite=None needs Secure as well.';
    case 'UserPreferences':
      return 'Cookies from other sites are off in the settings.';
    case 'ThirdPartyPhaseout':
      return 'Cookies from other sites are blocked.';
    case 'SyntaxError':
      return 'The line is not written as a cookie.';
    case 'SchemeNotSupported':
      return 'Only http and https addresses can set cookies.';
    case 'OverwriteSecure':
      return 'There is a Secure cookie with this name, and only https may replace it.';
    case 'InvalidDomain':
      return `Domain=${one.domain || '?'} does not fit ${host || 'the address that sent it'}. It has to be that host or one above it.`;
    case 'InvalidPrefix':
      return one.name?.toLowerCase().startsWith('__host-') ?
          'A name with __Host- needs Secure, Path=/ and no Domain.' :
          'A name with __Secure- needs Secure.';
    case 'NameValuePairExceedsMaxSize':
      return 'Name and value together are over 4,096 bytes.';
    case 'DisallowedCharacter':
      return 'There is a character in it that cookies may not have.';
    case 'NoCookieContent':
      return 'It has neither a name nor a value.';
  }
  return 'The browser gives no reason.';
}

export function kept(reason: string, one: Partial<Crumb> = {}, url = ''): string {
  switch (reason) {
    case 'SecureOnly':
      return 'It is marked Secure, and this request is not https.';
    case 'NotOnPath':
      return `Its path is ${one.path || '?'}, this request goes to ${pathOf(url)}.`;
    case 'DomainMismatch':
      return `It belongs to ${one.domain || 'another host'}${one.domain?.startsWith('.') ? '' : ' alone'}, this request goes to ${hostOf(url)}.`;
    case 'PortMismatch':
      return 'It belongs to another port.';
    case 'SchemeMismatch':
      return 'It belongs to the other of http and https.';
    case 'AnonymousContext':
      return 'This request was made without cookies.';
    case 'SameSiteStrict':
    case 'SchemefulSameSiteStrict':
      return `It is SameSite=Strict, and ${SITE}.`;
    case 'SameSiteLax':
    case 'SchemefulSameSiteLax':
      return `It is SameSite=Lax, and ${SITE}.`;
    case 'SameSiteUnspecifiedTreatedAsLax':
    case 'SchemefulSameSiteUnspecifiedTreatedAsLax':
      return `It names no SameSite, which counts as Lax, and ${SITE}.`;
  }
  return refused(reason, one, url);
}

export function wouldRefuse(one: Crumb, url: string): string|null {
  const secure = /^https:/.test(url);
  const host = hostOf(url);
  const local = host === 'localhost' || host.endsWith('.localhost') || host === '127.0.0.1' || host === '[::1]';
  if (!one.name && !one.value) {
    return refused('NoCookieContent', one, url);
  }
  const odd = /[\x00-\x08\x0a-\x1f\x7f;]/.exec(one.value) ?? /[\x00-\x1f\x7f;=]/.exec(one.name);
  if (odd) {
    const name = odd[0] === ';' ? 'A semicolon' : odd[0] === '=' ? 'An equals sign' : odd[0] === '\n' ? 'A line break' :
                                                                                                        'A control character';
    return `${name} can not be part of a cookie's ${/[;\x00-\x08\x0a-\x1f\x7f]/.test(one.value) ? 'value' : 'name'}. URL-encoded it can.`;
  }
  if (new TextEncoder().encode(one.name + one.value).length > 4096) {
    return refused('NameValuePairExceedsMaxSize', one, url);
  }
  if (one.sameSite === 'None' && !one.secure) {
    return refused('SameSiteNoneInsecure', one, url);
  }
  const low = one.name.toLowerCase();
  if ((low.startsWith('__host-') && (!one.secure || one.path !== '/' || one.domain.startsWith('.'))) ||
      (low.startsWith('__secure-') && !one.secure)) {
    return refused('InvalidPrefix', one, url);
  }
  if (one.partition && !one.secure) {
    return 'A partitioned cookie needs Secure.';
  }
  if (one.secure && !secure && !local) {
    return refused('SecureOnly', one, url).replace('the answer came over http', 'this site is on http');
  }
  if (!one.path.startsWith('/')) {
    return 'The path has to begin with a slash.';
  }
  const domain = one.domain.replace(/^\./, '');
  if (domain && host !== domain && !host.endsWith('.' + domain)) {
    return refused('InvalidDomain', {...one, domain}, url);
  }
  if (one.expires !== undefined && one.expires < Date.now()) {
    return 'The time it ends is in the past, so the browser throws it away at once.';
  }
  if (one.domain.startsWith('.') && !domain.includes('.')) {
    return `${domain} is open to everybody, no cookie can be set for all of it.`;
  }
  return null;
}

function hostOf(url: string): string {
  try {
    return new URL(url).hostname;
  } catch {
    return '';
  }
}

function pathOf(url: string): string {
  try {
    return new URL(url).pathname;
  } catch {
    return '';
  }
}
