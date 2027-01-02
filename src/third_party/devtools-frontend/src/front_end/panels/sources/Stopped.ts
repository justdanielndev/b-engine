import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as Protocol from '../../generated/protocol.js';
import * as Bindings from '../../models/bindings/bindings.js';
import * as Breakpoints from '../../models/breakpoints/breakpoints.js';
import * as SourceMapScopes from '../../models/source_map_scopes/source_map_scopes.js';
import * as StackTrace from '../../models/stack_trace/stack_trace.js';
import type * as Workspace from '../../models/workspace/workspace.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import {getLocalizedBreakpointName} from './CategorizedBreakpointL10n.js';
import type {ViewInput as Reason} from './DebuggerPausedMessage.js';
import stoppedStyles from './stopped.css.js';

const {act, check, command, copy, count, glyph, make, menu, press, put, typing} = Reading.Kit;

type Remote = SDK.RemoteObject.RemoteObject;

interface Part {
  path: string;
  name: string;
  remote: Remote|null;
  parent: Remote|null;
  property: SDK.RemoteObject.RemoteObjectProperty|null;
  deep: number;
  open: boolean;
  parts: Part[]|null;
  quiet?: boolean;
  wrong?: string;
  watch?: number;
  more?: number;
  waiting?: boolean;
}

interface Line {
  kind: 'gap'|'title'|'frame'|'after'|'library'|'part'|'more'|'watch'|'none';
  text?: string;
  frame?: StackTrace.StackTrace.Frame;
  own?: StackTrace.StackTrace.DebuggableFrame;
  part?: Part;
  many?: number;
  group?: string;
}

const MANY = 500;

function action(id: string): void {
  void UI.ActionRegistry.ActionRegistry.instance().getAction(id).execute();
}

function short(text: string, most = 60): string {
  return text.length > most ? text.slice(0, most) + '…' : text;
}

function word(one: Protocol.Runtime.PropertyPreview): string {
  const value = one.value ?? '';
  switch (one.type) {
    case 'string':
      return JSON.stringify(short(value));
    case 'function':
      return 'ƒ';
    case 'accessor':
      return 'get';
    case 'object':
      return one.subtype === 'null' ? 'null' : /^Array\(\d+\)$/.test(value) ? value.replace('Array(', '[').replace(')', ']') : value === 'Object' ? '{…}' : value;
  }
  return value;
}

function tell(remote: Remote): [text: string, kind: string] {
  switch (remote.type) {
    case 'string':
      return [JSON.stringify(remote.value ?? remote.description), 'r-string'];
    case 'number':
    case 'bigint':
      return [remote.description ?? String(remote.value), 'r-number'];
    case 'boolean':
    case 'undefined':
      return [String(remote.value), 'r-word'];
    case 'symbol':
      return [remote.description ?? 'Symbol()', 'r-special'];
    case 'function': {
      const text = (remote.description ?? '').replace(/^(async )?function\s*/, '$1').replace(/\s+/g, ' ');
      return [`ƒ ${short(/^class/.test(text) ? text.split('{')[0].trim() : text.split('{')[0].trim() || text, 80)}`, 's-quiet'];
    }
  }
  if (remote.subtype === 'null') {
    return ['null', 'r-word'];
  }
  const {preview} = remote;
  const name = remote.className && remote.className !== 'Object' && remote.className !== 'Array' ? remote.className + ' ' : '';
  if (remote.subtype === 'error') {
    return [(remote.description ?? '').split('\n')[0], 's-bad'];
  }
  if (!preview || remote.subtype === 'node' || remote.subtype === 'regexp' || remote.subtype === 'date') {
    return [remote.description ?? remote.className ?? 'Object', 's-plain'];
  }
  if (preview.entries?.length) {
    const inner = preview.entries.map(one => (one.key ? `${part(one.key)} → ` : '') + part(one.value)).join(', ');
    return [`${remote.description ?? name} {${inner}${preview.overflow ? ', …' : ''}}`, 's-plain'];
  }
  if (remote.subtype === 'array' || remote.subtype === 'typedarray') {
    const size = remote.arrayLength();
    return [`${name}[${size}] ${preview.properties.map(word).join(', ')}${preview.overflow ? ', …' : ''}`, 's-plain'];
  }
  return [`${name}{${preview.properties.map(one => `${one.name}: ${word(one)}`).join(', ')}${preview.overflow ? ', …' : ''}}`, 's-plain'];
}

function part(one: Protocol.Runtime.ObjectPreview): string {
  return word({name: '', type: one.type as never, subtype: one.subtype as never, value: one.description});
}

export class Stopped extends UI.Widget.VBox {
  readonly #bar: HTMLElement;
  readonly #rows: Reading.Rows.Rows;
  readonly #watches: Common.Settings.Setting<string[]>;
  #reason: Reason|null = null;
  #details: SDK.DebuggerModel.DebuggerPausedDetails|null = null;
  #stack: StackTrace.StackTrace.DebuggableStackTrace|null = null;
  #scopes: SourceMapScopes.ScopeChainModel.ScopeChainModel|null = null;
  #frame: StackTrace.StackTrace.DebuggableFrame|null = null;
  #locals: Part[] = [];
  #rest: Part[] = [];
  #watched: Part[] = [];
  #lines: Line[] = [];
  #chosen = -1;
  #open = new Set<string>();
  #shut = new Set<string>();
  #libraries = new Set<string>();
  #before = new Map<string, string>();
  #now = new Map<string, string>();
  #turn = 0;
  #typing = false;

