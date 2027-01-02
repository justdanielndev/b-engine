import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import type * as Protocol from '../../generated/protocol.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

const {act, command, copy, count, glyph, grip, make, mark, menu, press, put, seek, typing} = Reading.Kit;

type Group = 'trouble'|'heading'|'link'|'button'|'field'|'image'|'landmark'|'stop';

interface Found {
  kind: string;
  text: string;
  mend: string;
}

interface One {
  id: string;
  back: Protocol.DOM.BackendNodeId;
  frame: SDK.ResourceTreeModel.ResourceTreeFrame;
  ax: Protocol.Accessibility.AXNode|null;
  role: string;
  name: string;
  deep: number;
  level: number;
  stop: number;
  found: Found[];
}

const NAMES: Record<Group, string> = {
  trouble: 'Problems',
  heading: 'Headings',
  link: 'Links',
  button: 'Buttons',
  field: 'Form fields',
  image: 'Images',
  landmark: 'Landmarks',
  stop: 'Tab order',
};
const GROUPS = Object.keys(NAMES) as Group[];
const FIELDS = new Set(['textbox', 'searchbox', 'combobox', 'listbox', 'checkbox', 'radio', 'switch', 'slider', 'spinbutton', 'Date', 'DateTime', 'ColorWell', 'InputTime']);
const LANDMARKS = new Set(['banner', 'complementary', 'contentinfo', 'form', 'main', 'navigation', 'region', 'search']);
const BUTTONS = new Set(['button', 'menuitem', 'menuitemcheckbox', 'menuitemradio', 'tab', 'DisclosureTriangle', 'PopUpButton']);
const LINES = new Set(['InlineTextBox', 'LineBreak']);

const rest = (): Promise<void> => new Promise(go => window.setTimeout(go));

