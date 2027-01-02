import type * as SDK from '../../core/sdk/sdk.js';
import * as IssuesManager from '../../models/issues_manager/issues_manager.js';
import * as Reading from '../../ui/reader/reader.js';

export interface Cause {
  text: string;
  line?: string;
  see?: SDK.NetworkRequest.NetworkRequest;
  seeName?: string;
  quiet?: boolean;
}

const ALLOW = 'Access-Control-Allow-';

function cors(request: SDK.NetworkRequest.NetworkRequest): Cause|null {
  const status = request.corsErrorStatus();
  if (!status) {
    return null;
  }
  const origin = originOf(request);
  const value = status.failedParameter;
  const first = request.preflightRequest();
  const asked = status.corsError.startsWith('Preflight') || status.corsError.endsWith('PreflightResponse');
  const where = asked ? 'the answer to the OPTIONS request the browser sent first' : 'the answer';
  const see = asked && first ? {see: first, seeName: 'Show the OPTIONS request'} : {};
  const say = (text: string, line?: string): Cause => ({text, line, ...see});
  const kind: string = status.corsError.replace(/^Preflight/, '');
  const cookies = request.includedRequestCookies().length > 0 || request.requestHeaderValue('cookie') !== undefined;
  switch (kind) {
    case 'MissingAllowOriginHeader':
      return say(`The page at ${origin} may not read this: ${ALLOW}Origin is missing in ${where}. The server has to send:`,
                 `${ALLOW}Origin: ${origin}`);
    case 'AllowOriginMismatch':
      return say(`The page at ${origin} may not read this: in ${where}, ${ALLOW}Origin is ${value}. It has to be:`,
                 `${ALLOW}Origin: ${origin}`);
    case 'MultipleAllowOriginValues':
      return say(`${ALLOW}Origin has several values in ${where} (${value}). Only one is allowed:`,
                 `${ALLOW}Origin: ${origin}`);
    case 'InvalidAllowOriginValue':
      return say(`${ALLOW}Origin is “${value}” in ${where}, which is no origin. It has to be:`,
                 `${ALLOW}Origin: ${origin}`);
    case 'WildcardOriginNotAllowed':
      return say(`${ALLOW}Origin is * in ${where}, which doesn't count for a request with credentials. It has to be:`,
                 `${ALLOW}Origin: ${origin}`);
    case 'InvalidAllowCredentials':
      return say(`The request ${cookies ? 'was sent with cookies' : 'asked for credentials'}, and ${ALLOW}Credentials is ${
                     value ? `“${value}”` : 'missing'} in ${where}. It has to be:`,
                 `${ALLOW}Credentials: true`);
    case 'InvalidStatus':
      return say(`Before this request the browser asks with OPTIONS, and the answer to that was ${
          first?.statusCode || value || 'an error'}. It has to be 200 to 299.`);
    case 'DisallowedRedirect':
      return say('Before this request the browser asks with OPTIONS, and that was redirected, which is not allowed.');
    case 'MethodDisallowedByPreflightResponse':
      return say(`The server doesn't allow ${value || request.requestMethod} from other origins. The answer to OPTIONS has to name it:`,
                 `${ALLOW}Methods: ${value || request.requestMethod}`);
    case 'HeaderDisallowedByPreflightResponse':
      return say(`The server doesn't allow the header ${value} from other origins. The answer to OPTIONS has to name it:`,
                 `${ALLOW}Headers: ${value}`);
    case 'InvalidAllowMethodsPreflightResponse':
      return say(`${ALLOW}Methods can't be read in ${where}: ${value}`);
    case 'InvalidAllowHeadersPreflightResponse':
      return say(`${ALLOW}Headers can't be read in ${where}: ${value}`);
    case 'DisallowedByMode':
      return say('The page asked with mode “same-origin”, and this is another origin.');
    case 'CorsDisabledScheme':
      return say(`Other origins can only be asked over http and https, not ${value || request.scheme}.`);
    case 'RedirectContainsCredentials':
      return say('It was redirected to an address with a user name or password in it, which is not allowed.');
    case 'NoCorsRedirectModeNotFollow':
      return say('With mode “no-cors” redirects have to be followed.');
    case 'InsecureLocalNetwork':
    case 'InvalidLocalNetworkAccess':
    case 'LocalNetworkAccessPermissionDenied':
      return say('A page from the internet may not ask a device in the local network, unless the person allowed it.');
  }
  return say('The answer may not be read from another origin.');
}

const BLOCKED: Record<string, string> = {
  'csp': 'The Content-Security-Policy of the page forbids it.',
  'mixed-content': 'The page is https and this is http, so the browser did not load it.',
  'origin': 'The page may not load from this origin.',
  'inspector': 'It is blocked in the developer tools.',
  'integrity': 'What came is not what the integrity attribute says.',
  'subresource-filter': 'The browser blocks it as an ad.',
  'content-type': 'It has the wrong Content-Type, and X-Content-Type-Options: nosniff says to take that seriously.',
  'coep-frame-resource-needs-coep-header':
      'The page has Cross-Origin-Embedder-Policy, so a framed page needs the same header.',
  'coop-sandboxed-iframe-cannot-navigate-to-coop-page': 'A sandboxed frame may not open a page with Cross-Origin-Opener-Policy.',
  'corp-not-same-origin': 'Cross-Origin-Resource-Policy: same-origin keeps other origins out.',
  'corp-not-same-site': 'Cross-Origin-Resource-Policy: same-site keeps other sites out.',
};

