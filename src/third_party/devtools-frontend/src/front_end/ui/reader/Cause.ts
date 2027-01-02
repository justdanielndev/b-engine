import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as TextUtils from '../../core/text_utils/text_utils.js';
import type * as Protocol from '../../generated/protocol.js';
import * as Bindings from '../../models/bindings/bindings.js';
import * as Formatter from '../../models/formatter/formatter.js';
import * as Workspace from '../../models/workspace/workspace.js';
import * as Acorn from '../../third_party/acorn/acorn.js';
import * as Components from '../legacy/components/utils/utils.js';

import {act, copy, count, glyph, lasting, make, menu, put} from './Kit.js';

const LIBRARY =
    /(^|[/.@_-])(jquery|react|react-dom|preact|vue|angular|zone|svelte|lodash|underscore|axios|superagent|rxjs|redux|backbone|ember|moment|polyfills?|vendors?|framework|runtime|node_modules|bower_components|cdn-cgi|gtm|analytics)([/.@_-]|$)/i;
const SHARED = /(^|\.)(cdnjs\.cloudflare\.com|unpkg\.com|cdn\.jsdelivr\.net|ajax\.googleapis\.com|code\.jquery\.com|esm\.sh)$/;
const RIGHT = 5;
const CASE = 6;
const YES = 8;
const LONG = 160;
const MUCH = 400000;

interface Known {
  v?: string;
  s?: string;
  n?: number;
  f?: string;
  o?: string;
  p?: Array<[string, Known]>;
  m?: number;
  k?: string[];
  a?: number;
  i?: Known[];
  u?: number;
}

type Mark = [position: number, kind: number, times: number];

interface Way {
  steps: Array<{start: number, marks: Mark[], args?: Known[], known?: number, resumed?: number}>;
  notes?: Array<[after: number, text: string]>;
  gap?: number;
}

interface Course {
  time: number;
  self?: number;
  before?: Course[];
  way?: Way;
}

type Stack = Protocol.Runtime.StackTrace&{course?: string};

interface Step {
  frame: Protocol.Runtime.CallFrame;
  target: SDK.Target.Target|null;
  start: number;
  args: Known[]|null;
  marks: Mark[];
  known: boolean;
  late: boolean;
  from: string[];
}

interface Leg {
  how: string;
  wait: number;
  steps: Step[];
  gap: boolean;
}

interface Condition {
  lead: string;
  text: string;
  value: string;
  at: number;
  times: number;
}

interface Found {
  params: string[];
  call: string;
  conditions: Condition[];
}

type Tree = Acorn.ESTree.Node&{start: number, end: number};

function courseOf(stack: Stack): Course|null {
  if (!stack.course) {
    return null;
  }
  try {
    return JSON.parse(stack.course) as Course;
  } catch {
    return null;
  }
}

async function follow(first: Stack, target: SDK.Target.Target|null): Promise<Leg[]> {
  const legs: Leg[] = [];
  let before = 0;
  let stack: Stack|null = first;
  for (let depth = 0; stack && depth < 64; ++depth) {
    const course = courseOf(stack);
    const way = course?.way;
    const self = course?.self ?? 0;
    const steps = stack.callFrames.map((frame, at): Step => {
      const one = way?.steps[at + self];
      return {
        frame,
        target,
        start: one?.start ?? -1,
        args: one?.args ?? null,
        marks: one?.marks ?? [],
        known: Boolean(one?.known),
        late: Boolean(course && !way),
        from: (way?.notes ?? []).filter(note => note[0] === at + self + 1).map(note => note[1]),
      };
    });
    const wait = before && course ? before - course.time : -1;
    before = course?.time ?? 0;
    const last = legs.at(-1);
    const resumed = last?.steps.at(-1);
    const how = stack.description ?? '';
    if (resumed && course) {
      for (const one of [...(course.before ?? []), course]) {
        const own = one.self ? one.way?.steps[0] : undefined;
        if (own && own.start === resumed.start) {
          resumed.args ??= own.args ?? null;
          resumed.known ||= Boolean(own.known);
          resumed.marks.push(...own.marks);
          resumed.from.push(...(one.way?.notes ?? []).filter(note => note[0] === 1).map(note => note[1]));
        }
      }
    }
    const gap = Boolean(way?.gap);
    legs.push({how: last ? how : '', wait, steps, gap});
    if (stack.parent) {
      stack = stack.parent;
      continue;
    }
    const id: Protocol.Runtime.StackTraceId|undefined = stack.parentId;
    stack = null;
    if (id) {
      const model: SDK.DebuggerModel.DebuggerModel|null = id.debuggerId ?
          await SDK.DebuggerModel.DebuggerModel.modelForDebuggerId(id.debuggerId) :
          target?.model(SDK.DebuggerModel.DebuggerModel) ?? null;
      const next: Protocol.Runtime.StackTrace|null = model ? await model.fetchAsyncStackTrace(id) : null;
      if (model && next) {
        target = model.target();
        stack = next;
      }
    }
  }
  return legs;
}

