export const enum Kind {
  OBJECT,
  ARRAY,
  STRING,
  NUMBER,
  BOOLEAN,
  NULL,
  SPECIAL,
}

class Ints {
  data: Int32Array = new Int32Array(256);
  length = 0;

  push(value: number): void {
    if (this.length === this.data.length) {
      const more = new Int32Array(this.length * 2);
      more.set(this.data);
      this.data = more;
    }
    this.data[this.length++] = value;
  }
}

const enum Want {
  VALUE,
  VALUE_OR_END,
  KEY_OR_END,
  KEY,
  COMMA_OR_END,
  NOTHING,
}

export interface Flaw {
  at: number;
  message: string;
}

const NUMBER = /-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?/y;
const WRAP = /new (Map|Set|Array|[A-Z][A-Za-z0-9]*Array)\(\[/y;
const WORDS =
    /new Date\((?:"[^"]*"|NaN|-?\d+)\)|undefined|NaN|-?Infinity|-0|kept\[\d+\](?: \/\*.*?\*\/)?|new (?:RegExp|ArrayBuffer|DataView|Boolean|Number|String|Error)\([^()]*\)/y;

export class Json {
  readonly text: string;
  readonly typed: boolean;
  readonly labels: Map<number, string> = new Map();
  flaw: Flaw|null = null;
  readonly #kinds = new Ints();
  readonly #from = new Ints();
  readonly #keyEnd = new Ints();
  readonly #start = new Ints();
  readonly #end = new Ints();
  readonly #next = new Ints();
  readonly #parent = new Ints();
  readonly #index = new Ints();
  readonly #count = new Ints();
  readonly #depth = new Ints();

  private constructor(text: string, typed: boolean) {
    this.text = text;
    this.typed = typed;
  }

  static parse(text: string, typed = false): Json {
    const json = new Json(text, typed);
    for (const _ of json.#run()) {
    }
    return json;
  }

  static async read(text: string, typed = false, signal?: AbortSignal): Promise<Json> {
    const json = new Json(text, typed);
    let begun = performance.now();
    for (const _ of json.#run()) {
      if (performance.now() - begun > 8) {
        await new Promise(go => setTimeout(go));
        signal?.throwIfAborted();
        begun = performance.now();
      }
    }
    return json;
  }

  get length(): number {
    return this.#kinds.length;
  }

  kind(node: number): Kind {
    return this.#kinds.data[node];
  }

  from(node: number): number {
    return this.#from.data[node];
  }

  start(node: number): number {
    return this.#start.data[node];
  }

  end(node: number): number {
    return this.#end.data[node];
  }

  next(node: number): number {
    return this.#next.data[node];
  }

  parent(node: number): number {
    return this.#parent.data[node];
  }

  index(node: number): number {
    return this.#index.data[node];
  }

  count(node: number): number {
    return this.#count.data[node];
  }

  depth(node: number): number {
    return this.#depth.data[node];
  }

  holds(node: number): boolean {
    return this.kind(node) <= Kind.ARRAY;
  }

  pair(node: number): number {
    const up = node < 0 || node >= this.length ? -1 : this.parent(node);
    if (up < 1 || this.index(node) !== 1 || this.count(up) !== 2 || this.labels.get(this.parent(up)) !== 'Map') {
      return -1;
    }
    return this.holds(up + 1) ? -1 : up + 1;
  }

  raw(node: number): string {
    return this.text.slice(this.start(node), this.end(node));
  }

  hasKey(node: number): boolean {
    return this.#keyEnd.data[node] >= 0;
  }

  keyRange(node: number): [number, number] {
    return [this.#from.data[node], this.#keyEnd.data[node]];
  }

  key(node: number): string {
    return this.hasKey(node) ? plain(this.text.slice(...this.keyRange(node))) : String(this.index(node));
  }

  string(node: number): string {
    return plain(this.raw(node));
  }

  at(offset: number): number {
    const from = this.#from.data;
    let low = 0;
    let high = this.length - 1;
    while (low < high) {
      const middle = (low + high + 1) >> 1;
      if (from[middle] <= offset) {
        low = middle;
      } else {
        high = middle - 1;
      }
    }
    return low;
  }

  path(node: number): string {
    const parts: string[] = [];
    for (let at = node; this.parent(at) >= 0; at = this.parent(at)) {
      if (!this.hasKey(at)) {
        parts.push(`[${this.index(at)}]`);
        continue;
      }
      const key = this.key(at);
      parts.push(/^[A-Za-z_$][\w$]*$/.test(key) ? '.' + key : `[${JSON.stringify(key)}]`);
    }
    return parts.reverse().join('').replace(/^\./, '');
  }

  pretty(node = 0, step = '  '): string {
    const out: string[] = [];
    const base = this.depth(node);
    const closes: number[] = [];
    const stop = this.next(node);
    for (let at = node; at < stop; ++at) {
      const pad = step.repeat(this.depth(at) - base);
      if (at > node) {
        out.push(this.index(at) ? ',\n' : '\n', pad);
        if (this.hasKey(at)) {
          out.push(this.text.slice(...this.keyRange(at)), ': ');
        }
      }
      if (!this.holds(at)) {
        out.push(this.raw(at));
      } else {
        const open = this.#opening(at);
        out.push(open);
        if (this.count(at)) {
          closes.push(at);
        } else {
          out.push(this.#closing(at));
        }
      }
      while (closes.length && at + 1 === this.next(closes[closes.length - 1])) {
        const done = closes.pop() as number;
        out.push('\n', step.repeat(this.depth(done) - base), this.#closing(done));
      }
    }
    return out.join('');
  }

  compact(node = 0): string {
    const out: string[] = [];
    const closes: number[] = [];
    const stop = this.next(node);
    for (let at = node; at < stop; ++at) {
      if (at > node) {
        if (this.index(at)) {
          out.push(',');
        }
        if (this.hasKey(at)) {
          out.push(this.text.slice(...this.keyRange(at)), ':');
        }
      }
      if (!this.holds(at)) {
        out.push(this.raw(at));
      } else {
        out.push(this.#opening(at));
        if (this.count(at)) {
          closes.push(at);
        } else {
          out.push(this.#closing(at));
        }
      }
      while (closes.length && at + 1 === this.next(closes[closes.length - 1])) {
        out.push(this.#closing(closes.pop() as number));
      }
    }
    return out.join('');
  }

  #opening(node: number): string {
    const label = this.labels.get(node);
    return label ? `new ${label}([` : this.kind(node) === Kind.OBJECT ? '{' : '[';
  }

  #closing(node: number): string {
    return this.labels.has(node) ? '])' : this.kind(node) === Kind.OBJECT ? '}' : ']';
  }

  #add(kind: Kind, from: number, keyEnd: number, start: number, end: number, parent: number): number {
    const node = this.length;
    this.#kinds.push(kind);
    this.#from.push(from);
    this.#keyEnd.push(keyEnd);
    this.#start.push(start);
    this.#end.push(end);
    this.#next.push(node + 1);
    this.#parent.push(parent);
    this.#index.push(parent < 0 ? 0 : this.#count.data[parent]++);
    this.#count.push(0);
    this.#depth.push(parent < 0 ? 0 : this.#depth.data[parent] + 1);
    return node;
  }

  #fail(at: number, message: string): void {
    this.flaw = {at, message};
  }

  * #run(): Generator<void> {
    const text = this.text;
    const length = text.length;
    const stack: number[] = [];
    let want: Want = Want.VALUE;
    let at = 0;
    let key = -1;
    let keyEnd = -1;
    let steps = 0;
    const word = (pattern: RegExp): RegExpExecArray|null => {
      pattern.lastIndex = at;
      return pattern.exec(text);
    };
    while (true) {
      if ((++steps & 0xfff) === 0) {
        yield;
      }
      let code = text.charCodeAt(at);
      while (code === 32 || code === 10 || code === 13 || code === 9) {
        code = text.charCodeAt(++at);
      }
      if (at >= length) {
        if (want !== Want.NOTHING) {
          this.#fail(length, 'It ends too early');
        }
        break;
      }
      if (want === Want.NOTHING) {
        this.#fail(at, 'Something follows after the end');
        break;
      }
      const top = stack.length ? stack[stack.length - 1] : -1;
      if ((code === 125 || code === 93) &&
          (want === Want.COMMA_OR_END || want === Want.VALUE_OR_END || want === Want.KEY_OR_END)) {
        if (code !== (this.kind(top) === Kind.OBJECT ? 125 : 93)) {
          this.#fail(at, `${this.kind(top) === Kind.OBJECT ? '}' : ']'} expected`);
          break;
        }
        ++at;
        if (this.labels.has(top)) {
          if (text[at] !== ')') {
            this.#fail(at, ') expected');
            break;
          }
          ++at;
        }
        stack.pop();
        this.#end.data[top] = at;
        this.#next.data[top] = this.length;
        want = stack.length ? Want.COMMA_OR_END : Want.NOTHING;
        continue;
      }
      if (want === Want.COMMA_OR_END) {
        if (code !== 44) {
          this.#fail(at, 'Comma expected');
          break;
        }
        ++at;
        want = this.kind(top) === Kind.OBJECT ? Want.KEY : Want.VALUE;
        continue;
      }
      if (want === Want.KEY || want === Want.KEY_OR_END) {
        const end = code === 34 ? stringEnd(text, at) : -1;
        if (end < 0) {
          this.#fail(at, 'Name in quotes expected');
          break;
        }
        key = at;
        keyEnd = end;
        at = end;
        while (/\s/.test(text[at] ?? '')) {
          ++at;
        }
        if (text[at] !== ':') {
          this.#fail(at, 'Colon expected');
          break;
        }
        ++at;
        want = Want.VALUE;
        continue;
      }
      const from = key >= 0 ? key : at;
      let end = -1;
      let kind: Kind = Kind.NULL;
      if (code === 123 || code === 91) {
        stack.push(this.#add(code === 123 ? Kind.OBJECT : Kind.ARRAY, from, keyEnd, at, at, top));
        ++at;
        want = code === 123 ? Want.KEY_OR_END : Want.VALUE_OR_END;
        key = keyEnd = -1;
        continue;
      }
      const wrap = this.typed && code === 110 ? word(WRAP) : null;
      if (wrap) {
        const node = this.#add(Kind.ARRAY, from, keyEnd, at, at, top);
        this.labels.set(node, wrap[1]);
        stack.push(node);
        at += wrap[0].length;
        want = Want.VALUE_OR_END;
        key = keyEnd = -1;
        continue;
      }
      const special = this.typed ? word(WORDS) : null;
      if (special) {
        kind = Kind.SPECIAL;
        end = at + special[0].length;
      } else if (code === 34) {
        kind = Kind.STRING;
        end = stringEnd(text, at);
      } else if (code === 45 || (code >= 48 && code <= 57)) {
        kind = Kind.NUMBER;
        const number = word(NUMBER);
        end = number ? at + number[0].length : -1;
        if (this.typed && text[end] === 'n') {
          kind = Kind.SPECIAL;
          ++end;
        }
      } else if (text.startsWith('true', at) || text.startsWith('false', at)) {
        kind = Kind.BOOLEAN;
        end = at + (code === 116 ? 4 : 5);
      } else if (text.startsWith('null', at)) {
        end = at + 4;
      }
      if (end < 0) {
        this.#fail(at, code === 34 ? 'This text has no end' : 'Value expected');
        break;
      }
      this.#add(kind, from, keyEnd, at, end, top);
      at = end;
      key = keyEnd = -1;
      want = stack.length ? Want.COMMA_OR_END : Want.NOTHING;
    }
    for (const node of stack) {
      this.#end.data[node] = at;
      this.#next.data[node] = this.length;
    }
  }
}

function stringEnd(text: string, at: number): number {
  for (let end = text.indexOf('"', at + 1); end >= 0; end = text.indexOf('"', end + 1)) {
    let slashes = 0;
    while (text.charCodeAt(end - 1 - slashes) === 92) {
      ++slashes;
    }
    if (slashes % 2 === 0) {
      return end + 1;
    }
  }
  return -1;
}

export function plain(raw: string): string {
  try {
    return JSON.parse(raw) as string;
  } catch {
    return raw.slice(1, -1);
  }
}