const NET: Record<string, string> = {
  NAME_NOT_RESOLVED: 'There is no address for %h.',
  CONNECTION_REFUSED: 'Nothing answers at %h:%p.',
  CONNECTION_RESET: '%h broke the connection off.',
  CONNECTION_CLOSED: '%h closed the connection.',
  CONNECTION_TIMED_OUT: '%h did not answer in time.',
  TIMED_OUT: 'It took too long.',
  ADDRESS_UNREACHABLE: '%h can not be reached.',
  INTERNET_DISCONNECTED: 'There is no network, or it is switched off here in the tools.',
  EMPTY_RESPONSE: '%h closed the connection without an answer.',
  ABORTED: 'The page cancelled it, or went on to another page.',
  SSL_PROTOCOL_ERROR: '%h does not speak https at port %p.',
  CERT_AUTHORITY_INVALID: 'The certificate of %h comes from nobody the browser knows.',
  CERT_COMMON_NAME_INVALID: 'The certificate is for another name than %h.',
  CERT_DATE_INVALID: 'The certificate of %h has run out, or the clock of this computer is wrong.',
  TOO_MANY_REDIRECTS: 'It was redirected in a circle.',
  BLOCKED_BY_CLIENT: 'The browser blocked it, for example as an ad.',
  BLOCKED_BY_RESPONSE: 'A header of the answer keeps this page out.',
  INSUFFICIENT_RESOURCES: 'The page asks for too much at once.',
  HTTP2_PROTOCOL_ERROR: '%h made a mistake in HTTP/2.',
  QUIC_PROTOCOL_ERROR: 'The connection over HTTP/3 broke.',
  INCOMPLETE_CHUNKED_ENCODING: 'The answer stopped in the middle.',
  CONTENT_LENGTH_MISMATCH: 'The answer is shorter than its Content-Length.',
  INVALID_URL: 'The address is not valid.',
  UNSAFE_PORT: 'The browser does not connect to port %p.',
  CACHE_MISS: 'It is not in the cache, and the page asked for the cache only.',
  FILE_NOT_FOUND: 'There is no such file.',
};

function originOf(request: SDK.NetworkRequest.NetworkRequest): string {
  const header = request.requestHeaderValue('origin');
  if (header) {
    return header;
  }
  try {
    return new URL(request.documentURL).origin;
  } catch {
    return 'this origin';
  }
}

function policy(request: SDK.NetworkRequest.NetworkRequest): Cause|null {
  const url = request.url();
  for (const issue of IssuesManager.IssuesManager.IssuesManager.instance().issues()) {
    if (issue instanceof IssuesManager.ContentSecurityPolicyIssue.ContentSecurityPolicyIssue) {
      const details = issue.details();
      if (details.blockedURL && !details.isReportOnly && (details.blockedURL === url || url.startsWith(details.blockedURL))) {
        return {
          text: `The Content-Security-Policy of the page forbids it: ${details.violatedDirective} does not name ${new URL(url).origin}. It needs:`,
          line: `${details.violatedDirective} ${new URL(url).origin}`,
        };
      }
    }
  }
  return null;
}