function isLibrary(url: string): boolean {
  if (!url) {
    return false;
  }
  if (Workspace.IgnoreListManager.IgnoreListManager.instance().isUserIgnoreListedURL(url as never)) {
    return true;
  }
  const parsed = Common.ParsedURL.ParsedURL.fromString(url as never);
  return Boolean(parsed) && (SHARED.test(parsed?.host ?? '') || LIBRARY.test(parsed?.path ?? ''));
}

function within(node: Tree, at: number): boolean {
  return node.start <= at && at < node.end;
}

function leaves(node: Tree|null|undefined): boolean {
  if (!node) {
    return false;
  }
  if (node.type === 'BlockStatement') {
    return leaves((node as unknown as {body: Tree[]}).body.at(-1));
  }
  if (node.type === 'IfStatement') {
    const one = node as unknown as {consequent: Tree, alternate: Tree|null};
    return leaves(one.consequent) && leaves(one.alternate);
  }
  return ['ReturnStatement', 'ThrowStatement', 'BreakStatement', 'ContinueStatement'].includes(node.type);
}

function kids(node: Tree): Tree[] {
  const out: Tree[] = [];
  for (const value of Object.values(node)) {
    for (const one of Array.isArray(value) ? value : [value]) {
      if (one && typeof one === 'object' && typeof one.type === 'string' && typeof one.start === 'number') {
        out.push(one as Tree);
      }
    }
  }
  return out;
}

function parse(text: string, start: number): {root: Tree, by: number}|null {
  const options = {
    ecmaVersion: 'latest',
    allowAwaitOutsideFunction: true,
    allowReturnOutsideFunction: true,
    allowSuperOutsideMethod: true,
    allowHashBang: true,
    checkPrivateFields: false,
  } as unknown as Acorn.ESTree.Node;
  const body = text.slice(start, start + MUCH);
  if (start === 0) {
    for (const sourceType of ['script', 'module']) {
      try {
        return text.length < MUCH ?
            {root: Acorn.parse(text, {...options, sourceType} as never) as unknown as Tree, by: 0} :
            null;
      } catch {
      }
    }
    return null;
  }
  for (const head of ['(async function* ', '(async function ', '(function ', '({async*m ', '({m ', '(', '(async ', '(class{static m ', '(class extends Object{constructor']) {
    try {
      const root = Acorn.Parser.parseExpressionAt(head + body, 1, options as never) as unknown as Tree;
      return {root, by: start - head.length};
    } catch (error) {
      if (body.length === MUCH && (error as {pos?: number}).pos as number > MUCH / 2) {
        return null;
      }
    }
  }
  return null;
}

function squeeze(text: string): string {
  return text.replace(/\s+/g, ' ').trim();
}

function bare(text: string, at: number): string {
  const open = text.indexOf('(', at);
  let deep = 0;
  for (let k = open; k >= 0 && k < Math.min(text.length, open + 2000); ++k) {
    if (text[k] === '(') {
      ++deep;
    } else if (text[k] === ')' && !--deep) {
      return squeeze(text.slice(at, k + 1));
    }
  }
  return '';
}

