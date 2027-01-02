export const enum Kind {
  GONE = -1,
  SAME = 0,
  NEW = 1,
}

export interface Part {
  kind: Kind;
  from: number;
  to: number;
}

export interface Spread {
  lines: string[];
  nodes: Array<Element|null>;
}

const STEP = '  ';
const SHORT = 100;
const MOST = 1400;
const NO_CLOSE = new Set([
  'area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta', 'param', 'source', 'track', 'wbr',
]);
const AS_IT_IS = new Set(['pre', 'script', 'style', 'textarea', 'xmp', 'plaintext']);

const indent = (text: string): number => text.length - text.trimStart().length;

function tag(element: Element): string {
  let text = `<${element.localName}`;
  for (const {name, value} of element.attributes) {
    text += value ? ` ${name}="${value.replaceAll('&', '&amp;').replaceAll('"', '&quot;').replaceAll('\n', ' ')}"` :
                    ` ${name}`;
  }
  return text + '>';
}

const clean = (text: string): string => text.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replace(/\s+/g, ' ').trim();

export function spread(page: Document): Spread {
  const lines: string[] = [];
  const nodes: Array<Element|null> = [];
  const say = (deep: number, text: string, node: Element|null): void => {
    lines.push(STEP.repeat(deep) + text);
    nodes.push(node);
  };
  const walk = (node: Node, deep: number): void => {
    if (node.nodeType === Node.TEXT_NODE) {
      const text = clean(node.nodeValue ?? '');
      if (text) {
        say(deep, text, node.parentElement);
      }
      return;
    }
    if (node.nodeType === Node.COMMENT_NODE) {
      for (const line of `<!--${node.nodeValue}-->`.split('\n')) {
        say(deep, line.trim(), node.parentElement);
      }
      return;
    }
    if (!(node instanceof Element)) {
      return;
    }
    const name = node.localName;
    const begin = tag(node);
    if (NO_CLOSE.has(name)) {
      say(deep, begin, node);
      return;
    }
    const end = `</${name}>`;
    const inside = node instanceof HTMLTemplateElement ? node.content : node;
    if (AS_IT_IS.has(name)) {
      const text = node.textContent ?? '';
      const own = text.replace(/^\s*\n|\s+$/g, '').split('\n');
      if (own.length < 2 && begin.length + own[0].length < SHORT) {
        say(deep, begin + own[0].trim() + end, node);
        return;
      }
      say(deep, begin, node);
      const least = Math.min(...own.filter(line => line.trim()).slice(0, 2000).map(indent));
      for (const line of own) {
        if (line.trim()) {
          say(deep + 1, line.slice(Number.isFinite(least) ? least : 0).trimEnd(), node);
        }
      }
      say(deep, end, node);
      return;
    }
    if (!inside.firstElementChild) {
      const text = [...inside.childNodes].every(one => one.nodeType === Node.TEXT_NODE) ? clean(inside.textContent ?? '') :
                                                                                         null;
      if (text !== null && begin.length + text.length < SHORT) {
        say(deep, begin + text + end, node);
        return;
      }
    }
    say(deep, begin, node);
    for (const child of inside.childNodes) {
      walk(child, deep + 1);
    }
    say(deep, end, node);
  };
  if (page.doctype) {
    say(0, `<!DOCTYPE ${page.doctype.name}>`, null);
  }
  walk(page.documentElement, 0);
  return {lines, nodes};
}

export function compare(before: string[], after: string[]): Part[] {
  const ids = new Map<string, number>();
  const number = (line: string): number => {
    const text = line.trim();
    let id = ids.get(text);
    if (id === undefined) {
      id = ids.size;
      ids.set(text, id);
    }
    return id;
  };
  const a = Int32Array.from(before, number);
  const b = Int32Array.from(after, number);
  const pairs: Array<[number, number, number]> = [];
  const same = (at: number, to: number, long: number): void => {
    const last = pairs.at(-1);
    if (last && last[0] + last[2] === at && last[1] + last[2] === to) {
      last[2] += long;
    } else if (long) {
      pairs.push([at, to, long]);
    }
  };
  const work: Array<[number, number, number, number]|[number, number, number]> = [[0, a.length, 0, b.length]];
  while (work.length) {
    const next = work.pop();
    if (!next) {
      break;
    }
    if (next.length === 3) {
      same(...next);
      continue;
    }
    let [low, high, left, right] = next;
    let head = 0;
    while (low + head < high && left + head < right && a[low + head] === b[left + head]) {
      ++head;
    }
    same(low, left, head);
    low += head;
    left += head;
    let tail = 0;
    while (high - tail > low && right - tail > left && a[high - tail - 1] === b[right - tail - 1]) {
      ++tail;
    }
    high -= tail;
    right -= tail;
    if (tail) {
      work.push([high, right, tail]);
    }
    if (low === high || left === right) {
      continue;
    }
    const held = anchors(a, b, low, high, left, right);
    if (!held.length) {
      const found = shortest(a, b, low, high, left, right);
      for (const [x, y, long] of found) {
        same(x, y, long);
      }
      continue;
    }
    let [stopA, stopB] = [high, right];
    for (let index = held.length - 1; index >= 0; --index) {
      const [x, y] = held[index];
      work.push([x + 1, stopA, y + 1, stopB], [x, y, 1]);
      [stopA, stopB] = [x, y];
    }
    work.push([low, stopA, left, stopB]);
  }
  return parts(pairs, before, after);
}

