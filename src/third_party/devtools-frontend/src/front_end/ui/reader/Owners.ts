export interface Known {
  name: RegExp;
  at: string;
  what?: string;
  lasts?: string;
  gone?: string;
  docs?: string;
  on?: RegExp;
  holds?: RegExp;
  shape?: RegExp;
  parts?: Array<[string, ''|'s'|'ms']>;
}

export interface Ask {
  host?: RegExp;
  path?: RegExp;
  query?: RegExp;
  body?: RegExp;
  name?: string;
  what: string;
  docs?: string;
  fields?: Record<string, string>;
}

export interface Owner {
  id: string;
  name: string;
  does?: string;
  logo?: string;
  docs?: string;
  hosts?: RegExp;
  keys?: Known[];
  asks?: Ask[];
}

const CLOUDFLARE = 'https://developers.cloudflare.com/fundamentals/reference/policies-compliances/cloudflare-cookies/';
const ENDPOINTS = 'https://developers.cloudflare.com/fundamentals/reference/cdn-cgi-endpoint/';
const ANALYTICS = 'https://support.google.com/analytics/answer/11397207';
const TAGS = 'https://developers.google.com/tag-platform/security/guides/csp';
const GOOGLE = 'https://policies.google.com/technologies/cookies';
const HUBSPOT =
    'https://knowledge.hubspot.com/privacy-and-consent/what-cookies-does-hubspot-set-in-a-visitor-s-browser';
const SHOPIFY = 'https://www.shopify.com/legal/cookies';
const INTERCOM = 'https://www.intercom.com/help/en/articles/2361922-intercom-messenger-cookies';
const CLARITY = 'https://learn.microsoft.com/en-us/clarity/setup-and-installation/clarity-cookies';
const AMPLITUDE = 'https://amplitude.com/docs/sdks/analytics/browser/cookies-and-consent-management';
const MIXPANEL = 'https://docs.mixpanel.com/docs/tracking-methods/sdks/javascript';
const META = 'https://developers.facebook.com/documentation/ads-commerce/conversions-api/parameters/fbp-and-fbc';
const DATADOG = 'https://docs.datadoghq.com/real_user_monitoring/reference/troubleshooting/';
const INTAKE = 'https://docs.datadoghq.com/real_user_monitoring/guide/proxy-rum-data/';
const AUTH0 = 'https://auth0.com/docs/manage-users/cookies/authentication-api-cookies';
const CLERK = 'https://clerk.com/docs/guides/how-clerk-works/overview';
const FIREBASE = 'https://firebase.google.com/docs/auth/web/auth-state-persistence';
const ONETRUST = 'https://developer.onetrust.com/onetrust/docs/javascript-api';
const COOKIEBOT = 'https://www.cookiebot.com/en/developer/';
const YOUTUBE = 'https://developers.google.com/youtube/player_parameters';
const REWARDFUL = 'https://developers.rewardful.com/javascript-api/overview';
const STRIPE = 'https://stripe.com/cookie-settings';
const STRIPE_GUIDE = 'https://docs.stripe.com/security/guide';
const ENVELOPES = 'https://develop.sentry.dev/sdk/foundations/envelopes/';
const POSTHOG = 'https://posthog.com/docs/libraries/js/persistence';
const POSTHOG_PROXY = 'https://posthog.com/docs/advanced/proxy/cloudflare';
const INSIGHTS_DOCS = 'https://vercel.com/docs/analytics';
const SPEED_DOCS = 'https://vercel.com/docs/speed-insights';

const INSIGHTS = {
  o: 'address of the page',
  sv: 'version of the script',
  sdkn: 'name of the SDK',
  sdkv: 'version of the SDK',
  r: 'page the visitor came from',
  dp: 'route the page belongs to',
  en: 'name of the event',
  ed: 'data sent with the event',
};

const SPEED = {
  speed: 'kind of connection',
  scriptVersion: 'version of the script',
  sdkName: 'name of the SDK',
  sdkVersion: 'version of the SDK',
  metrics: 'what was measured',
  href: 'address of the page',
  route: 'route the page belongs to',
  navigationType: 'how the page was opened',
};

const CAPTURE = {
  api_key: 'token of the project',
  token: 'token of the project',
  event: 'name of the event',
  distinct_id: 'ID of the visitor',
};