function read(text: string, start: number, at: number, marks: readonly Mark[]): Found {
  const tree = parse(text, Math.max(0, start));
  if (!tree) {
    return {
      params: [],
      call: '',
      conditions: marks.filter(one => one[1] >= YES && text.startsWith('if', one[0]))
                      .slice(0, 6)
                      .map(one => ({lead: '', text: bare(text, one[0]), value: String(one[1] === YES), at: one[0], times: one[2]})),
    };
  }
  const {root, by} = tree;
  const source = (node: Tree): string => text.slice(node.start + by, node.end + by);
  const call = at - by;
  let params: string[] = [];
  const byPlace = new Map(marks.map(one => [one[0] - by, one] as [number, Mark]));
  const between = (from: number, to: number): Mark|null => {
    for (const [place, one] of byPlace) {
      if (place >= from && place < to) {
        return one;
      }
    }
    return null;
  };
  const conditions: Condition[] = [];
  let named: Tree|null = null;
  const add = (node: Tree, lead: string, value: string, mark: Mark): void => {
    conditions.push({lead, text: squeeze(source(node)), value, at: mark[0], times: mark[2]});
  };
  const beside = (list: Tree[]): void => {
    for (const one of list) {
      if (one.end > call || one.type !== 'IfStatement') {
        continue;
      }
      const {test, consequent, alternate} = one as unknown as {test: Tree, consequent: Tree, alternate: Tree|null};
      const mark = byPlace.get(one.start);
      if (mark && ((mark[1] === YES && leaves(alternate)) || (mark[1] === YES + 1 && leaves(consequent)))) {
        add(test, 'if (', String(mark[1] === YES), mark);
      }
    }
  };
  let first = true;
  const walk = (node: Tree): void => {
    if (/Function/.test(node.type) && (first || start < 0)) {
      first = false;
      params = (node as unknown as {params: Tree[]}).params.map(one => {
        const left = one.type === 'AssignmentPattern' ? (one as unknown as {left: Tree}).left : one;
        return left.type === 'Identifier' ? (left as unknown as {name: string}).name : squeeze(source(left));
      });
    }
    if (node.type === 'CallExpression' || node.type === 'NewExpression' || node.type === 'AssignmentExpression' ||
        node.type === 'AwaitExpression') {
      named = node;
    }
    if (node.type === 'IfStatement') {
      const {test, consequent, alternate} = node as unknown as {test: Tree, consequent: Tree, alternate: Tree|null};
      const mark = byPlace.get(node.start);
      if (mark && !within(test, call)) {
        add(test, 'if (', String(!(alternate && within(alternate, call)) && within(consequent, call)), mark);
      }
    } else if (node.type === 'ConditionalExpression') {
      const {test, consequent, alternate} = node as unknown as {test: Tree, consequent: Tree, alternate: Tree};
      const mark = between(node.start, consequent.start);
      if (mark && !within(test, call)) {
        add(test, '', String(!within(alternate, call)), mark);
      }
    } else if (node.type === 'LogicalExpression') {
      const {left, right, operator} = node as unknown as {left: Tree, right: Tree, operator: string};
      const mark = between(left.end, right.start);
      if (mark && mark[1] === RIGHT && within(right, call)) {
        add(left, '', operator === '&&' ? 'true' : operator === '||' ? 'false' : 'null or undefined', mark);
      }
    } else if (node.type === 'SwitchStatement') {
      const {discriminant, cases} = node as unknown as {discriminant: Tree, cases: Array<Tree&{test: Tree | null}>};
      const one = cases.find(one => within(one, call));
      const mark = one && (one.test ? byPlace.get(one.test.start) : byPlace.get(node.start));
      if (one && mark && mark[1] === CASE) {
        add(discriminant, 'switch (', one.test ? squeeze(source(one.test)) : 'default', mark);
      }
    } else if (node.type === 'BlockStatement' || node.type === 'Program') {
      beside((node as unknown as {body: Tree[]}).body);
    }
    if (node.type === 'SwitchCase') {
      beside((node as unknown as {consequent: Tree[]}).consequent);
    }
    const next = kids(node).find(one => within(one, call));
    if (next) {
      walk(next);
    }
  };
  walk(root);
  let line = named ? squeeze(source(named)) : '';
  const callee = named ? (named as unknown as {callee?: {type: string, property: Tree}}).callee : undefined;
  if (named && line.length > 80 && callee?.type === 'MemberExpression') {
    line = '.' + squeeze(text.slice(callee.property.start + by, (named as Tree).end + by));
  }
  return {params, call: line, conditions: conditions.reverse()};
}