  constructor() {
    super({useShadowDom: true});
    this.registerRequiredCSS(Reading.readerStyles, stoppedStyles);
    this.contentElement.classList.add('s-view');
    this.setMinimumSize(200, 120);
    this.#watches = Common.Settings.Settings.instance().createLocalSetting<string[]>('watch-expressions', []);
    this.#watches.addChangeListener(() => void this.#watch());
    this.#bar = make('div', 's-bar');
    this.#rows = new Reading.Rows.Rows(22, (index, row) => this.#draw(index, row));
    this.#rows.element.classList.add('s-rows');
    put(this.contentElement, this.#bar, this.#rows.element);
    const list = this.#rows.element;
    list.addEventListener('mousedown', event => this.#press(event));
    list.addEventListener('dblclick', event => this.#double(event));
    list.addEventListener('contextmenu', event => this.#menu(event));
    list.addEventListener('keydown', event => this.#key(event));
    UI.Context.Context.instance().addFlavorChangeListener(
        SDK.DebuggerModel.DebuggerPausedDetails, event => void this.#stop(event.data));
    UI.Context.Context.instance().addFlavorChangeListener(
        StackTrace.StackTrace.DebuggableFrameFlavor, event => this.#enter(event.data?.frame ?? null));
    void this.#stop(UI.Context.Context.instance().flavor(SDK.DebuggerModel.DebuggerPausedDetails));
  }

  say(reason: Reason|null): void {
    this.#reason = reason;
    this.#drawBar();
  }

  async #stop(details: SDK.DebuggerModel.DebuggerPausedDetails|null): Promise<void> {
    const turn = ++this.#turn;
    this.#details = details;
    if (!details) {
      this.#stack = null;
      this.#scopes?.dispose();
      this.#scopes = null;
      this.#frame = null;
      this.#locals = [];
      this.#rest = [];
      UI.Context.Context.instance().setFlavor(StackTrace.StackTrace.DebuggableFrameFlavor, null);
      return;
    }
    this.#before = this.#now;
    this.#now = new Map();
    const stack = await Bindings.DebuggerWorkspaceBinding.DebuggerWorkspaceBinding.instance()
                      .createStackTraceFromDebuggerPaused(details, details.debuggerModel.target());
    if (turn !== this.#turn) {
      return;
    }
    this.#stack = stack;
    stack.addEventListener(StackTrace.StackTrace.Events.UPDATED, () => this.#list());
    const own = stack.syncFragment.frames;
    const first = own.find(frame => frame.uiSourceCode && !frame.uiSourceCode.isIgnoreListed()) ?? own[0];
    first && this.#select(first);
    this.#drawBar();
    this.#list();
  }

  #select(frame: StackTrace.StackTrace.DebuggableFrame): void {
    frame.sdkFrame.debuggerModel.setSelectedCallFrame(frame.sdkFrame);
    UI.Context.Context.instance().setFlavor(StackTrace.StackTrace.DebuggableFrameFlavor,
                                            StackTrace.StackTrace.DebuggableFrameFlavor.for(frame));
  }

  #enter(frame: StackTrace.StackTrace.DebuggableFrame|null): void {
    if (this.#frame?.sdkFrame === frame?.sdkFrame) {
      return;
    }
    this.#scopes?.dispose();
    this.#scopes = null;
    this.#frame = frame;
    if (!frame) {
      return;
    }
    const scopes = this.#scopes = new SourceMapScopes.ScopeChainModel.ScopeChainModel(
        frame.sdkFrame, SourceMapScopes.ScopeChainResolver.ScopeChainResolver.instance());
    scopes.addEventListener(SourceMapScopes.ScopeChainModel.Events.SCOPE_CHAIN_UPDATED, event => {
      if (this.#scopes === scopes) {
        void this.#take(event.data.scopeChain);
      }
    });
    void this.#watch();
    this.#list();
  }

  async #take(chain: readonly SDK.DebuggerModel.ScopeChainEntry[]): Promise<void> {
    const scopes = this.#scopes;
    const locals: Part[] = [];
    const rest: Part[] = [];
    let inside = true;
    for (const scope of chain) {
      const type: string = scope.type();
      if (inside && (type === 'local' || type === 'block' || type === 'catch' || type === 'with')) {
        const remote = scope.object();
        const extra = scope.extraProperties();
        locals.push(...extra.filter(one => one.name !== 'this').map(one => this.#part('Local', one, remote, 0)));
        locals.push(...await this.#inside(remote, 'Local', 0));
        locals.push(...extra.filter(one => one.name === 'this').map(one => this.#part('Local', one, remote, 0)));
        inside = type !== 'local';
        continue;
      }
      inside = false;
      const name = type === 'closure' ? `Closure${scope.name() ? ' ' + UI.UIUtils.beautifyFunctionName(scope.name() ?? '') : ''}` : scope.typeName();
      const path = `${name} ${rest.length}`;
      const remote = scope.object();
      const one: Part = {path, name, remote, parent: null, property: null, deep: 0, open: this.#open.has(path), parts: null, quiet: true};
      if (one.open) {
        one.parts = await this.#inside(remote, path, 1);
      }
      rest.push(one);
    }
    if (this.#scopes !== scopes) {
      return;
    }
    this.#locals = locals;
    this.#rest = rest;
    this.#list();
    for (const one of locals) {
      if (this.#open.has(one.path)) {
        void this.#unfold(one);
      }
    }
  }

  #part(path: string, property: SDK.RemoteObject.RemoteObjectProperty, parent: Remote, deep: number): Part {
    return {
      path: `${path}/${property.name}`,
      name: property.name,
      remote: property.value ?? null,
      parent,
      property,
      deep,
      open: false,
      parts: null,
      quiet: !property.enumerable || property.synthetic,
    };
  }

  async #inside(remote: Remote, path: string, deep: number, from = 0): Promise<Part[]> {
    const size = remote.subtype === 'array' || remote.subtype === 'typedarray' ? remote.arrayLength() : 0;
    if (size > 2 * MANY) {
      const slice = await remote.callFunction(function(this: Record<number, unknown>, begin: number, end: number) {
        const out: Record<number, unknown> = {};
        for (let at = begin; at < end; ++at) {
          if (at in this) {
            out[at] = this[at];
          }
        }
        return out;
      }, [{value: from}, {value: Math.min(size, from + MANY)}]);
      const {properties} = await (slice.object as Remote).getOwnProperties(true);
      const parts = (properties ?? []).filter(one => /^\d+$/.test(one.name)).map(one => this.#part(path, one, remote, deep));
      if (from + MANY < size) {
        parts.push({path: `${path}/…`, name: `${count(MANY)} more of ${count(size)}`, remote: null, parent: remote, property: null, deep, open: false, parts: null, more: from + MANY});
      }
      return parts;
    }
    const {properties, internalProperties} = await remote.getAllProperties(false, true);
    const own = (properties ?? []).filter(one => one.isOwn !== false || one.getter === undefined);
    const shown = own.filter(one => one.name !== '__proto__' && (one.isOwn || one.value));
    const sorted = size ? shown.sort((a, b) => Number(b.enumerable) - Number(a.enumerable)) : shown;
    return [
      ...sorted.map(one => this.#part(path, one, remote, deep)),
      ...(internalProperties ?? []).filter(one => one.name !== '[[Prototype]]' || !remote.description?.startsWith('Scope')).map(one => ({...this.#part(path, one, remote, deep), quiet: true})),
    ];
  }

  async #unfold(one: Part): Promise<void> {
    if (!one.remote || !this.#holds(one)) {
      return;
    }
    one.open = true;
    this.#open.add(one.path);
    one.parts = await this.#inside(one.remote, one.path, one.deep + 1);
    this.#list();
    for (const inner of one.parts) {
      if (this.#open.has(inner.path)) {
        void this.#unfold(inner);
      }
    }
  }

  #holds(one: Part): boolean {
    const {remote} = one;
    return Boolean(remote && remote.hasChildren && remote.type !== 'string' && remote.subtype !== 'null');
  }

  async #watch(): Promise<void> {
    const frame = this.#frame;
    const expressions = this.#watches.get();
    if (!frame) {
      this.#watched = [];
      return;
    }
    const out: Part[] = [];
    for (const [index, expression] of expressions.entries()) {
      const one: Part = {path: `Watch/${expression}`, name: expression, remote: null, parent: null, property: null, deep: 0, open: false, parts: null, watch: index};
      const answer = await frame.sdkFrame.evaluate({
        expression,
        objectGroup: 'stopped-watch',
        generatePreview: true,
        silent: true,
        returnByValue: false,
        throwOnSideEffect: true,
      });
      if ('error' in answer) {
        one.wrong = answer.error;
      } else if (answer.exceptionDetails) {
        const text = answer.exceptionDetails.exception?.description?.split('\n')[0] ?? 'It failed';
        one.wrong = /side.effect/i.test(text) ? 'would change something, so it is not run' : text;
      } else {
        one.remote = answer.object;
      }
      out.push(one);
    }
    if (this.#frame !== frame) {
      return;
    }
    this.#watched = out;
    this.#list();
    for (const one of out) {
      if (this.#open.has(one.path)) {
        void this.#unfold(one);
      }
    }
  }

  #list(): void {
    if (this.#typing) {
      return;
    }
    const lines: Line[] = [];
    const stack = this.#stack;
    if (stack) {
      lines.push({kind: 'title', text: 'Call stack'});
      const frames = (list: readonly StackTrace.StackTrace.Frame[], name: string, own: boolean): void => {
        const folds = list.some(frame => !frame.uiSourceCode?.isIgnoreListed());
        let waiting: StackTrace.StackTrace.Frame[] = [];
        const flush = (): void => {
          if (!waiting.length) {
            return;
          }
          const group = `${name} ${lines.length - waiting.length}`;
          const open = this.#libraries.has(group) || !folds;
          if (folds) {
            lines.push({kind: 'library', text: waiting.length === 1 ? '1 library call' : `${waiting.length} library calls`, group});
          }
          if (open) {
            lines.push(...waiting.map(frame => ({kind: 'frame' as const, frame, own: own ? frame as StackTrace.StackTrace.DebuggableFrame : undefined})));
          }
          waiting = [];
        };
        for (const frame of list) {
          if (frame.uiSourceCode?.isIgnoreListed()) {
            waiting.push(frame);
            continue;
          }
          flush();
          lines.push({kind: 'frame', frame, own: own ? frame as StackTrace.StackTrace.DebuggableFrame : undefined});
        }
        flush();
      };
      frames(stack.syncFragment.frames, 'now', true);
      stack.asyncFragments.forEach((fragment, index) => {
        if (fragment.frames.length) {
          lines.push({kind: 'after', text: `after ${fragment.description || 'waiting'}`});
          frames(fragment.frames, `after ${index}`, false);
        }
      });
    }
    stack && lines.push({kind: 'gap'});
    lines.push({kind: 'title', text: 'Variables', group: 'watch'});
    const add = (list: readonly Part[]): void => {
      for (const one of list) {
        lines.push({kind: one.more === undefined ? 'part' : 'more', part: one});
        if (one.open && one.parts) {
          one.parts.length ? add(one.parts) : lines.push({kind: 'none', text: 'nothing in it', many: one.deep + 1});
        }
      }
    };
    add(this.#watched);
    add(this.#locals);
    if (!this.#locals.length && this.#frame && this.#rest.length) {
      lines.push({kind: 'none', text: 'No local variables', many: 0});
    }
    add(this.#rest);
    this.#lines = lines;
    this.#rows.fill(lines.length);
  }

  #drawBar(): void {
    const reason = this.#reason;
    const details = this.#details;
    const targets = SDK.TargetManager.TargetManager.instance().models(SDK.DebuggerModel.DebuggerModel);
    const resume = act('Resume', () => action('debugger.toggle-pause'), 'main');
    resume.title = 'Resume script execution';
    const text = reason?.mainText ?? 'Paused';
    const more = press('More', 'dots-horizontal', event => menu(event, list => {
                                                    const first = list.defaultSection();
                                                    first.appendItem('Step, also into what is asynchronous', () => action('debugger.step'), {jslogContext: 'step'});
                                                    reason?.onDisableBreakpoint && first.appendItem('Disable this breakpoint', () => reason.onDisableBreakpoint?.(), {jslogContext: 'disable'});
                                                    reason?.onNeverPauseHere && first.appendItem('Never pause here', () => reason.onNeverPauseHere?.(), {jslogContext: 'never'});
                                                    const model = details?.debuggerModel;
                                                    first.appendItem('Resume, and ignore all breakpoints for half a second', () => {
                                                      model?.skipAllPausesUntilReloadOrTimeout(500);
                                                      action('debugger.toggle-pause');
                                                    }, {jslogContext: 'long-resume'});
                                                    first.appendItem('Terminate this script', () => {
                                                      void model?.runtimeModel().terminateExecution();
                                                      action('debugger.toggle-pause');
                                                    }, {jslogContext: 'terminate'});
                                                    list.clipboardSection().appendItem('Copy call stack', () => copy(this.#asText()), {jslogContext: 'copy'});
                                                    if (targets.length > 1) {
                                                      const threads = list.viewSection().appendSubMenuItem('Thread', false, 'thread');
                                                      for (const one of targets) {
                                                        threads.defaultSection().appendCheckboxItem(`${one.target().name() || 'Main'}${one.isPaused() ? ', paused' : ''}`, () => UI.Context.Context.instance().setFlavor(SDK.Target.Target, one.target()), {checked: UI.Context.Context.instance().flavor(SDK.Target.Target) === one.target(), jslogContext: 'thread'});
                                                      }
                                                    }
                                                  }));
    put(this.#bar,
        make('div', 's-steps', resume, press('Step over', 'step-over', () => action('debugger.step-over')),
             press('Step into', 'step-into', () => action('debugger.step-into')),
             press('Step out', 'step-out', () => action('debugger.step-out')), make('span', 'r-gap'), more),
        make('div', reason?.errorLike ? 's-reason bad' : 's-reason', make('span', '', text),
             reason?.subText ? make('span', 's-what', reason.subText) :
                 reason?.domBreakpointData ? make('span', 's-what', reason.domBreakpointData.node.simpleSelector()) : null));
  }

  #draw(index: number, row: HTMLElement): void {
    const line = this.#lines[index];
    row.classList.add('s-row', `s-${line.kind}`);
    row.toggleAttribute('data-chosen', index === this.#chosen);
    switch (line.kind) {
      case 'title':
        put(row, make('span', '', line.text), line.group === 'watch' && press('Watch an expression', 'plus', () => this.#write(-1)));
        return;
      case 'after':
      case 'none':
        row.style.paddingLeft = `${12 + (line.many ?? 0) * 14 + (line.kind === 'none' && line.many ? 16 : 0)}px`;
        put(row, line.text);
        return;
      case 'library': {
        const chevron = make('button', 'r-chevron', glyph('chevron-right'));
        chevron.toggleAttribute('data-open', this.#libraries.has(line.group as string));
        put(row, chevron, line.text);
        return;
      }
      case 'more':
        row.style.paddingLeft = `${28 + (line.part?.deep ?? 0) * 14}px`;
        put(row, make('button', 's-link', line.part?.name));
        return;
      case 'frame': {
        const frame = line.frame as StackTrace.StackTrace.Frame;
        const place = frame.uiSourceCode?.uiLocation(frame.line, frame.column).linkText() ?? '';
        row.toggleAttribute('data-now', line.own !== undefined && line.own.sdkFrame === this.#frame?.sdkFrame);
        put(row, make('span', 's-name', UI.UIUtils.beautifyFunctionName(frame.name ?? '')), make('span', 's-place', place));
        row.title = frame.uiSourceCode ? `${frame.uiSourceCode.url()}:${frame.line + 1}:${frame.column + 1}` : '';
        return;
      }
      case 'part':
        this.#drawPart(row, line.part as Part);
        return;
      default:
    }
  }

  #drawPart(row: HTMLElement, one: Part): void {
    row.style.paddingLeft = `${8 + one.deep * 14}px`;
    const holds = this.#holds(one);
    const chevron = make('button', 'r-chevron', holds && glyph('chevron-right'));
    chevron.tabIndex = -1;
    chevron.toggleAttribute('data-open', one.open);
    const isScope = one.parent === null && one.watch === undefined;
    if (isScope) {
      row.classList.add('s-scope');
      put(row, chevron, make('span', 's-scope-name', one.name));
      return;
    }
    const key = make('span', one.watch !== undefined ? 'r-key s-expression' : one.quiet ? 'r-key s-quiet' : 'r-key', one.name);
    const colon = make('span', 'r-colon', ':');
    if (one.wrong) {
      put(row, chevron, key, colon, make('span', 'r-value s-wrong', one.wrong));
      return;
    }
    if (!one.remote) {
      const getter = one.property?.getter;
      const button = getter ? make('button', 's-link', 'get') : make('span', 's-quiet', 'not set yet');
      button.title = getter ? 'Call the getter' : '';
      put(row, chevron, key, colon, button);
      return;
    }
    const [text, kind] = tell(one.remote);
    const value = make('span', `r-value ${kind}`, text.length > 2000 ? text.slice(0, 2000) : text);
    this.#now.set(one.path, text);
    const before = this.#before.get(one.path);
    if (before !== undefined && before !== text) {
      value.classList.add('s-changed');
      value.title = `It was ${before}`;
    }
    put(row, chevron, key, colon, value);
  }

  #press(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const line = this.#lines[index];
    if (!line || typing(event) || line.kind === 'title' || line.kind === 'gap') {
      return;
    }
    this.#choose(index);
    if (event.button !== 0) {
      return;
    }
    if (line.kind === 'frame') {
      this.#go(line);
      return;
    }
    if (line.kind === 'library') {
      const group = line.group as string;
      this.#libraries.delete(group) || this.#libraries.add(group);
      this.#list();
      return;
    }
    const one = line.part;
    if (line.kind === 'more' && one?.parent && one.more !== undefined) {
      void this.#more(one);
      return;
    }
    const on = event.composedPath()[0];
    if (one && on instanceof HTMLElement && on.matches('.s-link')) {
      void this.#get(one);
      return;
    }
    if (one && (one.parent === null && one.watch === undefined || event.composedPath().some(each => each instanceof HTMLElement && each.matches('.r-chevron')))) {
      event.preventDefault();
      this.#rows.element.focus();
      this.#toggle(one);
    }
  }

  #go(line: Line): void {
    if (line.own) {
      this.#select(line.own);
      this.#rows.redraw();
      return;
    }
    const frame = line.frame;
    const place: Workspace.UISourceCode.UILocation|undefined = frame?.uiSourceCode?.uiLocation(frame.line, frame.column);
    place && void Common.Revealer.reveal(place);
  }

  #toggle(one: Part): void {
    if (one.open) {
      one.open = false;
      this.#open.delete(one.path);
      this.#list();
    } else {
      void this.#unfold(one);
    }
  }

  async #more(one: Part): Promise<void> {
    const holder = [...this.#watched, ...this.#locals, ...this.#rest].flatMap(function all(each: Part): Part[] {
      return [each, ...(each.parts ?? []).flatMap(all)];
    }).find(each => each.parts?.includes(one));
    if (!holder?.parts || !one.parent) {
      return;
    }
    const next = await this.#inside(one.parent, holder.path, one.deep, one.more);
    holder.parts.splice(holder.parts.indexOf(one), 1, ...next);
    this.#list();
  }

  async #get(one: Part): Promise<void> {
    if (!one.parent) {
      return;
    }
    const answer = await one.parent.callFunction(function(this: Record<string, unknown>, name: string) {
      return this[name];
    }, [{value: one.name}]);
    if (answer.object && !answer.wasThrown) {
      const found = await one.parent.callFunction(function(this: Record<string, unknown>, name: string) {
        return {value: this[name]};
      }, [{value: one.name}]);
      const inner = await found.object?.getOwnProperties(true);
      one.remote = inner?.properties?.[0]?.value ?? answer.object;
    } else {
      one.wrong = answer.object?.description?.split('\n')[0] ?? 'It failed';
    }
    this.#rows.redraw();
  }

  #choose(index: number): void {
    this.#rows.row(this.#chosen)?.removeAttribute('data-chosen');
    this.#chosen = index;
    this.#rows.row(index)?.setAttribute('data-chosen', '');
  }

  #double(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const line = this.#lines[index];
    const target = event.composedPath()[0];
    if (line?.kind !== 'part' || !line.part || typing(event) || !(target instanceof HTMLElement)) {
      return;
    }
    if (line.part.watch !== undefined && target.closest('.r-key')) {
      event.preventDefault();
      this.#write(line.part.watch);
    } else if (target.closest('.r-value')) {
      event.preventDefault();
      this.#edit(index);
    }
  }

  #field(row: HTMLElement, old: Element, text: string, go: (text: string) => Promise<string|null>): void {
    const field = make('input', 'r-type');
    field.value = text;
    field.spellcheck = false;
    this.#typing = true;
    old.replaceWith(field);
    field.focus();
    field.select();
    let over = false;
    const end = async(apply: boolean): Promise<void> => {
      if (over) {
        return;
      }
      over = true;
      if (apply && field.value !== text) {
        const wrong = await go(field.value);
        if (wrong) {
          over = false;
          field.toggleAttribute('data-bad', true);
          row.toggleAttribute('data-wrong', true);
          row.dataset.say = wrong;
          return;
        }
      }
      this.#typing = false;
      this.#list();
      this.#rows.element.focus();
    };
    field.addEventListener('keydown', event => {
      event.stopPropagation();
      if (event.key === 'Enter') {
        event.preventDefault();
        void end(true);
      } else if (event.key === 'Escape') {
        event.preventDefault();
        void end(false);
      }
    });
    field.addEventListener('blur', () => void end(!field.hasAttribute('data-bad')));
  }

  #edit(index: number): void {
    const one = this.#lines[index]?.part;
    const row = this.#rows.row(index);
    const value = row?.querySelector('.r-value');
    if (!one?.parent || !one.remote || !row || !value || one.watch !== undefined) {
      return;
    }
    const begin = one.remote.type === 'object' && one.remote.subtype !== 'null' ? '' : tell(one.remote)[0];
    this.#field(row, value, begin, async text => {
      if (!text.trim()) {
        return null;
      }
      const wrong = one.property?.synthetic ? (await one.property.setSyntheticValue(text) ? undefined : 'This can not be changed') :
                                              await one.parent?.setPropertyValue(one.name, text);
      if (wrong) {
        return /const|read only|readonly/i.test(wrong) ? `${one.name} is a const or read-only` : wrong.split('\n')[0];
      }
      this.#details?.debuggerModel.invalidateScopeChains();
      const frame = this.#frame;
      this.#frame = null;
      this.#typing = false;
      this.#enter(frame);
      return null;
    });
  }

  #write(at: number): void {
    const title = this.#lines.findIndex(line => line.group === 'watch');
    const list = this.#watches.get();
    const index = at < 0 ? title : this.#lines.findIndex(line => line.part?.watch === at);
    this.#rows.reveal(index);
    const row = this.#rows.row(index);
    if (!row) {
      return;
    }
    const spot = at < 0 ? make('span') : row.querySelector('.r-key');
    at < 0 && put(row, spot);
    spot && this.#field(row, spot, at < 0 ? '' : list[at], async text => {
      const next = [...list];
      if (at < 0) {
        text.trim() && next.push(text.trim());
      } else if (text.trim()) {
        next[at] = text.trim();
      } else {
        next.splice(at, 1);
      }
      this.#typing = false;
      this.#watches.set(next);
      return null;
    });
    const field = row.querySelector('input');
    field && (field.placeholder = 'Expression');
  }

