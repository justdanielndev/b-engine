import * as SDK from '../../core/sdk/sdk.js';
import type * as Protocol from '../../generated/protocol.js';
import * as Components from '../../ui/legacy/components/utils/utils.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

const {copy, glyph, make, menu, put} = Reading.Kit;

const linkifier = new Components.Linkifier.Linkifier(40);

interface Made {
  stack: Protocol.Runtime.StackTrace;
  target: SDK.Target.Target;
}

function clock(ms: number): string {
  const date = new Date(ms);
  const two = (value: number): string => String(value).padStart(2, '0');
  return `${two(date.getHours())}:${two(date.getMinutes())}:${two(date.getSeconds())}.${String(date.getMilliseconds()).padStart(3, '0')}`;
}

function shown(value: string|undefined, kind: string): string {
  return value === undefined ? 'null' : kind === 'childList' ? value : JSON.stringify(value);
}

async function madeBy(one: Protocol.DOM.NodeChange, target: SDK.Target.Target): Promise<Made|null> {
  if (!one.stack) {
    return null;
  }
  const id = JSON.parse(one.stack) as Protocol.Runtime.StackTraceId;
  const model = id.debuggerId ? await SDK.DebuggerModel.DebuggerModel.modelForDebuggerId(id.debuggerId) :
                                target.model(SDK.DebuggerModel.DebuggerModel);
  const stack = await model?.fetchAsyncStackTrace(id);
  return model && stack ? {stack: {...stack, description: ''}, target: model.target()} : null;
}

export class Mutations extends UI.Widget.VBox {
  #node: SDK.DOMModel.DOMNode|null = null;
  #turn = 0;
  readonly #open = new Set<string>();

  constructor() {
    super({useShadowDom: true});
    this.registerRequiredCSS(Reading.readerStyles, Reading.causeStyles);
    this.contentElement.classList.add('m-list');
    this.contentElement.tabIndex = -1;
  }

  override wasShown(): void {
    super.wasShown();
    UI.Context.Context.instance().addFlavorChangeListener(SDK.DOMModel.DOMNode, this.#chosen, this);
    this.#chosen();
  }

  override willHide(): void {
    super.willHide();
    UI.Context.Context.instance().removeFlavorChangeListener(SDK.DOMModel.DOMNode, this.#chosen, this);
    this.#watch(null);
  }

  #chosen(): void {
    this.#open.clear();
    this.#watch(UI.Context.Context.instance().flavor(SDK.DOMModel.DOMNode));
    void this.#draw();
  }

  #watch(node: SDK.DOMModel.DOMNode|null): void {
    const names = [
      SDK.DOMModel.Events.AttrModified,
      SDK.DOMModel.Events.AttrRemoved,
      SDK.DOMModel.Events.CharacterDataModified,
      SDK.DOMModel.Events.ChildNodeCountUpdated,
      SDK.DOMModel.Events.NodeInserted,
      SDK.DOMModel.Events.NodeRemoved,
    ] as const;
    for (const name of names) {
      this.#node?.domModel().removeEventListener(name, this.#again, this);
      node?.domModel().addEventListener(name, this.#again, this);
    }
    this.#node = node;
  }

  #again(): void {
    if (!this.#turn) {
      this.#turn = window.setTimeout(() => {
        this.#turn = 0;
        void this.#draw();
      }, 200);
    }
  }

  async #draw(): Promise<void> {
    const node = this.#node;
    if (!node) {
      put(this.contentElement);
      return;
    }
    const target = node.domModel().target();
    const found = await target.domAgent().invoke_getLastChanges({nodeId: node.id});
    const list = found.getError() ? [] : [...found.changes].reverse();
    const now = Date.now();
    const made = await Promise.all(list.map(one => madeBy(one, target)));
    const rows = await Promise.all(list.map((one, at) => this.#row(one, now, made[at])));
    if (node !== this.#node) {
      return;
    }
    const marked = this.contentElement.getComponentSelection();
    if (marked && !marked.isCollapsed) {
      this.#again();
      return;
    }
    put(this.contentElement, ...(rows.length ? rows.flat() : [make('div', 'm-none', 'No mutations')]));
  }

  async #row(one: Protocol.DOM.NodeChange, now: number, made: Made|null): Promise<HTMLElement[]> {
    const key = `${one.kind} ${one.name}`;
    const frame = Reading.Cause.ownFrame(made?.stack);
    const link = made && frame &&
        linkifier.linkifyScriptLocation(
            made.target, frame.scriptId, frame.url as never, frame.lineNumber, {columnNumber: frame.columnNumber});
    const [before, after] = [one.partial ? '' : shown(one.before, one.kind), shown(one.after, one.kind)];
    const row = make('div', 'm-row', glyph('chevron-right', made ? '' : 'none'), make('span', 'm-time', clock(now - one.age)),
                     make('span', 'm-what', one.kind), make('span', 'm-from', link),
                     make('div', 'm-value', one.name && make('b', '', one.name), one.name && ' ',
                          ...(one.stack === undefined ? [] : [before, make('i', '', ' → '), after])));
    row.addEventListener('contextmenu', event => menu(event, list => {
                                          const marked = this.contentElement.getComponentSelection()?.toString();
                                          const clip = list.clipboardSection();
                                          marked && clip.appendItem('Copy selection', () => copy(marked), {jslogContext: 'copy'});
                                          clip.appendItem('Copy old value', () => copy(one.before ?? ''), {jslogContext: 'copy'});
                                          clip.appendItem('Copy new value', () => copy(one.after ?? ''), {jslogContext: 'copy'});
                                          clip.appendItem('Copy', () => copy(`${clock(now - one.age)} ${key.trim()} ${`${before} → ${after}`.trim()}${link ? ' ' + link.innerText : ''}`),
                                                          {jslogContext: 'copy'});
                                        }));
    if (!made) {
      return [row];
    }
    const inside = make('div');
    row.setAttribute('role', 'button');
    const draw = async(): Promise<void> => {
      const on = this.#open.has(key);
      row.setAttribute('aria-expanded', String(on));
      put(inside, on && await Reading.Cause.cause(made.stack, made.target));
    };
    row.addEventListener('click', event => {
      const marked = this.contentElement.getComponentSelection();
      if ((event.target as Element).closest('.devtools-link, .link') || (marked && !marked.isCollapsed)) {
        return;
      }
      this.#open.has(key) ? this.#open.delete(key) : this.#open.add(key);
      void draw();
    });
    await draw();
    return [row, inside];
  }
}