function plain(value: Known): string {
  if (value.u) {
    return '';
  }
  if (value.s !== undefined) {
    return JSON.stringify(value.s);
  }
  if (value.v !== undefined) {
    return value.v;
  }
  if (value.f !== undefined) {
    return value.f ? `function ${value.f}` : 'function';
  }
  if (value.a !== undefined) {
    const list = (value.i ?? []).map(one => plain(one));
    const more = value.a - list.length;
    return `[${[...list, more > 0 ? `${count(more)} more` : ''].filter(Boolean).join(', ')}]`;
  }
  if (value.o !== undefined) {
    if (!value.p) {
      const keys = [...(value.k ?? []), value.m ? `${count(value.m)} more` : ''].filter(Boolean).join(', ');
      return keys ? `${value.o === 'Object' ? '' : value.o + ' '}{${keys}}` : value.o || 'Object';
    }
    const list = value.p.map(([name, one]) => `${name}: ${plain(one)}`);
    if (value.m) {
      list.push(`${count(value.m)} more`);
    }
    return `${value.o === 'Object' ? '' : value.o + ' '}{${list.join(', ')}}`;
  }
  return value.n ? `text, ${count(value.n)} characters` : 'long text';
}

function shown(value: Known): HTMLElement {
  const kind = value.s !== undefined ? 'r-string' :
      value.v === undefined          ? 'q-thing' :
      /^[-\d]/.test(value.v)         ? 'r-number' :
                                       'r-word';
  return shorter(plain(value), kind, value.s !== undefined ? value.n : undefined);
}

function shorter(text: string, kind: string, whole?: number): HTMLElement {
  const box = make('span', kind);
  if (text.length <= LONG) {
    put(box, text);
    return box;
  }
  const more = act(`${count((whole ?? text.length) - LONG)} more`, event => {
    event.stopPropagation();
    put(box, text, whole ? ` (${count(text.length - 2)} of ${count(whole)})` : '');
  }, 'quiet');
  put(box, text.slice(0, LONG), ' ', more);
  return box;
}

interface Source {
  script: SDK.Script.Script;
  text: string;
  lines: TextUtils.Text.Text;
  packed: boolean;
}

const sources = new WeakMap<SDK.Script.Script, Promise<Source|null>>();

async function sourceOf(step: Step): Promise<Source|null> {
  const script = step.target?.model(SDK.DebuggerModel.DebuggerModel)?.scriptForId(step.frame.scriptId) ?? null;
  if (!script) {
    return null;
  }
  let found = sources.get(script);
  if (!found) {
    found = script.requestContentData().then(content => {
      if (TextUtils.ContentData.ContentData.isError(content) || !content.isTextContent) {
        return null;
      }
      const {text} = content;
      const lines = new TextUtils.Text.Text(text);
      return {script, text, lines, packed: text.length > 150 * lines.lineCount()};
    });
    sources.set(script, found);
  }
  return await found;
}

function placeIn(script: SDK.Script.Script, text: TextUtils.Text.Text, line: number, column: number): number {
  const row = line - script.lineOffset;
  return text.offsetFromPosition(row, row === 0 ? column - script.columnOffset : column);
}