function scan(): Array<[Element, string, string, string]> {
  const out: Array<[Element, string, string, string]> = [];
  const shown = (one: Element): boolean => one.checkVisibility({visibilityProperty: true, opacityProperty: true});
  const colour = (text: string): number[]|null => {
    const parts = /^rgba?\(([\d.]+), ([\d.]+), ([\d.]+)(?:, ([\d.]+))?\)$/.exec(text);
    return parts ? [Number(parts[1]), Number(parts[2]), Number(parts[3]), parts[4] === undefined ? 1 : Number(parts[4])] : null;
  };
  const light = (one: number[]): number => {
    const [r, g, b] = one.map(part => part / 255).map(part => part <= 0.04045 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4);
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
  };
  const over = (top: number[], below: number[]): number[] => [0, 1, 2].map(at => top[at] * top[3] + below[at] * (1 - top[3])).concat(1);
  const ground = (from: Element): number[]|null => {
    const layers: number[][] = [];
    for (let one: Element|null = from; one; one = one.parentElement ?? (one.getRootNode() as ShadowRoot).host ?? null) {
      const style = getComputedStyle(one);
      const paint = colour(style.backgroundColor);
      if (style.backgroundImage !== 'none' || !paint) {
        return null;
      }
      if (paint[3] > 0) {
        layers.push(paint);
      }
      if (paint[3] === 1) {
        return layers.reduceRight((below, top) => over(top, below));
      }
    }
    return [...layers, [255, 255, 255, 1]].reduceRight((below, top) => over(top, below));
  };
  const begun = performance.now();
  const walker = document.createTreeWalker(document.body ?? document, NodeFilter.SHOW_TEXT);
  const seen = new Set<Element>();
  while (walker.nextNode() && performance.now() - begun < 600 && out.length < 300) {
    const one = walker.currentNode.parentElement;
    if (!one || seen.has(one) || !walker.currentNode.nodeValue?.trim() || one.closest('script, style, noscript, template')) {
      continue;
    }
    seen.add(one);
    if (!shown(one) || one.closest(':disabled, [aria-disabled="true"], [aria-hidden="true"]')) {
      continue;
    }
    const style = getComputedStyle(one);
    const ink = colour(style.color);
    const below = ink && ground(one);
    if (!ink || !below) {
      continue;
    }
    const [a, b] = [light(over(ink, below)), light(below)];
    const ratio = (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
    const size = parseFloat(style.fontSize);
    const need = size >= 24 || (size >= 18.66 && Number(style.fontWeight) >= 700) ? 3 : 4.5;
    if (ratio < need) {
      out.push([one, 'contrast', `Contrast ${(Math.floor(ratio * 100) / 100).toFixed(2)} : 1, needs ${need} : 1`, `The text is ${style.color} on ${`rgb(${below.slice(0, 3).map(Math.round).join(', ')})`}.`]);
    }
  }
  const root = document.documentElement;
  if (!root.getAttribute('lang')) {
    out.push([root, 'lang', 'The page names no language', 'A screen reader then guesses how to pronounce it. It needs lang on <html>, such as lang="en".']);
  }
  if (!document.title.trim()) {
    out.push([root, 'title', 'The page has no title', 'The title is the first thing that is read out.']);
  }
  const ids = new Map<string, Element>();
  for (const one of document.querySelectorAll('[id]')) {
    ids.has(one.id) || ids.set(one.id, one);
  }
  for (const name of ['aria-labelledby', 'aria-describedby', 'aria-controls', 'aria-owns', 'aria-activedescendant']) {
    for (const one of document.querySelectorAll(`[${name}]`)) {
      const lost = (one.getAttribute(name) ?? '').split(/\s+/).filter(id => id && !ids.has(id));
      if (lost.length && (name !== 'aria-controls' || one.getAttribute('aria-expanded') === 'true')) {
        out.push([one, 'reference', `${name} leads nowhere`, `There is no element with the id ${lost.join(', ')}.`]);
      }
    }
  }
  for (const one of document.querySelectorAll('label[for]')) {
    const id = one.getAttribute('for') ?? '';
    if (id && !ids.has(id)) {
      out.push([one, 'reference', 'This label belongs to nothing', `There is no element with the id ${id}.`]);
    }
  }
  for (const one of document.querySelectorAll<HTMLElement>('[tabindex]')) {
    if (one.tabIndex > 0) {
      out.push([one, 'order', `tabindex ${one.tabIndex} jumps the queue`, 'It comes before everything else on the page. 0 leaves it where it stands.']);
    }
  }
  for (const one of document.querySelectorAll<HTMLElement>('[aria-hidden="true"] :is(a[href], button, input, select, textarea, [tabindex]), :is(a[href], button, input, select, textarea, [tabindex])[aria-hidden="true"]')) {
    if (one.tabIndex >= 0 && !one.matches(':disabled') && shown(one)) {
      out.push([one, 'hidden', 'Hidden from screen readers, but reached with Tab', 'Somebody lands there and hears nothing. Take out aria-hidden, or add tabindex="-1".']);
    }
  }
  return out;
}

function skipped(): number {
  let many = 0;
  for (const one of document.querySelectorAll('*')) {
    if (one.firstElementChild && getComputedStyle(one).contentVisibility === 'auto' && !one.firstElementChild.checkVisibility({contentVisibilityAuto: true})) {
      ++many;
    }
  }
  return many;
}

function stops(): Element[] {
  const out: HTMLElement[] = [];
  const walk = (root: ParentNode): void => {
    for (const one of root.querySelectorAll<HTMLElement>('*')) {
      if (one.tabIndex >= 0 && !one.matches(':disabled, body, html') && one.checkVisibility({visibilityProperty: true}) &&
          !(one instanceof HTMLInputElement && one.type === 'radio' && !one.checked && one.name && document.querySelector(`input[type=radio][name="${CSS.escape(one.name)}"]:checked`)) &&
          !one.closest('[inert]') && (one.matches('a[href], area[href], button, input, select, textarea, iframe, summary, audio[controls], video[controls], [tabindex]') || one.isContentEditable)) {
        out.push(one);
      }
      one.shadowRoot && walk(one.shadowRoot);
    }
  };
  walk(document);
  return [...out.filter(one => one.tabIndex > 0).sort((a, b) => a.tabIndex - b.tabIndex), ...out.filter(one => one.tabIndex === 0)];
}

export class Reach extends UI.Panel.Panel {
  static #one: Reach|null = null;
  readonly #switches: HTMLElement;
  readonly #rows: Reading.Rows.Rows;
  readonly #side: HTMLElement;
  readonly #note: HTMLElement = make('div', 'k-note');
  readonly #filter: HTMLInputElement;
  #all: One[] = [];
  #lines: One[] = [];
  #group: Group|null = null;
  #query = '';
  #chosen = '';
  #shown = false;
  #busy = false;
  #again = false;
  #timer = 0;
  #last = -5000;
  #missing = 0;
  #twice = false;
  #typing = false;
  #wide = 0;
  #high = 0;

  private constructor() {
    super('accessibility', true);
    this.registerRequiredCSS(Reading.readerStyles, Reading.tableStyles);
    this.contentElement.classList.add('k-panel');
    this.#filter = seek('Filter roles and names', text => {
      this.#query = text.trim();
      this.#refresh();
    });
    this.#switches = make('div', 'k-switches');
    this.#rows = new Reading.Rows.Rows(26, (index, row) => this.#draw(index, row));
    this.#rows.element.classList.add('k-rows');
    this.#side = make('div', 'k-side');
    const list = make('div', 'k-list', this.#rows.element);
    const split = make('div', 'k-split', list,
                       grip(() => this.#narrow(), () => this.#narrow() ? this.#side.offsetHeight : this.#side.offsetWidth, size => {
                         if (this.#narrow()) {
                           this.#high = Math.max(120, Math.min(size, this.contentElement.clientHeight - 200));
                         } else {
                           this.#wide = Math.max(240, Math.min(size, this.contentElement.clientWidth - 220));
                         }
                         this.#fit();
                       }), this.#side);
    split.style.setProperty('--k-columns', 'minmax(0, 1fr)');
    put(this.contentElement, make('div', 'k-top', this.#filter, press('Read again', 'refresh', () => void this.#read())), this.#switches, this.#note, split);
    const element = this.#rows.element;
    element.addEventListener('mousedown', event => {
      const one = this.#lines[this.#rows.indexOf(event)];
      one && this.#choose(one, event.button === 0);
    });
    element.addEventListener('dblclick', event => {
      const one = this.#lines[this.#rows.indexOf(event)];
      one && void this.#reveal(one);
    });
    element.addEventListener('mousemove', event => {
      const one = this.#lines[this.#rows.indexOf(event)];
      if (one) {
        new SDK.DOMModel.DeferredDOMNode(one.frame.resourceTreeModel().target(), one.back).highlight();
      }
    });
    element.addEventListener('mouseleave', () => SDK.OverlayModel.OverlayModel.hideDOMNodeHighlight(SDK.TargetManager.TargetManager.instance()));
    element.addEventListener('contextmenu', event => {
      const one = this.#lines[this.#rows.indexOf(event)];
      one && menu(event, items => {
        items.revealSection().appendItem('Show in Elements', () => void this.#reveal(one), {jslogContext: 'reveal'});
        items.clipboardSection().appendItem('Copy name', () => copy(one.name), {jslogContext: 'copy'});
        items.clipboardSection().appendItem(`Copy this list of ${count(this.#lines.length)}`, () => copy(this.#lines.map(each => `${this.#group ? '' : '  '.repeat(each.deep)}${each.role} “${each.name}”${each.found.map(found => `\t${found.text}`).join('')}`).join('\n')), {jslogContext: 'copy'});
      });
    });
    this.contentElement.addEventListener('keydown', event => this.#key(event));
    new ResizeObserver(() => this.#fit()).observe(this.contentElement);
  }

  static instance(): Reach {
    Reach.#one ??= new Reach();
    return Reach.#one;
  }

  override focus(): void {
    this.#filter.focus();
  }

  override wasShown(): void {
    super.wasShown();
    const manager = SDK.TargetManager.TargetManager.instance();
    manager.addModelListener(SDK.DOMModel.DOMModel, SDK.DOMModel.Events.DOMMutated, this.#soon, this);
    manager.addModelListener(SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged, this.#soon, this);
    this.#twice = false;
    void this.#read();
  }

  override willHide(): void {
    super.willHide();
    const manager = SDK.TargetManager.TargetManager.instance();
    manager.removeModelListener(SDK.DOMModel.DOMModel, SDK.DOMModel.Events.DOMMutated, this.#soon, this);
    manager.removeModelListener(SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged, this.#soon, this);
    SDK.OverlayModel.OverlayModel.hideDOMNodeHighlight(manager);
  }

  #soon(): void {
    if (this.#all.length < 4000) {
      window.clearTimeout(this.#timer);
      this.#timer = window.setTimeout(() => void this.#read(), Math.max(600, this.#last + 5000 - performance.now()));
    }
  }

  #narrow(): boolean {
    return this.contentElement.clientWidth < 640;
  }

  #fit(): void {
    const narrow = this.#narrow();
    this.contentElement.toggleAttribute('data-narrow', narrow);
    this.#side.style.width = narrow ? '' : `${this.#wide || Math.max(300, this.contentElement.clientWidth * 0.46)}px`;
    this.#side.style.height = narrow ? `${this.#high || this.contentElement.clientHeight * 0.5}px` : '';
  }

  async #read(): Promise<void> {
    if (this.#busy) {
      this.#again = true;
      return;
    }
    this.#busy = true;
    if (!this.#all.length) {
      this.contentElement.toggleAttribute('data-empty', true);
      this.#rows.element.dataset.say = 'Reading the page';
    }
    const all: One[] = [];
    this.#missing = 0;
    try {
      for (const model of SDK.TargetManager.TargetManager.instance().models(SDK.ResourceTreeModel.ResourceTreeModel)) {
        for (const frame of model.frames()) {
          all.push(...await this.#frame(frame));
        }
      }
    } catch {
    }
    await rest();
    this.#all = all;
    this.#busy = false;
    this.#last = performance.now();
    this.#refresh();
    if (!this.#typing && this.#shown) {
      const one = all.find(each => each.id === this.#chosen);
      one ? void this.#detail(one) : this.#close();
    }
    if (!this.#twice) {
      this.#twice = true;
      window.setTimeout(() => void this.#read(), 1200);
    }
    if (this.#again) {
      this.#again = false;
      this.#soon();
    }
  }

  async #frame(frame: SDK.ResourceTreeModel.ResourceTreeFrame): Promise<One[]> {
    const target = frame.resourceTreeModel().target();
    const answer = await target.accessibilityAgent().invoke_getFullAXTree({frameId: frame.id});
    if (answer.getError() || !answer.nodes.length) {
      return [];
    }
    const nodes = new Map(answer.nodes.map(node => [node.nodeId, node]));
    const out: One[] = [];
    const byBack = new Map<number, One>();
    const stack: Array<[Protocol.Accessibility.AXNode, number]> = [[answer.nodes[0], 0]];
    let begun = performance.now();
    while (stack.length) {
      if (performance.now() - begun > 12) {
        await rest();
        begun = performance.now();
      }
      const [node, deep] = stack.pop() as [Protocol.Accessibility.AXNode, number];
      const role = String(node.role?.value ?? '');
      const name = String(node.name?.value ?? '').trim();
      const plain = node.ignored || LINES.has(role) || role === 'none' || (role === 'generic' && !name) || (role === 'StaticText' && !name);
      if (!plain && node.backendDOMNodeId !== undefined) {
        const level = Number(node.properties?.find(one => String(one.name) === 'level')?.value.value ?? 0);
        const one: One = {id: `${frame.id} ${node.backendDOMNodeId}`, back: node.backendDOMNodeId, frame, ax: node, role, name, deep, level, stop: 0, found: []};
        const parent = out.findLast(each => each.deep < deep);
        if (role !== 'StaticText' || parent?.name !== name) {
          out.push(one);
          byBack.set(one.back, one);
        }
      }
      if (role === 'StaticText') {
        continue;
      }
      for (const child of [...node.childIds ?? []].reverse()) {
        const next = nodes.get(child);
        next && stack.push([next, plain ? deep : deep + 1]);
      }
    }
    await rest();
    this.#judge(out);
    const world = await target.pageAgent().invoke_createIsolatedWorld({frameId: frame.id, worldName: 'DevToolsReach'});
    if (world.getError()) {
      return out;
    }
    const ask = async(code: string): Promise<Protocol.Runtime.PropertyDescriptor[]> => {
      const list = await target.runtimeAgent().invoke_callFunctionOn({functionDeclaration: code, executionContextId: world.executionContextId, silent: true, objectGroup: 'reach'});
      if (list.getError() || !list.result.objectId) {
        return [];
      }
      const {result} = await target.runtimeAgent().invoke_getProperties({objectId: list.result.objectId, ownProperties: true});
      return (result ?? []).filter(one => /^\d+$/.test(one.name));
    };
    const back = async(objectId: string|undefined): Promise<Protocol.DOM.Node|null> => {
      const node = objectId ? await target.domAgent().invoke_describeNode({objectId: objectId as Protocol.Runtime.RemoteObjectId}) : null;
      return !node || node.getError() ? null : node.node;
    };
    const missing = await target.runtimeAgent().invoke_callFunctionOn({functionDeclaration: skipped.toString(), executionContextId: world.executionContextId, silent: true, returnByValue: true});
    this.#missing += missing.getError() ? 0 : Number(missing.result.value) || 0;
    const order = await ask(stops.toString());
    const nodesInOrder: Array<Protocol.DOM.Node|null> = [];
    for (let at = 0; at < Math.min(2000, order.length); at += 100) {
      nodesInOrder.push(...await Promise.all(order.slice(at, at + 100).map(one => back(one.value?.objectId))));
      await rest();
    }
    nodesInOrder.forEach((node, index) => {
      const one = node && byBack.get(node.backendNodeId);
      if (one) {
        one.stop = index + 1;
      }
    });
    const found = await ask(scan.toString());
    for (const each of found) {
      const {result} = await target.runtimeAgent().invoke_getProperties({objectId: each.value?.objectId as Protocol.Runtime.RemoteObjectId, ownProperties: true});
      const part = (name: string): Protocol.Runtime.RemoteObject|undefined => result.find(one => one.name === name)?.value;
      const node = await back(part('0')?.objectId);
      if (!node) {
        continue;
      }
      let one = byBack.get(node.backendNodeId);
      if (!one) {
        one = {id: `${frame.id} ${node.backendNodeId}`, back: node.backendNodeId, frame, ax: null, role: `<${node.localName}>`, name: '', deep: 0, level: 0, stop: 0, found: []};
        byBack.set(one.back, one);
        out.push(one);
      }
      one.found.push({kind: String(part('1')?.value), text: String(part('2')?.value), mend: String(part('3')?.value)});
    }
    void target.runtimeAgent().invoke_releaseObjectGroup({objectGroup: 'reach'});
    return out;
  }

  #judge(list: One[]): void {
    let level = 0;
    for (const one of list) {
      if (one.role === 'heading') {
        if (!one.name) {
          one.found.push({kind: 'name', text: 'An empty heading', mend: 'It is read out as a heading without a word.'});
        } else if (level && one.level > level + 1) {
          one.found.push({kind: 'heading', text: `Heading ${one.level} follows heading ${level}`, mend: `A level is left out. Who goes from heading to heading thinks something is missing.`});
        }
        level = one.level;
      }
      if (one.name) {
        continue;
      }
      if (one.role === 'image' || one.role === 'img') {
        one.found.push({kind: 'name', text: 'An image without a text', mend: 'It needs alt with what it shows, or alt="" when it only decorates.'});
      } else if (one.role === 'link' || BUTTONS.has(one.role)) {
        one.found.push({kind: 'name', text: `A ${one.role === 'link' ? 'link' : 'button'} without a name`, mend: `A screen reader says only “${one.role === 'link' ? 'link' : 'button'}”. Text inside names it, or aria-label when there is only an icon.`});
      } else if (FIELDS.has(one.role)) {
        one.found.push({kind: 'name', text: 'A field without a label', mend: 'It needs a <label> around it or with for, or aria-label.'});
      }
    }
  }

  #in(one: One, group: Group): boolean {
    switch (group) {
      case 'trouble':
        return one.found.length > 0;
      case 'heading':
        return one.role === 'heading';
      case 'link':
        return one.role === 'link';
      case 'button':
        return BUTTONS.has(one.role);
      case 'field':
        return FIELDS.has(one.role);
      case 'image':
        return one.role === 'image' || one.role === 'img';
      case 'landmark':
        return LANDMARKS.has(one.role);
      case 'stop':
        return one.stop > 0;
    }
  }

  #refresh(): void {
    const need = this.#query.toLowerCase();
    const fit = this.#all.filter(one => !need || one.name.toLowerCase().includes(need) || one.role.toLowerCase().includes(need) ||
                                     one.found.some(found => found.text.toLowerCase().includes(need)));
    const button = (group: Group|null, name: string, many: number): HTMLElement => {
      const one = make('button', 'k-switch', name, make('span', '', count(many)));
      one.setAttribute('aria-pressed', String(this.#group === group));
      one.addEventListener('click', () => {
        this.#group = this.#group === group ? null : group;
        this.#refresh();
      });
      return one;
    };
    put(this.#switches, button(null, 'All', fit.length), ...GROUPS.map(group => {
      const many = fit.filter(one => this.#in(one, group)).length;
      return many > 0 || this.#group === group ? button(group, NAMES[group], many) : null;
    }));
    put(this.#note, ...(this.#missing ? [`${count(this.#missing)} parts are not drawn yet (content-visibility: auto). The browser tells screen readers nothing of what is in them.`] : []));
    const group = this.#group;
    this.#lines = group ? fit.filter(one => this.#in(one, group)) : fit;
    if (group === 'stop') {
      this.#lines.sort((a, b) => a.stop - b.stop);
    }
    this.contentElement.toggleAttribute('data-empty', !this.#lines.length);
    this.#rows.element.dataset.say = need ? `Nothing with “${this.#query}”` : group === 'trouble' ? 'No problems found' : 'There is nothing to read on this page';
    this.#rows.fill(this.#lines.length);
  }

  #draw(index: number, row: HTMLElement): void {
    const one = this.#lines[index];
    if (!one) {
      return;
    }
    row.classList.add('k-row');
    row.toggleAttribute('data-chosen', one.id === this.#chosen);
    const flat = this.#group !== null || this.#query !== '';
    const role = one.role === 'heading' ? `heading ${one.level}` : one.role === 'StaticText' ? 'text' : one.role === 'RootWebArea' ? 'page' : one.role === 'LabelText' ? 'label' : one.role;
    const line = make('span', 'k-ax', this.#group === 'stop' && make('span', 'k-number', String(one.stop)), make('span', 'k-role', ...mark(role, this.#query)),
                      make('span', 'k-text', ...mark(one.name, this.#query)),
                      one.found.length > 0 && make('span', 'k-found', glyph('warning'), make('span', '', one.found.map(found => found.text).join(', '))));
    line.style.paddingLeft = flat ? '' : `${Math.min(one.deep, 14) * 14}px`;
    put(row, line);
  }

  #choose(one: One, open: boolean): void {
    this.#chosen = one.id;
    this.#rows.redraw();
    if (open || this.#shown) {
      void this.#detail(one);
    }
  }

  #close(): void {
    this.#shown = false;
    this.contentElement.toggleAttribute('data-side', false);
    put(this.#side);
  }

  async #node(one: One): Promise<SDK.DOMModel.DOMNode|null> {
    const model = one.frame.resourceTreeModel().target().model(SDK.DOMModel.DOMModel);
    const nodes = await model?.pushNodesByBackendIdsToFrontend(new Set([one.back]));
    return nodes?.get(one.back) ?? null;
  }

  async #reveal(one: One): Promise<void> {
    const node = await this.#node(one);
    node && await Common.Revealer.reveal(node);
  }

  async #detail(one: One): Promise<void> {
    const target = one.frame.resourceTreeModel().target();
    const [answer, node] = await Promise.all([target.accessibilityAgent().invoke_getPartialAXTree({backendNodeId: one.back, fetchRelatives: false}), this.#node(one)]);
    if (this.#chosen !== one.id || this.#typing) {
      return;
    }
    const ax = answer.getError() ? one.ax : answer.nodes[0] ?? one.ax;
    this.#shown = true;
    this.contentElement.toggleAttribute('data-side', true);
    const facts = make('div', 'k-fields');
    const fact = (name: string, value: string, quiet = ''): void => {
      value && facts.append(make('span', 'k-label', name), make('span', 'k-fact', value, quiet && make('span', 'r-hint', quiet)));
    };
    const element = node?.nodeType() === 3 ? node.parentNode : node;
    fact('Name', String(ax?.name?.value ?? ''), ax?.name ? this.#from(ax.name) : '');
    for (const source of ax?.name?.sources ?? []) {
      if (source.superseded && source.value?.value) {
        fact('', String(source.value.value), `${this.#origin(source)}, not used`);
      } else if (source.invalid) {
        fact('', source.attribute ?? '', source.invalidReason ?? 'not valid');
      }
    }
    fact('Role', one.role === 'StaticText' ? 'text' : one.role, element?.getAttribute('role') ? 'from the attribute role' : element ? `from <${element.localName()}>` : '');
    fact('Description', String(ax?.description?.value ?? ''));
    fact('Value', String(ax?.value?.value ?? ''));
    const states = (ax?.properties ?? []).filter(each => each.value.value !== undefined && each.value.value !== '' && each.value.value !== false && each.value.value !== 'false');
    for (const each of states) {
      const value = each.value.type === 'idref' || each.value.type === 'idrefList' || each.value.type === 'nodeList' ?
          (each.value.relatedNodes ?? []).map(related => related.text ?? related.idref ?? '').join(', ') :
          String(each.value.value);
      fact(each.name.replace(/([a-z])([A-Z])/g, '$1 $2').replace(/^./, first => first.toUpperCase()), value === 'true' ? 'yes' : value);
    }
    one.stop && fact('Tab order', `${one.stop} of ${this.#all.filter(each => each.stop > 0).length}`);
    if (ax?.ignored) {
      fact('Left out', 'Screen readers do not get it', (ax.ignoredReasons ?? []).map(each => String(each.name)).join(', '));
    }
    const title = make('span', 'k-name k-title', element ? element.simpleSelector() : one.role);
    put(this.#side,
        make('div', 'k-bar', title, press('Show in Elements', 'select-element', () => void this.#reveal(one)), press('Close', 'cross', () => {
               this.#chosen = '';
               this.#close();
               this.#rows.redraw();
             })),
        make('div', 'k-scroll',
             ...one.found.map(found => make('div', 'k-reason', glyph('warning'), make('div', '', make('div', 'k-strong', found.text), found.mend))),
             facts, element && this.#attributes(element, one)));
  }

  #origin(source: Protocol.Accessibility.AXValueSource): string {
    switch (source.type) {
      case 'attribute':
        return `from ${source.attribute ?? 'an attribute'}`;
      case 'contents':
        return 'from its text';
      case 'placeholder':
        return 'from the placeholder';
      case 'relatedElement':
        return source.nativeSource ? `from its ${source.nativeSource}` : `from ${source.attribute ?? 'another element'}`;
    }
    return '';
  }

  #from(name: Protocol.Accessibility.AXValue): string {
    const source = name.sources?.find(each => !each.superseded && each.value?.value);
    return source ? this.#origin(source) : '';
  }

  #attributes(node: SDK.DOMModel.DOMNode, one: One): HTMLElement {
    const box = make('div', 'k-fields');
    const wrong = make('div', 'k-wrong');
    const list = node.attributes().filter(each => /^(aria-.*|role|alt|title|tabindex|lang|for|placeholder|hidden|inert)$/.test(each.name));
    const field = (name: string, value: string, fresh = false): void => {
      const input = make('input', 'k-field');
      input.value = value;
      input.spellcheck = false;
      input.setAttribute('aria-label', name || 'Value');
      const label = fresh ? make('input', 'k-field') : make('span', 'k-label', name);
      if (label instanceof HTMLInputElement) {
        label.placeholder = 'aria-label';
        label.setAttribute('aria-label', 'Attribute');
        input.placeholder = 'Value';
      }
      const end = (): void => {
        const key = label instanceof HTMLInputElement ? label.value.trim() : name;
        this.#typing = false;
        if (!key || input.value === value && !fresh || (fresh && !input.value)) {
          return;
        }
        value = input.value;
        node.setAttributeValue(key, value, error => {
          put(wrong, ...(error ? [glyph('warning'), error] : []));
          error || window.setTimeout(() => void this.#read(), 60);
        });
      };
      for (const each of label instanceof HTMLInputElement ? [label, input] : [input]) {
        each.addEventListener('focus', () => {
          this.#typing = true;
        });
        each.addEventListener('blur', () => {
          this.#typing = false;
          each === input && end();
        });
        each.addEventListener('keydown', event => {
          event.stopPropagation();
          if (event.key === 'Enter') {
            event.preventDefault();
            each === label ? input.focus() : input.blur();
          } else if (event.key === 'Escape') {
            input.value = value;
            each.blur();
          }
        });
      }
      box.append(label, fresh ? input : make('span', 'k-pair', input, press(`Remove ${name}`, 'cross', () => void node.removeAttribute(name).then(() => window.setTimeout(() => void this.#read(), 60)))));
    };
    for (const each of list) {
      field(each.name, each.value);
    }
    const plus = act('Add an attribute', () => {
      plus.remove();
      field('', '', true);
      box.querySelector<HTMLInputElement>('input.k-field:nth-last-child(2)')?.focus();
    }, 'quiet');
    return make('div', 'k-own', make('div', 'k-head-line', 'Attributes'), wrong, box, make('div', 'k-more', one.ax || list.length ? plus : null));
  }

  #key(event: KeyboardEvent): void {
    if (command(event) && event.key === 'f') {
      event.preventDefault();
      event.stopPropagation();
      this.#filter.focus();
      this.#filter.select();
      return;
    }
    const inFilter = event.composedPath()[0] === this.#filter;
    if (inFilter && event.key === 'Escape' && this.#filter.value) {
      event.stopPropagation();
      this.#filter.value = this.#query = '';
      this.#refresh();
      return;
    }
    if (typing(event) && !(inFilter && event.key === 'ArrowDown')) {
      return;
    }
    const at = this.#lines.findIndex(one => one.id === this.#chosen);
    const by = {ArrowDown: 1, ArrowUp: -1, PageDown: this.#rows.page(), PageUp: -this.#rows.page(), Home: -Infinity, End: Infinity}[event.key];
    if (by !== undefined) {
      const index = Math.max(0, Math.min(this.#lines.length - 1, at + by));
      const one = this.#lines[index];
      this.#rows.element.focus();
      one && this.#choose(one, false);
      this.#rows.reveal(index);
    } else if (event.key === 'Enter' && at >= 0) {
      void this.#reveal(this.#lines[at]);
    } else if (event.key === ' ' && at >= 0) {
      void this.#detail(this.#lines[at]);
    } else if (event.key === 'Escape' && this.#shown) {
      this.#close();
    } else {
      return;
    }
    event.preventDefault();
    event.stopPropagation();
  }
}