export function causes(request: SDK.NetworkRequest.NetworkRequest): Cause[] {
  const out: Cause[] = [];
  const error = /net::ERR_(\w+)/.exec(request.localizedFailDescription ?? '')?.[1] ?? '';
  const blocked = request.blockedReason();
  const status = cors(request);
  if (status) {
    out.push(status);
  } else if (blocked) {
    out.push((blocked === 'csp' ? policy(request) : null) ??
             {text: BLOCKED[blocked] ?? `A header of the answer keeps this page out (${blocked}).`});
  } else if (request.canceled && request.statusCode > 0 && request.statusCode < 400 && request.mimeType === 'text/event-stream') {
    out.push({text: 'The page closed the stream.', quiet: true});
  } else if (request.failed || request.canceled) {
    const url = request.parsedURL;
    const port = url.port || (request.scheme === 'https' || request.scheme === 'wss' ? '443' : '80');
    const text = request.canceled && (!error || error === 'ABORTED') ? NET['ABORTED'] : NET[error];
    out.push({
      text: text ? text.replaceAll('%h', url.host).replaceAll('%p', port) :
                   `It failed${request.localizedFailDescription ? `: ${request.localizedFailDescription}` : ''}.`,
    });
  }
  const angry = request.statusCode === 401 || request.statusCode === 403;
  const usual = new Set(['DomainMismatch', 'AnonymousContext', ...(angry ? [] : ['NotOnPath'])]);
  const missing = request.blockedRequestCookies().filter(one => !one.blockedReasons.every(reason => usual.has(reason)));
  if (missing.length) {
    const names = missing.map(({cookie, blockedReasons}) => `${cookie.name()}: ${
                                  Reading.Cookies.kept(blockedReasons[0], crumb(cookie), request.url())}`);
    out.push({
      text: `${missing.length === 1 ? 'A cookie was not sent.' : `${missing.length} cookies were not sent.`} ${names.slice(0, 3).join(' ')}`,
      quiet: !angry,
    });
  }
  const refused = request.blockedResponseCookies();
  if (refused.length) {
    const names = refused.slice(0, 3).map(one => `${one.cookie?.name() ?? one.cookieLine.split('=')[0]}: ${
                                              Reading.Cookies.refused(one.blockedReasons[0], one.cookie ? crumb(one.cookie) : {name: one.cookieLine.split('=')[0], domain: /domain=([^;]+)/i.exec(one.cookieLine)?.[1]}, request.url())}`);
    out.push({text: `${refused.length === 1 ? 'A cookie was refused.' : `${refused.length} cookies were refused.`} ${names.join(' ')}`});
  }
  const type = request.resourceType().name();
  if (request.statusCode < 400 && request.finished && !request.failed && request.mimeType) {
    if (type === 'script' && request.mimeType === 'text/html') {
      out.push({text: 'A script was expected and a page came, often the error page of the server.'});
    } else if (type === 'stylesheet' && request.mimeType !== 'text/css') {
      out.push({text: `A style sheet was expected, and the Content-Type is ${request.mimeType}. The browser doesn't use it, it has to be:`, line: 'Content-Type: text/css'});
    }
  }
  const cache = request.getResponseCacheStorageCacheName();
  if (request.fetchedViaServiceWorker) {
    const source = request.serviceWorkerResponseSource();
    const time = request.getResponseRetrievalTime();
    out.push({
      text: source === 'cache-storage' ?
          `Answered by the service worker from its cache${cache ? ` “${cache}”` : ''}${
              time ? `, kept since ${Reading.Kit.around(time.getTime())}` : ''}. The server was not asked.` :
          source === 'network'           ? 'The service worker asked the server.' :
          source === 'http-cache'        ? 'The service worker took it from the browser\'s cache.' :
                                           'Answered by the service worker itself.',
      quiet: true,
    });
  }
  const redirect = request.redirectDestination();
  if (redirect) {
    out.push({text: `Redirected to ${redirect.url()}`, see: redirect, seeName: 'Show it', quiet: true});
  }
  return out;
}

export function crumb(cookie: SDK.Cookie.Cookie): Reading.Cookies.Crumb {
  return {
    name: cookie.name(),
    value: cookie.value(),
    domain: cookie.domain() ?? '',
    path: cookie.path() ?? '',
    secure: cookie.secure(),
    httpOnly: cookie.httpOnly(),
    sameSite: cookie.sameSite(),
  };
}

export interface Span {
  name: string;
  from: number;
  long: number;
  inner?: Span[];
}

export function course(request: SDK.NetworkRequest.NetworkRequest): Span[] {
  const timing = request.timing;
  const begun = request.issueTime() > 0 ? request.issueTime() : request.startTime;
  if (begun < 0 || request.endTime < 0) {
    return [];
  }
  const out: Span[] = [];
  const add = (name: string, from: number, to: number, inner?: Span[]): void => {
    if (to - from > 0.05) {
      out.push({name, from, long: to - from, inner});
    }
  };
  const end = (request.endTime - begun) * 1000;
  if (!timing) {
    const answer = request.responseReceivedTime > 0 ? (request.responseReceivedTime - begun) * 1000 : end;
    add('Waiting for the answer', 0, answer);
    add('Download', answer, end);
    return out;
  }
  const zero = (timing.requestTime - begun) * 1000;
  const at = (time: number): number => zero + time;
  const firsts = [timing.proxyStart, timing.dnsStart, timing.connectStart, timing.sendStart].filter(time => time >= 0);
  add('Waiting to begin', 0, at(Math.min(...firsts, timing.receiveHeadersEnd)));
  if (timing.workerStart >= 0) {
    add('Service worker', at(timing.workerStart), at(timing.workerRespondWithSettled >= 0 ? timing.workerRespondWithSettled : timing.workerReady));
  }
  if (timing.proxyStart >= 0) {
    add('Proxy', at(timing.proxyStart), at(timing.proxyEnd));
  }
  if (timing.dnsStart >= 0) {
    add('Looking up the address', at(timing.dnsStart), at(timing.dnsEnd));
  }
  if (timing.connectStart >= 0) {
    add('Connecting', at(timing.connectStart), at(timing.connectEnd), timing.sslStart >= 0 ? [{name: 'of that, encryption', from: at(timing.sslStart), long: timing.sslEnd - timing.sslStart}] : undefined);
  }
  if (timing.sendStart >= 0) {
    add('Sending', at(timing.sendStart), at(timing.sendEnd));
  }
  add('Waiting for the server', at(timing.sendEnd), at(timing.receiveHeadersStart >= 0 ? timing.receiveHeadersStart : timing.receiveHeadersEnd));
  add('Download', at(timing.receiveHeadersStart >= 0 ? timing.receiveHeadersStart : timing.receiveHeadersEnd), end);
  return out;
}