export const OWNERS: Owner[] = [
  {
    id: 'cloudflare',
    name: 'Cloudflare',
    does: 'Delivers and protects the site',
    logo: 'cloudflare',
    docs: CLOUDFLARE,
    hosts: /(^|\.)(cloudflareinsights\.com|cloudflare\.com)$/,
    keys: [
      {name: /^__cf_bm$/, at: 'cookie', what: 'Tells people from bots', lasts: '30 minutes without a visit', docs: CLOUDFLARE},
      {
        name: /^cf_clearance$/,
        at: 'cookie',
        what: 'Proof that a challenge was passed',
        lasts: 'as long as the site sets',
        gone: 'The visitor can be challenged again.',
        docs: 'https://developers.cloudflare.com/cloudflare-challenges/concepts/clearance/',
      },
      {name: /^__cflb$/, at: 'cookie', what: 'Keeps the visitor on the same server', lasts: 'seconds to 24 hours', docs: CLOUDFLARE},
      {name: /^__cfseq$/, at: 'cookie', what: 'Belongs to the bot products', docs: CLOUDFLARE},
      {name: /^__cfruid$/, at: 'cookie', what: 'Used for rate limits', docs: CLOUDFLARE},
      {
        name: /^_cfuvid$/,
        at: 'cookie',
        what: 'Tells visitors with the same IP address apart for rate limits',
        gone: 'The visitor is likely counted together with others on the same IP address.',
        docs: CLOUDFLARE,
      },
      {
        name: /^__cfwaitingroom/,
        at: 'cookie',
        what: 'Place in the waiting room',
        lasts: '5 minutes, renewed while waiting',
        gone: 'While the room is queueing, the page can’t be visited without it.',
        docs: 'https://developers.cloudflare.com/waiting-room/reference/waiting-room-cookie/',
      },
      {name: /^cf_(ob_info|use_ob)$/, at: 'cookie', what: 'Serves the page from the Always Online copy', lasts: '30 seconds', docs: CLOUDFLARE},
      {name: /^cf_chl_rc_(i|ni|m)$/, at: 'cookie', what: 'Finds faults in the browser, for Cloudflare itself', docs: CLOUDFLARE},
    ],
    asks: [
      {path: /^\/cdn-cgi\/rum$/, name: 'Cloudflare Web Analytics', what: 'Sends how fast the page was', docs: ENDPOINTS},
      {path: /^\/cdn-cgi\/challenge-platform\//, what: 'Checks whether the visitor is a bot', docs: ENDPOINTS},
      {path: /^\/cdn-cgi\/image\//, what: 'Resizes and converts a picture', docs: ENDPOINTS},
      {path: /^\/cdn-cgi\/trace$/, what: 'Answers with details of the connection to Cloudflare', docs: ENDPOINTS},
      {path: /^\/cdn-cgi\/l\/email-protection/, what: 'Hides e-mail addresses from harvesters', docs: ENDPOINTS},
      {
        host: /(^|\.)challenges\.cloudflare\.com$/,
        what: 'Turnstile or a challenge, checks whether the visitor is a bot',
        docs: 'https://developers.cloudflare.com/turnstile/get-started/client-side-rendering/',
      },
      {
        host: /(^|\.)cloudflareinsights\.com$/,
        name: 'Cloudflare Web Analytics',
        what: 'Measures how fast the page was',
        docs: 'https://developers.cloudflare.com/web-analytics/faq/',
      },
    ],
  },
  {
    id: 'googleanalytics',
    name: 'Google Analytics',
    does: 'Measures visits',
    logo: 'googleanalytics',
    docs: ANALYTICS,
    hosts: /(^|\.)google-analytics\.com$/,
    keys: [
      {
        name: /^_ga$/,
        at: 'cookie',
        what: 'Tells visitors apart',
        lasts: '2 years',
        docs: ANALYTICS,
        shape: /^GA\d\.\d+\.(\d+\.(\d{10}))$/,
        parts: [['Client ID', ''], ['First visit', 's']],
      },
      {name: /^_ga_[A-Z0-9]{5,}$/, at: 'cookie', what: 'State of the session', lasts: '2 years', docs: ANALYTICS},
    ],
    asks: [
      {
        host: /(^|\.)google-analytics\.com$/,
        path: /\/mp\/collect$/,
        what: 'Sends events',
        docs: 'https://developers.google.com/analytics/devguides/collection/protocol/ga4/reference',
      },
      {host: /(^|\.)google-analytics\.com$/, what: 'Measures visits', docs: TAGS},
    ],
  },
  {
    id: 'googletagmanager',
    name: 'Google Tag Manager',
    does: 'Loads Google’s and other tags',
    logo: 'googletagmanager',
    docs: TAGS,
    hosts: /(^|\.)googletagmanager\.com$/,
  },
  {
    id: 'googleads',
    name: 'Google Ads',
    does: 'Shows and measures ads',
    logo: 'googleads',
    docs: GOOGLE,
    hosts: /(^|\.)(doubleclick\.net|googleadservices\.com|googlesyndication\.com)$/,
    keys: [
      {name: /^_gcl_[a-z]{2}$/, at: 'cookie', what: 'Counts what visitors do after an ad', lasts: '90 days', docs: GOOGLE},
      {name: /^_gac_/, at: 'cookie', what: 'Measures visits that came from ads', lasts: '90 days', docs: GOOGLE},
      {name: /^__gads$/, at: 'cookie', what: 'Ads from Google on this site', lasts: '13 months', docs: GOOGLE},
      {name: /^IDE$/, at: 'cookie', on: /(^|\.)doubleclick\.net$/, what: 'Shows and measures ads', lasts: '13 months in Europe, 24 elsewhere', docs: GOOGLE},
      {name: /^DSID$/, at: 'cookie', on: /(^|\.)doubleclick\.net$/, what: 'Recognises a signed-in visitor for ads', lasts: '2 weeks', docs: GOOGLE},
    ],
  },
  {
    id: 'google',
    name: 'Google',
    does: 'Google’s own pages',
    logo: 'google',
    docs: GOOGLE,
    keys: [
      {name: /^NID$/, at: 'cookie', on: /(^|\.)google\.[a-z.]+$/, what: 'Remembers settings and ads on Google', lasts: '6 months after the last use', docs: GOOGLE},
      {name: /^SOCS$/, at: 'cookie', on: /(^|\.)(google\.[a-z.]+|youtube\.com)$/, what: 'The visitor’s cookie choices', lasts: '13 months', docs: GOOGLE},
    ],
  },
  {
    id: 'youtube',
    name: 'YouTube',
    does: 'Shows videos',
    logo: 'youtube',
    docs: YOUTUBE,
    hosts: /(^|\.)(youtube\.com|youtube-nocookie\.com)$/,
    asks: [
      {host: /(^|\.)youtube(-nocookie)?\.com$/, path: /^\/embed\//, what: 'Shows a video in the page', docs: YOUTUBE},
      {
        host: /(^|\.)youtube\.com$/,
        path: /^\/iframe_api$/,
        what: 'Loads the script that controls videos in the page',
        docs: 'https://developers.google.com/youtube/iframe_api_reference',
      },
    ],
  },
  {
    id: 'rewardful',
    name: 'Rewardful',
    does: 'Counts customers who came through a recommendation',
    docs: REWARDFUL,
    hosts: /(^|\.)(wdfl\.co|rewardful\.com)$/,
    keys: [{name: /^rewardful\.referral$/, at: 'cookie', what: 'The recommendation the visitor came through', docs: REWARDFUL}],
    asks: [{host: /^r\.wdfl\.co$/, path: /^\/rw\.js$/, what: 'Loads the script', docs: REWARDFUL}],
  },
  {
    id: 'profitwell',
    name: 'ProfitWell',
    hosts: /(^|\.)profitwell\.com$/,
  },
  {
    id: 'meta',
    name: 'Meta',
    does: 'Facebook and Instagram',
    logo: 'meta',
    docs: META,
    hosts: /(^|\.)facebook\.(com|net)$/,
    keys: [
      {
        name: /^_fbp$/,
        at: 'cookie',
        what: 'Tells browsers apart',
        docs: META,
        shape: /^fb\.\d+\.(\d{13})\.(\d+)/,
        parts: [['Made', 'ms'], ['Browser ID', '']],
      },
      {
        name: /^_fbc$/,
        at: 'cookie',
        what: 'The ad that was clicked',
        lasts: '90 days',
        docs: META,
        shape: /^fb\.\d+\.(\d{13})\.(.+)$/,
        parts: [['Made', 'ms'], ['Click ID', '']],
      },
    ],
  },
  {
    id: 'posthog',
    name: 'PostHog',
    does: 'Measures visits and use',
    logo: 'posthog',
    docs: POSTHOG,
    hosts: /(^|\.)posthog\.com$/,
    keys: [
      {
        name: /^ph_phc_\w+_posthog$/,
        at: 'cookie local session',
        what: 'The visitor’s ID and session',
        lasts: '365 days as a cookie',
        docs: POSTHOG,
      },
    ],
    asks: [
      {
        host: /(^|\.)posthog\.com$/,
        path: /^\/(i\/v0\/e|e|batch)\/?$/,
        what: 'Sends events',
        docs: 'https://posthog.com/docs/api/capture',
        fields: CAPTURE,
      },
      {host: /(^|\.)posthog\.com$/, path: /^\/(static|array)\//, what: 'Loads the scripts', docs: POSTHOG_PROXY},
      {path: /\/array\/phc_\w+\//, what: 'Loads the scripts through the site’s own address', docs: POSTHOG_PROXY},
      {
        path: /\/(i\/v0\/e|e|batch)\/?$/,
        body: /"(api_key|token)"\s*:\s*"phc_\w{20,}"/,
        what: 'Sends events through the site’s own address',
        docs: POSTHOG_PROXY,
        fields: CAPTURE,
      },
    ],
  },
  {
    id: 'sentry',
    name: 'Sentry',
    does: 'Collects errors and how fast pages are',
    logo: 'sentry',
    docs: 'https://docs.sentry.io/platforms/javascript/',
    hosts: /(^|\.)(sentry\.io|sentry-cdn\.com)$/,
    keys: [
      {
        name: /^sentryReplaySession$/,
        at: 'session',
        what: 'The recorded session',
        lasts: '15 minutes without use, 60 at most',
        docs: 'https://docs.sentry.io/platforms/javascript/session-replay/understanding-sessions/',
      },
    ],
    asks: [
      {
        path: /\/api\/\d+\/envelope\/$/,
        query: /(^|&)sentry_key=[0-9a-f]{32}(&|$)/,
        what: 'Sends errors, timings or recordings',
        docs: ENVELOPES,
        fields: {
          sentry_key: 'public key of the project',
          sentry_version: 'version of the protocol',
          sentry_client: 'SDK and its version',
        },
      },
      {
        body: /^\{[^\n]*"dsn"\s*:\s*"https:\/\/[0-9a-f]{32}(:[0-9a-f]+)?@[^"/]+\/(\w+\/)*\d+"[^\n]*\}\n/,
        what: 'Sends errors, timings or recordings through the site’s own address',
        docs: 'https://docs.sentry.io/platforms/javascript/troubleshooting/',
      },
    ],
  },
  {
    id: 'vercel',
    name: 'Vercel',
    does: 'Hosts the site',
    logo: 'vercel',
    docs: 'https://vercel.com/docs/skew-protection',
    hosts: /(^|\.)(vercel-insights\.com|vercel-scripts\.com)$/,
    keys: [
      {
        name: /^__vdpl$/,
        at: 'cookie',
        what: 'Keeps the page on the version it began with',
        docs: 'https://vercel.com/docs/skew-protection',
      },
    ],
    asks: [
      {path: /^\/_vercel\/insights\/view$/, name: 'Vercel Web Analytics', what: 'Counts a page view', docs: INSIGHTS_DOCS, fields: INSIGHTS},
      {path: /^\/_vercel\/insights\/event$/, name: 'Vercel Web Analytics', what: 'Counts an event', docs: INSIGHTS_DOCS, fields: INSIGHTS},
      {path: /^\/_vercel\/insights\/(script\.js|session|identify|group)$/, name: 'Vercel Web Analytics', what: 'Measures visits', docs: INSIGHTS_DOCS},
      {
        path: /^\/_vercel\/speed-insights\/(vitals|script\.js)$/,
        name: 'Vercel Speed Insights',
        what: 'Measures how fast the page was',
        docs: SPEED_DOCS,
        fields: SPEED,
      },
      {
        host: /^vitals\.vercel-insights\.com$/,
        name: 'Vercel Speed Insights',
        what: 'Measures how fast the page was',
        docs: SPEED_DOCS,
        fields: SPEED,
      },
    ],
  },
  {
    id: 'stripe',
    name: 'Stripe',
    does: 'Takes payments',
    logo: 'stripe',
    docs: STRIPE,
    hosts: /(^|\.)stripe\.(com|network)$/,
    keys: [
      {name: /^__stripe_(mid|sid)$/, at: 'cookie', what: 'Spots fraud in payments', docs: STRIPE},
      {name: /^__stripe_orig_props$/, at: 'cookie', docs: STRIPE},
    ],
    asks: [
      {host: /(^|\.)js\.stripe\.com$/, what: 'Loads Stripe’s script and forms', docs: STRIPE_GUIDE},
      {host: /^api\.stripe\.com$/, what: 'Talks to Stripe’s service', docs: STRIPE_GUIDE},
    ],
  },
  {
    id: 'clerk',
    name: 'Clerk',
    does: 'Signs people in',
    logo: 'clerk',
    docs: CLERK,
    hosts: /(^|\.)clerk\.(accounts\.dev|com)$/,
    keys: [
      {
        name: /^__session(_\w+)?$/,
        at: 'cookie',
        holds: /"iss":"https:\/\/(clerk\.|[\w-]+\.clerk\.accounts\.dev)/,
        what: 'The signed-in session',
        lasts: '60 seconds, renewed while in use',
        docs: CLERK,
      },
      {name: /^__client_uat(_\w+)?$/, at: 'cookie', docs: CLERK},
      {name: /^__clerk_db_jwt(_\w+)?$/, at: 'cookie local', what: 'The session while developing', docs: CLERK},
    ],
  },
  {
    id: 'auth0',
    name: 'Auth0',
    does: 'Signs people in',
    logo: 'auth0',
    docs: AUTH0,
    hosts: /(^|\.)auth0\.com$/,
    keys: [
      {name: /^auth0(_compat)?$/, at: 'cookie', what: 'The signed-in session', docs: AUTH0},
      {name: /^auth0-mf(a-v2)?(_compat)?$/, at: 'cookie', what: 'Trust in this device for the second step', docs: AUTH0},
      {name: /^@@auth0spajs@@/, at: 'local session'},
    ],
  },
  {
    id: 'supabase',
    name: 'Supabase',
    does: 'Database and sign-in',
    logo: 'supabase',
    docs: 'https://supabase.com/docs/guides/auth/sessions',
    hosts: /(^|\.)supabase\.(co|com)$/,
    keys: [
      {
        name: /^sb-[a-z0-9-]+-auth-token(\.\d+)?$/,
        at: 'cookie local session',
        what: 'The signed-in session, an access and a refresh token',
        docs: 'https://supabase.com/docs/guides/auth/server-side/advanced-guide',
      },
    ],
  },
  {
    id: 'firebase',
    name: 'Firebase',
    does: 'Database, sign-in and hosting',
    logo: 'firebase',
    docs: FIREBASE,
    keys: [
      {name: /^firebaseLocalStorageDb$/, at: 'db', what: 'Who is signed in', docs: FIREBASE},
      {name: /^firebase:authUser:/, at: 'local session', what: 'Who is signed in', docs: FIREBASE},
      {name: /^firebase-installations-database$/, at: 'db'},
    ],
  },
  {
    id: 'shopify',
    name: 'Shopify',
    does: 'Runs the shop',
    logo: 'shopify',
    docs: SHOPIFY,
    hosts: /(^|\.)(shopify\.com|myshopify\.com)$/,
    keys: [
      {name: /^_shopify_essential$/, at: 'cookie', what: 'Session and checkout of the shop', lasts: '1 year', docs: SHOPIFY},
      {name: /^_shopify_analytics$/, at: 'cookie', what: 'Measures visits to the shop', lasts: '1 year', docs: SHOPIFY},
      {name: /^_shopify_marketing$/, at: 'cookie', what: 'Marketing data of the shop', lasts: '1 year', docs: SHOPIFY},
      {name: /^_shopify_cmp$/, at: 'cookie', what: 'The visitor’s cookie choices', lasts: '1 year', docs: SHOPIFY},
      {name: /^_shopify_clearance$/, at: 'cookie', what: 'Proof that a security check was passed', lasts: '15 minutes', docs: SHOPIFY},
      {name: /^_shopify_test$/, at: 'cookie', what: 'Tries whether cookies work', lasts: '1 minute', docs: SHOPIFY},
      {name: /^_shopify_[st]$/, at: 'cookie', what: 'Measures visits to the shop', docs: SHOPIFY},
    ],
  },
  {
    id: 'hubspot',
    name: 'HubSpot',
    does: 'Marketing, forms and chat',
    logo: 'hubspot',
    docs: HUBSPOT,
    hosts: /(^|\.)hubspot\.(com|net)$/,
    keys: [
      {
        name: /^__hstc$/,
        at: 'cookie',
        what: 'Follows the visitor’s visits',
        lasts: '6 months',
        docs: HUBSPOT,
        shape: /^\d+\.([0-9a-f]{32})\.(\d{13})\.(\d{13})\.(\d{13})\.(\d+)$/,
        parts: [['Visitor', ''], ['First visit', 'ms'], ['Last visit', 'ms'], ['This visit', 'ms'], ['Sessions', '']],
      },
      {name: /^hubspotutk$/, at: 'cookie', what: 'Who the visitor is, sent along with forms', lasts: '6 months', docs: HUBSPOT},
      {name: /^__hssc$/, at: 'cookie', what: 'Keeps track of the session', lasts: '30 minutes', docs: HUBSPOT},
      {
        name: /^__hssrc$/,
        at: 'cookie',
        what: 'Notices whether the browser was restarted',
        lasts: 'until the browser closes',
        gone: 'The next visit counts as a new session.',
        docs: HUBSPOT,
      },
      {name: /^__hs_(opt_out|do_not_track|cookie_cat_pref)$/, at: 'cookie', what: 'The visitor’s cookie choices', lasts: '6 months', docs: HUBSPOT},
      {name: /^__hs_initial_opt_in$/, at: 'cookie', what: 'Keeps the cookie banner from always showing', lasts: '7 days', docs: HUBSPOT},
      {name: /^hs-messages-is-open$/, at: 'cookie', what: 'Whether the chat is open', lasts: '30 minutes', docs: HUBSPOT},
      {name: /^hs-messages-hide-welcome-message$/, at: 'cookie', what: 'Keeps the chat’s greeting away', lasts: '1 day', docs: HUBSPOT},
    ],
  },
  {
    id: 'intercom',
    name: 'Intercom',
    does: 'Chat with the company',
    logo: 'intercom',
    docs: INTERCOM,
    hosts: /(^|\.)(intercom\.(io|com)|intercomcdn\.(com|eu))$/,
    keys: [
      {name: /^intercom-id-\w+$/, at: 'cookie', what: 'Tells anonymous visitors apart', docs: INTERCOM},
      {name: /^intercom-session-\w+$/, at: 'cookie', what: 'Opens the visitor’s conversations', lasts: '1 week', docs: INTERCOM},
      {name: /^intercom-device-id-\w+$/, at: 'cookie', what: 'Tells devices apart', lasts: '270 days', docs: INTERCOM},
    ],
  },
  {
    id: 'hotjar',
    name: 'Hotjar',
    logo: 'hotjar',
    hosts: /(^|\.)hotjar\.(com|io)$/,
    keys: [{name: /^_hj[A-Z]\w+$/, at: 'cookie local session'}],
  },
  {
    id: 'clarity',
    name: 'Microsoft Clarity',
    does: 'Records how pages are used',
    docs: CLARITY,
    hosts: /(^|\.)clarity\.ms$/,
    keys: [
      {name: /^_clck$/, at: 'cookie', what: 'The visitor’s ID on this site', docs: CLARITY},
      {name: /^_clsk$/, at: 'cookie', what: 'Joins page views into one recording', docs: CLARITY},
      {name: /^CLID$/, at: 'cookie', on: /(^|\.)clarity\.ms$/, what: 'First time Clarity saw this visitor on any site', docs: CLARITY},
    ],
  },
  {
    id: 'segment',
    name: 'Segment',
    hosts: /(^|\.)segment\.(io|com)$/,
    keys: [{name: /^ajs_(anonymous_id|user_id|user_traits|group_id|group_properties)$/, at: 'cookie local'}],
  },
  {
    id: 'amplitude',
    name: 'Amplitude',
    does: 'Measures use',
    docs: AMPLITUDE,
    hosts: /(^|\.)amplitude\.com$/,
    keys: [
      {name: /^AMP_MKTG_[0-9a-f]{10}$/, at: 'cookie local session', what: 'The campaign the visitor came from', lasts: '365 days', docs: AMPLITUDE},
      {name: /^AMP_[0-9a-f]{10}$/, at: 'cookie local session', what: 'The visitor’s ID and session', lasts: '365 days', docs: AMPLITUDE},
      {name: /^AMP_(TEST|TLDTEST)$/, at: 'cookie', what: 'Tries whether cookies work', docs: AMPLITUDE},
      {name: /^AMP_unsent_\w+$/, at: 'local', what: 'Events still to be sent', docs: AMPLITUDE},
    ],
    asks: [
      {
        host: /^api2?\.(eu\.)?amplitude\.com$/,
        path: /^\/(2\/httpapi|batch)$/,
        what: 'Sends events',
        docs: 'https://amplitude.com/docs/apis/analytics/http-v2',
      },
    ],
  },
  {
    id: 'mixpanel',
    name: 'Mixpanel',
    does: 'Measures use',
    logo: 'mixpanel',
    docs: MIXPANEL,
    hosts: /(^|\.)(mixpanel\.com|mxpnl\.com)$/,
    keys: [
      {name: /^mp_[0-9a-f]{32}_mixpanel$/, at: 'cookie local', what: 'The visitor’s ID and properties', lasts: '365 days', docs: MIXPANEL},
      {name: /^__mp_opt_in_out_[0-9a-f]{32}$/, at: 'cookie local', what: 'Whether the visitor allows measuring', docs: MIXPANEL},
    ],
    asks: [{host: /^api(-\w+)?\.mixpanel\.com$/, path: /^\/track\/?$/, what: 'Sends events', docs: MIXPANEL}],
  },
  {
    id: 'datadog',
    name: 'Datadog',
    does: 'Collects errors and how fast pages are',
    logo: 'datadog',
    docs: DATADOG,
    hosts: /^(.+\.)?(browser-intake-([a-z0-9]+-)?datadoghq\.(com|eu)|datadoghq-browser-agent\.com|datadoghq\.(com|eu))$/,
    keys: [
      {name: /^_dd_s(_v2)?$/, at: 'cookie local', what: 'Joins page views into one session', lasts: '15 minutes without use', docs: DATADOG},
      {name: /^dd_(site|cookie)_test_/, at: 'cookie', what: 'Tries whether cookies work', docs: DATADOG},
    ],
    asks: [
      {
        host: /(^|\.)browser-intake-([a-z0-9]+-)?datadoghq\.(com|eu)$/,
        path: /^\/api\/v2\/rum$/,
        what: 'Sends errors and timings',
        docs: INTAKE,
      },
      {
        host: /(^|\.)browser-intake-([a-z0-9]+-)?datadoghq\.(com|eu)$/,
        path: /^\/api\/v2\/replay$/,
        what: 'Sends a recording of the session',
        docs: INTAKE,
      },
      {
        query: /(^|&)ddforward=%2Fapi%2Fv2%2F/,
        what: 'Sends data through the site’s own address',
        docs: INTAKE,
        fields: {ddforward: 'path and parameters meant for Datadog'},
      },
    ],
  },
  {
    id: 'onetrust',
    name: 'OneTrust',
    does: 'Asks for cookie choices',
    docs: ONETRUST,
    hosts: /(^|\.)(onetrust\.com|cookielaw\.org)$/,
    keys: [
      {
        name: /^OptanonAlertBoxClosed$/,
        at: 'cookie',
        what: 'Whether the cookie banner was answered',
        gone: 'The banner can come back.',
        docs: ONETRUST,
      },
      {name: /^OptanonConsent$/, at: 'cookie'},
    ],
  },
  {
    id: 'cookiebot',
    name: 'Cookiebot',
    does: 'Asks for cookie choices',
    docs: COOKIEBOT,
    hosts: /(^|\.)cookiebot\.(com|eu)$/,
    keys: [
      {
        name: /^CookieConsent$/,
        at: 'cookie',
        holds: /stamp:.*necessary:(true|false)/,
        what: 'The visitor’s cookie choices',
        docs: COOKIEBOT,
      },
    ],
  },
  {
    id: 'googleapis',
    name: 'Google APIs',
    logo: 'google',
    docs: 'https://developers.google.com/apis-explorer',
    hosts: /(^|\.)googleapis\.com$/,
  },
  {
    id: 'firebasedatabase',
    name: 'Firebase Realtime Database',
    does: 'Keeps and syncs data',
    logo: 'firebase',
    docs: 'https://firebase.google.com/docs/database/rest/start',
    hosts: /(^|\.)firebaseio\.com$/,
  },
  {
    id: 'newrelic',
    name: 'New Relic',
    does: 'Measures how fast the page is and collects errors',
    logo: 'newrelic',
    docs: 'https://docs.newrelic.com/docs/new-relic-solutions/get-started/networks/',
    hosts: /(^|\.)nr-data\.net$/,
  },
  {
    id: 'bugsnag',
    name: 'Bugsnag',
    does: 'Collects errors',
    docs: 'https://docs.bugsnag.com/',
    hosts: /(^|\.)bugsnag\.com$/,
  },
  {
    id: 'rollbar',
    name: 'Rollbar',
    does: 'Collects errors',
    docs: 'https://docs.rollbar.com/',
    hosts: /(^|\.)rollbar\.com$/,
  },
  {
    id: 'fullstory',
    name: 'FullStory',
    does: 'Records how visitors use the page',
    docs: 'https://help.fullstory.com/',
    hosts: /(^|\.)fullstory\.com$/,
  },
  {
    id: 'plausible',
    name: 'Plausible Analytics',
    does: 'Counts visits',
    logo: 'plausibleanalytics',
    docs: 'https://plausible.io/docs',
    hosts: /(^|\.)plausible\.io$/,
  },
  {
    id: 'umami',
    name: 'Umami',
    does: 'Counts visits',
    logo: 'umami',
    docs: 'https://umami.is/docs',
    hosts: /(^|\.)umami\.is$/,
  },
  {
    id: 'heap',
    name: 'Heap',
    does: 'Measures how visitors use the page',
    docs: 'https://developers.heap.io/',
    hosts: /(^|\.)heapanalytics\.com$/,
  },
  {
    id: 'paypal',
    name: 'PayPal',
    does: 'Takes payments',
    logo: 'paypal',
    docs: 'https://developer.paypal.com/',
    hosts: /(^|\.)paypal\.com$/,
  },
  {
    id: 'braintree',
    name: 'Braintree',
    does: 'Takes payments',
    logo: 'braintree',
    docs: 'https://developer.paypal.com/braintree/docs/',
    hosts: /(^|\.)braintreegateway\.com$/,
  },
  {
    id: 'adyen',
    name: 'Adyen',
    does: 'Takes payments',
    logo: 'adyen',
    docs: 'https://docs.adyen.com/',
    hosts: /(^|\.)adyen\.com$/,
  },
  {
    id: 'klarna',
    name: 'Klarna',
    does: 'Takes payments',
    logo: 'klarna',
    docs: 'https://docs.klarna.com/',
    hosts: /(^|\.)klarna\.com$/,
  },
  {
    id: 'okta',
    name: 'Okta',
    does: 'Signs people in',
    logo: 'okta',
    docs: 'https://developer.okta.com/docs/',
    hosts: /(^|\.)okta\.com$/,
  },
  {
    id: 'amazonaws',
    name: 'Amazon Web Services',
    docs: 'https://docs.aws.amazon.com/general/latest/gr/rande.html',
    hosts: /(^|\.)amazonaws\.com$/,
  },
  {
    id: 'linkedin',
    name: 'LinkedIn',
    docs: 'https://www.linkedin.com/help/lms/',
    hosts: /(^|\.)linkedin\.com$/,
  },
  {
    id: 'tiktok',
    name: 'TikTok',
    logo: 'tiktok',
    docs: 'https://ads.tiktok.com/help/',
    hosts: /(^|\.)tiktok\.com$/,
  },
  {
    id: 'criteo',
    name: 'Criteo',
    does: 'Shows and measures ads',
    docs: 'https://www.criteo.com/privacy/',
    hosts: /(^|\.)criteo\.com$/,
  },
  {
    id: 'taboola',
    name: 'Taboola',
    does: 'Shows and measures ads',
    docs: 'https://developers.taboola.com/',
    hosts: /(^|\.)taboola\.com$/,
  },
  {
    id: 'outbrain',
    name: 'Outbrain',
    does: 'Shows and measures ads',
    docs: 'https://www.outbrain.com/privacy/',
    hosts: /(^|\.)outbrain\.com$/,
  },
  {
    id: 'usercentrics',
    name: 'Usercentrics',
    does: 'Asks for consent to cookies',
    docs: 'https://docs.usercentrics.com/',
    hosts: /(^|\.)usercentrics\.eu$/,
  },
  {
    id: 'didomi',
    name: 'Didomi',
    does: 'Asks for consent to cookies',
    docs: 'https://developers.didomi.io/',
    hosts: /(^|\.)didomi\.io$/,
  },
  {
    id: 'hcaptcha',
    name: 'hCaptcha',
    does: 'Checks whether the visitor is a bot',
    docs: 'https://docs.hcaptcha.com/',
    hosts: /(^|\.)hcaptcha\.com$/,
  },
  {
    id: 'zendesk',
    name: 'Zendesk',
    logo: 'zendesk',
    docs: 'https://developer.zendesk.com/',
    hosts: /(^|\.)zendesk\.com$/,
  },
  {
    id: 'crisp',
    name: 'Crisp',
    does: 'Shows a chat',
    docs: 'https://docs.crisp.chat/',
    hosts: /(^|\.)crisp\.chat$/,
  },
  {
    id: 'klaviyo',
    name: 'Klaviyo',
    docs: 'https://developers.klaviyo.com/',
    hosts: /(^|\.)klaviyo\.com$/,
  },
  {
    id: 'launchdarkly',
    name: 'LaunchDarkly',
    does: 'Turns features on and off',
    docs: 'https://docs.launchdarkly.com/',
    hosts: /(^|\.)launchdarkly\.com$/,
  },
  {
    id: 'optimizely',
    name: 'Optimizely',
    docs: 'https://docs.developers.optimizely.com/',
    hosts: /(^|\.)optimizely\.com$/,
  },
  {
    id: 'growthbook',
    name: 'GrowthBook',
    does: 'Turns features on and off',
    docs: 'https://docs.growthbook.io/',
    hosts: /(^|\.)growthbook\.io$/,
  },
  {
    id: 'algolia',
    name: 'Algolia',
    does: 'Searches the site',
    logo: 'algolia',
    docs: 'https://www.algolia.com/doc/rest-api/search/',
    hosts: /(^|\.)(algolia\.net|algolianet\.com)$/,
  },
  {
    id: 'mapbox',
    name: 'Mapbox',
    does: 'Shows maps',
    logo: 'mapbox',
    docs: 'https://docs.mapbox.com/api/',
    hosts: /(^|\.)mapbox\.com$/,
  },
  {
    id: 'pusher',
    name: 'Pusher',
    logo: 'pusher',
    docs: 'https://pusher.com/docs/',
    hosts: /(^|\.)pusher\.com$/,
  },
  {
    id: 'cloudinary',
    name: 'Cloudinary',
    does: 'Serves pictures and videos',
    logo: 'cloudinary',
    docs: 'https://cloudinary.com/documentation',
    hosts: /(^|\.)cloudinary\.com$/,
  },
  {
    id: 'imgix',
    name: 'Imgix',
    does: 'Serves pictures',
    docs: 'https://docs.imgix.com/',
    hosts: /(^|\.)imgix\.net$/,
  },
  {
    id: 'mux',
    name: 'Mux',
    does: 'Serves videos',
    docs: 'https://docs.mux.com/',
    hosts: /(^|\.)mux\.com$/,
  },
  {
    id: 'jsdelivr',
    name: 'jsDelivr',
    does: 'Serves files of open source projects',
    logo: 'jsdelivr',
    docs: 'https://www.jsdelivr.com/documentation',
    hosts: /(^|\.)jsdelivr\.net$/,
  },
  {
    id: 'adobefonts',
    name: 'Adobe Fonts',
    does: 'Serves fonts',
    docs: 'https://fonts.adobe.com/',
    hosts: /(^|\.)typekit\.net$/,
  },
  {
    id: 'gravatar',
    name: 'Gravatar',
    does: 'Serves profile pictures',
    logo: 'gravatar',
    docs: 'https://docs.gravatar.com/',
    hosts: /(^|\.)gravatar\.com$/,
  },
];