function anchors(a: Int32Array, b: Int32Array, low: number, high: number, left: number,
                 right: number): Array<[number, number]> {
  const seen = new Map<number, [number, number, number]>();
  for (let at = low; at < high; ++at) {
    const have = seen.get(a[at]);
    if (have) {
      have[1]++;
    } else {
      seen.set(a[at], [at, 1, 0]);
    }
  }
  const once: Array<[number, number]> = [];
  for (let at = left; at < right; ++at) {
    const have = seen.get(b[at]);
    if (have) {
      have[2]++;
    }
  }
  for (let at = left; at < right; ++at) {
    const have = seen.get(b[at]);
    if (have?.[1] === 1 && have[2] === 1) {
      once.push([have[0], at]);
    }
  }
  const tops: number[] = [];
  const back = new Int32Array(once.length).fill(-1);
  for (let index = 0; index < once.length; ++index) {
    let from = 0;
    let to = tops.length;
    while (from < to) {
      const middle = (from + to) >> 1;
      if (once[tops[middle]][0] < once[index][0]) {
        from = middle + 1;
      } else {
        to = middle;
      }
    }
    back[index] = from ? tops[from - 1] : -1;
    tops[from] = index;
  }
  const out: Array<[number, number]> = [];
  for (let index = tops.at(-1) ?? -1; index >= 0; index = back[index]) {
    out.push(once[index]);
  }
  return out.reverse();
}

function shortest(a: Int32Array, b: Int32Array, low: number, high: number, left: number,
                  right: number): Array<[number, number, number]> {
  const [long, wide] = [high - low, right - left];
  const most = Math.min(MOST, long + wide);
  const middle = most + 1;
  const line = new Int32Array(2 * most + 3);
  const trace: Int32Array[] = [];
  for (let turn = 0; turn <= most; ++turn) {
    trace.push(line.slice(middle - turn - 1, middle + turn + 2));
    for (let way = -turn; way <= turn; way += 2) {
      let x = way === -turn || (way !== turn && line[middle + way - 1] < line[middle + way + 1]) ?
          line[middle + way + 1] :
          line[middle + way - 1] + 1;
      let y = x - way;
      while (x < long && y < wide && a[low + x] === b[left + y]) {
        ++x;
        ++y;
      }
      line[middle + way] = x;
      if (x >= long && y >= wide) {
        const out: Array<[number, number, number]> = [];
        for (let step = turn; step >= 0; --step) {
          const old = trace[step];
          const at = (one: number): number => old[one + step + 1];
          const across = x - y;
          const down = across === -step || (across !== step && at(across - 1) < at(across + 1));
          const from = down ? across + 1 : across - 1;
          const fromX = step ? at(from) : 0;
          const fromY = step ? fromX - from : 0;
          const startX = step ? (down ? fromX : fromX + 1) : 0;
          if (x > startX) {
            out.push([low + startX, left + y - (x - startX), x - startX]);
          }
          [x, y] = [fromX, fromY];
        }
        return out.reverse();
      }
    }
  }
  return [];
}

function slide(part: Part, lines: string[], low: number, high: number): number {
  const text = (at: number): string => lines[at].trim();
  let best = 0;
  let least = Infinity;
  const weigh = (by: number): void => {
    const first = lines[part.from + by];
    const cost = indent(first) * 2 + (first.trimStart().startsWith('</') ? 1 : 0);
    if (cost < least) {
      least = cost;
      best = by;
    }
  };
  weigh(0);
  for (let by = -1; part.from + by >= low && text(part.from + by) === text(part.to + by); --by) {
    weigh(by);
  }
  for (let by = 1; part.to + by <= high && text(part.from + by - 1) === text(part.to + by - 1); ++by) {
    weigh(by);
  }
  return best;
}

function parts(pairs: Array<[number, number, number]>, before: string[], after: string[]): Part[] {
  const out: Part[] = [];
  const all: Array<[number, number, number]> = [...pairs, [before.length, after.length, 0]];
  for (let index = 1; index < all.length; ++index) {
    const [last, next] = [all[index - 1], all[index]];
    const gone = {kind: Kind.GONE, from: last[0] + last[2], to: next[0]};
    const come = {kind: Kind.NEW, from: last[1] + last[2], to: next[1]};
    const by = gone.from === gone.to && come.from < come.to ? slide(come, after, last[1], next[1] + next[2]) :
        come.from === come.to && gone.from < gone.to        ? slide(gone, before, last[0], next[0] + next[2]) :
                                                              0;
    last[2] += by;
    next[0] += by;
    next[1] += by;
    next[2] -= by;
  }
  let [a, b] = [0, 0];
  for (const [x, y, long] of all) {
    if (x > a) {
      out.push({kind: Kind.GONE, from: a, to: x});
    }
    if (y > b) {
      out.push({kind: Kind.NEW, from: b, to: y});
    }
    if (long > 0) {
      out.push({kind: Kind.SAME, from: y, to: y + long});
    }
    [a, b] = [x + long, y + long];
  }
  return out;
}