  async #whole(one: Part): Promise<string> {
    const {remote} = one;
    if (!remote) {
      return '';
    }
    if (remote.type === 'string') {
      return String(remote.value);
    }
    if (remote.type !== 'object' || remote.subtype === 'null') {
      return remote.description ?? String(remote.value);
    }
    const text = await remote.callFunctionJSON(function(this: unknown) {
      try {
        return JSON.stringify(this, (_key, value: unknown) => typeof value === 'bigint' ? `${value}n` : value instanceof Map ? [...value] : value instanceof Set ? [...value] : value, 2);
      } catch (wrong) {
        return String(wrong);
      }
    }, []);
    return text ?? remote.description ?? '';
  }

  #asText(): string {
    return this.#lines.filter(line => line.kind === 'frame' || line.kind === 'after').map(line => {
      const frame = line.frame;
      return line.kind === 'after' ? `-- ${line.text}` : `${frame?.name || '(anonymous)'} (${frame?.uiSourceCode?.url() ?? frame?.url ?? ''}:${(frame?.line ?? 0) + 1}:${(frame?.column ?? 0) + 1})`;
    }).join('\n');
  }

  #menu(event: MouseEvent): void {
    const index = this.#rows.indexOf(event);
    const line = this.#lines[index];
    if (!line) {
      return;
    }
    menu(event, list => {
      const clip = list.clipboardSection();
      const one = line.part;
      if (line.kind === 'frame') {
        const own = line.own?.sdkFrame;
        clip.appendItem('Copy call stack', () => copy(this.#asText()), {jslogContext: 'copy'});
        own && list.editSection().appendItem('Restart frame', () => void own.restart(), {disabled: !own.canBeRestarted, jslogContext: 'restart'});
        return;
      }
      if (!one) {
        return;
      }
      if (one.remote) {
        clip.appendItem('Copy value', () => void this.#whole(one).then(copy), {jslogContext: 'copy'});
      }
      clip.appendItem('Copy name', () => copy(one.name), {jslogContext: 'copy'});
      if (one.watch !== undefined) {
        list.editSection().appendItem('Edit expression', () => this.#write(one.watch as number), {jslogContext: 'edit'});
        list.editSection().appendItem('Stop watching it', () => this.#forget(one.watch as number), {jslogContext: 'forget'});
      } else if (one.parent) {
        list.editSection().appendItem('Change value', () => this.#edit(index), {jslogContext: 'edit'});
        one.deep === 0 && list.editSection().appendItem('Watch it', () => this.#watches.set([...this.#watches.get(), one.name]), {jslogContext: 'watch'});
      }
    });
  }

  #forget(at: number): void {
    this.#watches.set(this.#watches.get().filter((_, index) => index !== at));
  }

  #key(event: KeyboardEvent): void {
    if (typing(event)) {
      return;
    }
    const line = this.#lines[this.#chosen];
    const move = (to: number): void => {
      const by = Math.sign(to - this.#chosen) || 1;
      while (this.#lines[to] && ['gap', 'title', 'after'].includes(this.#lines[to].kind)) {
        to += by;
      }
      if (this.#lines[to]) {
        this.#choose(to);
        this.#rows.reveal(to);
      }
    };
    switch (event.key) {
      case 'ArrowDown':
        move(this.#chosen + 1);
        break;
      case 'ArrowUp':
        move(this.#chosen - 1);
        break;
      case 'ArrowRight':
      case 'ArrowLeft':
        if (!line?.part || line.part.open === (event.key === 'ArrowRight')) {
          return;
        }
        this.#toggle(line.part);
        break;
      case 'Enter':
        line?.kind === 'frame' ? this.#go(line) : line?.part?.watch !== undefined ? this.#write(line.part.watch) : this.#edit(this.#chosen);
        break;
      case 'Delete':
      case 'Backspace':
        if (line?.part?.watch === undefined) {
          return;
        }
        this.#forget(line.part.watch);
        break;
      case 'c':
        if (!command(event) || !line?.part || (this.contentElement.getRootNode() as ShadowRoot & {getSelection?: () => Selection | null}).getSelection?.()?.toString()) {
          return;
        }
        void this.#whole(line.part).then(copy);
        break;
      default:
        return;
    }
    event.preventDefault();
    event.stopPropagation();
  }
}

interface Halt {
  name: string;
  place: string;
  on: boolean;
  note?: string;
  set: (on: boolean) => void;
  drop: () => void;
  go?: () => void;
}

const CATEGORY: Record<string, string> = {
  'animation': 'Animation frame',
  'canvas': 'Canvas',
  'clipboard': 'Clipboard',
  'control': 'Form and control',
  'device': 'Device',
  'dom-mutation': 'DOM change',
  'drag-drop': 'Drag and drop',
  'geolocation': 'Location',
  'keyboard': 'Keyboard',
  'load': 'Load',
  'media': 'Media',
  'mouse': 'Mouse',
  'notification': 'Notification',
  'parse': 'Parse',
  'picture-in-picture': 'Picture in picture',
  'pointer': 'Pointer',
  'script': 'Script',
  'timer': 'Timer',
  'touch': 'Touch',
  'trusted-type-violation': 'Trusted Types',
  'web-audio': 'Web Audio',
  'window': 'Window',
  'worker': 'Worker',
  'xhr': 'XHR',
};

function events(): SDK.CategorizedBreakpoint.CategorizedBreakpoint[] {
  return [
    ...SDK.DOMDebuggerModel.DOMDebuggerManager.instance().eventListenerBreakpoints(),
    ...SDK.EventBreakpointsModel.EventBreakpointsManager.instance().eventListenerBreakpoints(),
  ];
}

export class Halts extends UI.Widget.VBox {
  static #one: Halts|null = null;
  readonly #line: HTMLElement;
  readonly #box: HTMLElement;
  #open = false;
  #timer = 0;

  constructor() {
    super({useShadowDom: true});
    this.registerRequiredCSS(Reading.readerStyles, stoppedStyles);
    this.contentElement.classList.add('s-halts');
    this.#line = make('div', 's-fold');
    this.#box = make('div', 's-list');
    put(this.contentElement, this.#line, this.#box);
    const manager = Breakpoints.BreakpointManager.BreakpointManager.instance();
    manager.addEventListener(Breakpoints.BreakpointManager.Events.BreakpointAdded, () => this.#soon());
    manager.addEventListener(Breakpoints.BreakpointManager.Events.BreakpointRemoved, () => this.#soon());
    const settings = Common.Settings.Settings.instance();
    for (const one of [
           SDK.SDKSettings.pauseOnCaughtExceptionSettingDescriptor,
           SDK.SDKSettings.pauseOnUncaughtExceptionSettingDescriptor,
           SDK.SDKSettings.breakpointsActiveSettingDescriptor,
    ]) {
      settings.resolve(one).addChangeListener(() => this.#soon());
    }
    Halts.#one = this;
    void this.#draw();
  }

  static tell(): void {
    if (Halts.#one) {
      Halts.#one.#soon();
    }
  }

  #soon(): void {
    window.clearTimeout(this.#timer);
    this.#timer = window.setTimeout(() => void this.#draw(), 30);
  }

  async #collect(): Promise<Halt[]> {
    const out: Halt[] = [];
    const seen = new Set<unknown>();
    for (const {breakpoint, uiLocation} of Breakpoints.BreakpointManager.BreakpointManager.instance().allBreakpointLocations()) {
      if (seen.has(breakpoint)) {
        continue;
      }
      seen.add(breakpoint);
      const content = await uiLocation.uiSourceCode.requestContentData();
      const line = 'error' in content ? '' : content.textObj.lineCount() > uiLocation.lineNumber ? content.textObj.lineAt(uiLocation.lineNumber) : '';
      const begin = line.length > 300 ? Math.max(0, (uiLocation.columnNumber ?? 0) - 10) : 0;
      const condition = breakpoint.condition() as string;
      out.push({
        name: line.slice(begin, begin + 160).trim() || '(empty line)',
        place: uiLocation.linkText(),
        on: breakpoint.enabled(),
        note: condition ? breakpoint.isLogpoint() ? `logs ${condition.replace(/^\/\*\*.*?\*\/\s*console\.log\((.*)\)$/, '$1')}` : `when ${condition}` : undefined,
        set: on => breakpoint.setEnabled(on),
        drop: () => void breakpoint.remove(false),
        go: () => void Common.Revealer.reveal(uiLocation),
      });
    }
    const settings = Common.Settings.Settings.instance();
    for (const [one, name] of [
           [SDK.SDKSettings.pauseOnUncaughtExceptionSettingDescriptor, 'Uncaught exceptions'],
           [SDK.SDKSettings.pauseOnCaughtExceptionSettingDescriptor, 'Caught exceptions'],
    ] as const) {
      const setting = settings.resolve(one);
      if (setting.get()) {
        out.push({name, place: '', on: true, set: on => setting.set(on), drop: () => setting.set(false)});
      }
    }
    const manager = SDK.DOMDebuggerModel.DOMDebuggerManager.instance();
    for (const [url, on] of manager.xhrBreakpoints()) {
      out.push({
        name: url ? `Requests with “${url}”` : 'Any fetch or XHR',
        place: '',
        on,
        set: next => manager.toggleXHRBreakpoint(url, next),
        drop: () => manager.removeXHRBreakpoint(url),
      });
    }
    for (const one of events()) {
      if (one.enabled()) {
        out.push({name: getLocalizedBreakpointName(one.name), place: CATEGORY[one.category()] ?? '', on: true, set: on => one.setEnabled(on), drop: () => one.setEnabled(false)});
      }
    }
    return out;
  }

  async #draw(): Promise<void> {
    const list = await this.#collect();
    const active = Common.Settings.Settings.instance().resolve(SDK.SDKSettings.breakpointsActiveSettingDescriptor);
    this.element.toggleAttribute('hidden', !list.length);
    if (!list.length) {
      this.#open = false;
      put(this.#line);
      put(this.#box);
      return;
    }
    const fold = make('button', 's-folds', glyph('chevron-right'), list.length === 1 ? '1 breakpoint' : `${count(list.length)} breakpoints`);
    fold.setAttribute('aria-expanded', String(this.#open));
    fold.addEventListener('click', () => {
      this.#open = !this.#open;
      void this.#draw();
    });
    put(this.#line, fold, !active.get() && make('span', 's-off', 'switched off'), make('span', 'r-gap'),
        this.#open && act('Remove all', () => {
          for (const one of list) {
            one.drop();
          }
          this.#soon();
        }, 'quiet'),
        act(active.get() ? 'Switch off' : 'Switch on', () => active.set(!active.get()), 'quiet'));
    put(this.#box, ...(this.#open ? list : []).map(one => {
      const tick = check('', one.on, on => {
        one.set(on);
        this.#soon();
      });
      tick.setAttribute('aria-label', one.name);
      const text = make('button', 's-halt-name', one.name, one.note && make('span', 's-note', one.note));
      text.addEventListener('click', () => one.go?.());
      const row = make('div', 's-halt', tick, text, make('span', 's-place', one.place), press('Remove', 'cross', () => {
                         one.drop();
                         this.#soon();
                       }));
      row.toggleAttribute('data-off', !one.on || !active.get());
      return row;
    }));
  }
}

export function pause(): void {
  action('debugger.toggle-pause');
}

export function pauseOn(event: MouseEvent): void {
  menu(event, list => {
    const settings = Common.Settings.Settings.instance();
    const flip = (section: UI.ContextMenu.Section, name: string, on: boolean, go: () => void): void => {
      section.appendCheckboxItem(name, () => {
        go();
        Halts.tell();
      }, {checked: on, jslogContext: 'pause-on'});
    };
    const first = list.headerSection();
    const any = settings.resolve(SDK.SDKSettings.pauseOnExceptionEnabledSettingDescriptor);
    for (const [one, name] of [
           [SDK.SDKSettings.pauseOnUncaughtExceptionSettingDescriptor, 'Pause on uncaught exceptions'],
           [SDK.SDKSettings.pauseOnCaughtExceptionSettingDescriptor, 'Pause on caught exceptions'],
    ] as const) {
      const setting = settings.resolve(one);
      flip(first, name, setting.get(), () => {
        setting.set(!setting.get());
        any.set(setting.get() || any.get());
      });
    }
    const manager = SDK.DOMDebuggerModel.DOMDebuggerManager.instance();
    const requests = list.defaultSection();
    flip(requests, 'Pause on any fetch or XHR', Boolean(manager.xhrBreakpoints().get('')), () => manager.xhrBreakpoints().has('') ? manager.removeXHRBreakpoint('') : manager.addXHRBreakpoint('', true));
    requests.appendItem('Pause on requests with…', () => ask(event), {jslogContext: 'pause-url'});
    const groups = new Map<string, SDK.CategorizedBreakpoint.CategorizedBreakpoint[]>();
    for (const one of events()) {
      const name = CATEGORY[one.category()];
      if (name) {
        groups.set(name, [...(groups.get(name) ?? []), one]);
      }
    }
    const all = list.overrideSection().appendSubMenuItem('Pause on event', false, 'event');
    for (const [name, group] of [...groups].sort((a, b) => a[0].localeCompare(b[0]))) {
      const inner = all.defaultSection().appendSubMenuItem(name, false, 'events');
      for (const one of group) {
        flip(inner.defaultSection(), getLocalizedBreakpointName(one.name), one.enabled(), () => one.setEnabled(!one.enabled()));
      }
    }
  });
}

function ask(event: MouseEvent): void {
  const pane = new UI.GlassPane.GlassPane('pause-url');
  const host = pane.contentElement.appendChild(document.createElement('div'));
  const root = host.attachShadow({mode: 'open'});
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(Reading.readerStyles + stoppedStyles);
  root.adoptedStyleSheets.push(sheet);
  const input = make('input', 'r-seek s-ask');
  input.placeholder = 'Part of the address';
  const done = (): void => {
    if (input.value.trim()) {
      SDK.DOMDebuggerModel.DOMDebuggerManager.instance().addXHRBreakpoint(input.value.trim(), true);
      Halts.tell();
    }
    pane.hide();
  };
  input.addEventListener('keydown', key => {
    key.stopPropagation();
    if (key.key === 'Enter') {
      done();
    } else if (key.key === 'Escape') {
      pane.hide();
    }
  });
  root.append(make('div', 's-asks', input, act('Pause there', done, 'main')));
  pane.setSizeBehavior(UI.GlassPane.SizeBehavior.MEASURE_CONTENT);
  pane.setContentPosition(Math.max(8, Math.min(event.clientX, window.innerWidth - 340)), event.clientY + 16);
  pane.setOutsideClickCallback(() => pane.hide());
  pane.show(document);
  input.focus();
}