async function open(script: SDK.Script.Script, text: TextUtils.Text.Text, at: number): Promise<void> {
  const place = text.positionFromOffset(at);
  const raw = script.debuggerModel.createRawLocation(
      script, place.lineNumber + script.lineOffset, place.columnNumber + (place.lineNumber ? 0 : script.columnOffset));
  const shown = await Bindings.DebuggerWorkspaceBinding.DebuggerWorkspaceBinding.instance().rawLocationToUILocation(raw);
  if (shown) {
    void Common.Revealer.reveal(shown);
  }
}

const linkifier = new Components.Linkifier.Linkifier(60);

function link(step: Step): HTMLElement {
  const {frame} = step;
  return linkifier.linkifyScriptLocation(
      step.target, frame.scriptId, frame.url as never, frame.lineNumber, {columnNumber: frame.columnNumber});
}

function fileOf(url: string): string {
  return url.split(/[?#]/)[0].split('/').pop() || url;
}

async function neat(code: string): Promise<string> {
  if (!code) {
    return '';
  }
  const led = code.startsWith('.');
  const done = await Formatter.FormatterWorkerPool.formatterWorkerPool().format('text/javascript', `(${led ? '_' : ''}${code})`, ' ');
  const text = squeeze(done.content).replace(/;$/, '');
  return text.startsWith('(') && text.endsWith(')') ? text.slice(led ? 2 : 1, -1).trim() : code;
}

async function drawn(step: Step): Promise<{rows: HTMLElement[], text: string}> {
  const source = await sourceOf(step);
  const text = source?.lines ?? null;
  const at = source && text ? placeIn(source.script, text, step.frame.lineNumber, step.frame.columnNumber) : -1;
  const found = source ? read(source.text, step.start, at, step.marks) : null;
  if (found && source && source.packed) {
    found.call = await neat(found.call);
    for (const one of found.conditions) {
      one.text = await neat(one.text);
    }
  }
  const name = step.frame.functionName || '(anonymous)';
  const title = make('span', 'q-name', name);
  const words: string[] = [];
  const list = step.args ?? [];
  const names = found?.params ?? [];
  const many = step.args ? Math.max(list.length, names.length) : names.length;
  for (let k = 0; k < many; ++k) {
    const value = list[k] as Known | undefined;
    const label = names[k] ?? '';
    const unknown = !value || value.u;
    words.push(label + (unknown ? '' : `${label ? ': ' : ''}${plain(value)}`));
    title.append(k ? ', ' : '(', make('span', 'q-param', label), unknown ? '' : label ? ': ' : '', unknown ? '' : shown(value));
  }
  if (many) {
    title.append(')');
  } else if (step.args && step.start > 0) {
    title.append('()');
  }
  title.title = found?.call ?? '';
  let linked = link(step);
  if (!step.frame.url) {
    linked = make('button', 'link', `VM${step.frame.scriptId}:${step.frame.lineNumber + 1}`);
    linked.addEventListener('click', () => source && text && void open(source.script, text, at));
  }
  const rows: HTMLElement[] = [make('div', 'q-frame', title, linked)];
  const lines = [`${name}${many ? `(${words.join(', ')})` : ''} @ ${step.frame.url ? fileOf(step.frame.url) : `VM${step.frame.scriptId}`}:${step.frame.lineNumber + 1}`];
  for (const one of found?.conditions ?? []) {
    const code = one.lead + one.text + (one.lead ? ')' : '');
    const row = make('button', 'q-if', make('span', '', code), ' ', make('span', one.value === 'true' ? 'q-held' : 'q-held no', one.value),
                     one.times > 1 && ' ', one.times > 1 && make('span', 'q-times', `×${count(one.times)}`));
    row.addEventListener('click', () => source && text && void open(source.script, text, one.at));
    rows.push(row);
    lines.push(`    ${code} ${one.value}`);
  }
  return {rows, text: lines.join('\n')};
}

type Item = {line: string, more: string}|{steps: Step[], folded: boolean};

function between(leg: Leg): Item {
  return {line: leg.how ? `${leg.how} (async)` : '(async)', more: leg.wait >= 0.5 ? `+${lasting(leg.wait)}` : ''};
}

export function ownFrame(stack: Protocol.Runtime.StackTrace|undefined|null): Protocol.Runtime.CallFrame|null {
  let any: Protocol.Runtime.CallFrame|null = null;
  for (let one = stack; one; one = one.parent) {
    for (const frame of one.callFrames) {
      any ??= frame;
      if (frame.url && !isLibrary(frame.url)) {
        return frame;
      }
    }
  }
  return any;
}

export function fold(name: string, hint: string, fill: () => Promise<HTMLElement[]>): HTMLElement[] {
  const button = make('button', 'q-fold', glyph('chevron-right'), name);
  button.title = hint;
  button.addEventListener('click', async () => button.replaceWith(...await fill()), {once: true});
  return [button];
}

async function laid(items: readonly Item[], texts?: string[]): Promise<HTMLElement[]> {
  const parts = await Promise.all(items.map(async item => {
    if ('line' in item) {
      return {rows: [make('div', 'q-async', item.line, item.more && ' ', item.more && make('span', '', item.more))], text: `${item.line} ${item.more}`.trim()};
    }
    if (item.folded && !texts) {
      const files = [...new Set(item.steps.map(one => fileOf(one.frame.url)))].join(', ');
      const many = item.steps.length;
      return {
        rows: fold(`Show ${many} more ${many === 1 ? 'frame' : 'frames'}`, files,
                   async () => (await Promise.all(item.steps.map(drawn))).flatMap(one => one.rows)),
        text: '',
      };
    }
    const all = await Promise.all(item.steps.map(drawn));
    return {rows: all.flatMap(one => one.rows), text: all.map(one => one.text).join('\n')};
  }));
  texts?.push(...parts.map(one => one.text));
  return parts.flatMap(one => one.rows);
}

const MANY = 24;
const FIRST = 16;

export async function cause(stack: Protocol.Runtime.StackTrace, target: SDK.Target.Target|null): Promise<HTMLElement> {
  const legs = await follow(stack, target);
  const items: Item[] = [];
  const all = legs.flatMap(leg => leg.steps);
  const own = all.some(step => !isLibrary(step.frame.url));
  for (const [at, leg] of legs.entries()) {
    if (!leg.steps.length) {
      const next = legs[at + 1];
      if (next) {
        next.wait = Math.max(0, next.wait) + Math.max(0, leg.wait);
      }
      continue;
    }
    if (items.length) {
      items.push(between(leg));
    }
    for (const step of leg.steps) {
      const last = items.at(-1);
      if (own && isLibrary(step.frame.url)) {
        if (last && 'steps' in last && last.folded) {
          last.steps.push(step);
        } else {
          items.push({steps: [step], folded: true});
        }
      } else {
        items.push({steps: [step], folded: false});
      }
      for (const from of step.from) {
        const [line, more] = from.split('\n');
        items.push({line, more: more ?? ''});
      }
    }
    if (leg.gap) {
      items.push({line: '(incomplete)', more: ''});
    }
  }
  const box = make('div', 'q-stack');
  if (items.length > MANY) {
    const middle = items.slice(FIRST);
    const many = middle.reduce((sum, one) => sum + ('steps' in one ? one.steps.length : 0), 0);
    put(box, ...await laid(items.slice(0, FIRST)), ...fold(`Show ${count(many)} more ${many === 1 ? 'frame' : 'frames'}`, '', () => laid(middle)));
  } else {
    put(box, ...await laid(items));
  }
  box.addEventListener('contextmenu', event => menu(event, list => {
                                        const marked = (box.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null}).getSelection?.()?.toString();
                                        const clip = list.clipboardSection();
                                        marked && clip.appendItem('Copy selection', () => copy(marked), {jslogContext: 'copy'});
                                        clip.appendItem('Copy', async () => {
                                          const texts: string[] = [];
                                          await laid(items, texts);
                                          copy(texts.join('\n'));
                                        }, {jslogContext: 'copy'});
                                      }));
  return box;
}
