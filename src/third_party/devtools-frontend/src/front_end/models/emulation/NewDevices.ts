type Size = [number, number];
type Cutout = Record<string, number|string>;

interface Extra {
  top?: number;
  cutout?: Cutout;
  open?: Size;
  type?: 'phone'|'tablet';
}

const IPHONE =
    'Mozilla/5.0 (iPhone; CPU iPhone OS 18_7 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.0 Mobile/15E148 Safari/604.1';
const IPAD =
    'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.0 Safari/605.1.15';
const ANDROID =
    'Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%s Mobile Safari/537.36';
const GREY = {r: 38, g: 38, b: 38};

function side([width, height]: Size, hinge?: Cutout): Record<string, unknown> {
  return hinge ? {
    width,
    height,
    hinge: {...hinge, contentColor: {...GREY, a: 0.2}, outlineColor: {...GREY, a: 0.7}},
  } :
                 {width, height};
}

function make(
    title: string, order: number, size: Size, density: number, agent: string,
    {top, cutout, open, type = 'phone'}: Extra = {}): Record<string, unknown>&{'user-agent': string} {
  const [width, height] = size;
  const apple = agent !== ANDROID;
  const low = apple ? 34 : 0;
  return {
    order,
    'show-by-default': true,
    ...(open ? {'foldable-screen': true} : {}),
    title,
    screen: {
      'device-pixel-ratio': density,
      vertical: side(size),
      horizontal: side([height, width]),
      ...(open ? {
        'vertical-spanned': side(open, {width: 0, height: open[1], x: Math.round(open[0] / 2), y: 0}),
        'horizontal-spanned': side([open[1], open[0]], {width: open[1], height: 0, x: 0, y: Math.round(open[0] / 2)}),
      } :
                 {}),
    },
    capabilities: ['touch', 'mobile'],
    'user-agent': agent,
    'user-agent-metadata': {
      platform: apple ? 'iOS' : 'Android',
      platformVersion: apple ? '27.0' : '16',
      architecture: '',
      model: apple ? (type === 'tablet' ? 'iPad' : 'iPhone') : title,
      mobile: true,
    },
    type,
    modes: [
      {
        title: 'default',
        orientation: 'vertical',
        ...(top ? {'safe-area-insets': {left: 0, top, right: 0, bottom: low}} : {}),
        ...(cutout ? {cutout} : {}),
      },
      {
        title: 'default',
        orientation: 'horizontal',
        ...(top ? {'safe-area-insets': {left: apple ? top : 0, top: 0, right: top, bottom: apple ? 21 : 0}} : {}),
      },
      ...(open ?
              [{title: 'spanned', orientation: 'vertical-spanned'}, {title: 'spanned', orientation: 'horizontal-spanned'}] :
              []),
    ],
  };
}

const pill = (width: number): Cutout =>
    ({shape: 'pill', x: Math.round((width - 125) / 2), y: 14, width: 125, height: 37, 'border-radius': 19});
const hole = (x: number, width: number, height: number, radius: number): Cutout =>
    ({shape: 'circle', x, y: 0, width, height, cx: Math.round(x + width / 2), cy: height / 2, radius});

const NEW = [
  make('iPhone 18 Pro', 1, [402, 874], 3, IPHONE, {top: 62, cutout: pill(402)}),
  make('iPhone 18 Pro Max', 2, [440, 956], 3, IPHONE, {top: 62, cutout: pill(440)}),
  make('iPhone 17', 3, [402, 874], 3, IPHONE, {top: 62, cutout: pill(402)}),
  make('iPhone Air', 4, [420, 912], 3, IPHONE, {top: 68, cutout: pill(420)}),
  make('iPhone 17e', 5, [390, 844], 3, IPHONE, {top: 47}),
  make('Pixel 11', 28, [412, 924], 2.625, ANDROID, {top: 58, cutout: hole(188, 37, 58, 14)}),
  make('Pixel 11 Pro', 28, [427, 952], 3, ANDROID, {top: 68, cutout: hole(195, 36, 68, 16)}),
  make('Pixel 11 Pro XL', 28, [448, 997], 3, ANDROID, {top: 66, cutout: hole(205, 38, 66, 16)}),
  make('iPhone Duo', 41, [466, 678], 3, IPHONE, {open: [626, 890]}),
  make('iPad mini 8.5', 42, [756, 1158], 2, IPAD, {type: 'tablet'}),
  make('iPad Air 11', 42, [820, 1180], 2, IPAD, {type: 'tablet'}),
  make('iPad Air 13', 42, [1024, 1366], 2, IPAD, {type: 'tablet'}),
  make('iPad Pro 11', 42, [834, 1210], 2, IPAD, {type: 'tablet'}),
];

const OLDER = new Set(['iPhone 16', 'iPhone 16 Pro Max', 'Pixel 9', 'Pixel 9 Pro', 'Pixel 10', 'iPad Mini']);

export function current(given: readonly object[]): object[] {
  return [
    ...NEW,
    ...given.map(one => 'title' in one && OLDER.has(String(one.title)) ? {...one, 'show-by-default': false} : one),
  ];
}
