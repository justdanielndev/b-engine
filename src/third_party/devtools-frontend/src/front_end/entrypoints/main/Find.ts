import * as Common from '../../core/common/common.js';
import * as Host from '../../core/host/host.js';
import * as Root from '../../core/root/root.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as TextUtils from '../../core/text_utils/text_utils.js';
import * as Logs from '../../models/logs/logs.js';
import * as Workspace from '../../models/workspace/workspace.js';
import * as NetworkForward from '../../panels/network/forward/forward.js';
import * as QuickOpen from '../../ui/legacy/components/quick_open/quick_open.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';
import * as SettingsUI from '../../ui/settings/settings.js';

import findStyles from './find.css.js';

const {glyph, make, press, put, count} = Reading.Kit;

type Kind = 'elements'|'sources'|'network'|'resources'|'console'|'commands';
interface Turn {
  text: string;
  find: RegExp;
  plain: boolean;
  only: string[];
  alive: () => boolean;
  rest: () => Promise<void>;
}

const NAMES: Record<Kind, string> = {
  elements: 'Elements',
  sources: 'Files',
  network: 'Requests',
  resources: 'Storage',
  console: 'Console',
  commands: 'Commands',
};
const KINDS = Object.keys(NAMES) as Kind[];
const FEW = 5;
const HIGH = 26;
const EACH = 10_000;
const MOST = 200_000;
const SLICE = 8;

interface Hit {
  text: () => string;
  place: string;
  named?: boolean;
  go: () => unknown;
  over?: (on: boolean) => void;
  code?: boolean;
}

interface Group {
  hits: Hit[];
  done: boolean;
  more: boolean;
  next: (() => void)|null;
  nextName: string;
}

interface Head {
  kind: Kind;
}

interface Kept {
  find: (text: string, fits: (text: string) => boolean,
         tell: (found: Array<{id: string, place: string, key: string, value: string}>) => boolean) => Promise<void>;
  reach: (id: string, text: string) => Promise<void>;
}

interface Consoled {
  reach: (message: SDK.ConsoleModel.ConsoleMessage) => Promise<void>;
}

const groups = new Map<Kind, Group>();
const options = {
  'match-case': false,
  'match-whole-word': false,
  'regular-expression': false,
};
let input: HTMLInputElement;
let box: HTMLElement;
let sheet: HTMLElement;
let rows: Reading.Rows.Rows;
let lines: Array<Hit|Head|Kind> = [];
let chosen = -1;
let turn = 0;
let waiting = 0;
let frame = 0;
let wide: Kind|null = null;
let first: Kind|null = null;
let wrong = '';
let mark: RegExp|null = null;
let lit: Hit|null = null;

const empty = (): Group => ({hits: [], done: false, more: false, next: null, nextName: ''});
const isHit = (line: Hit|Head|Kind|undefined): line is Hit => typeof line === 'object' && 'go' in line;

function pattern(text: string): RegExp {
  const source = options['regular-expression'] ? text : text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  return new RegExp(options['match-whole-word'] ? `(?<![\\w$])(?:${source})(?![\\w$])` : source,
                    options['match-case'] ? 'gm' : 'gim');
}

function order(): Kind[] {
  const front = first ?? UI.InspectorView.InspectorView.instance().tabbedPane.selectedTabId;
  return [...KINDS].sort((a, b) => Number(b === front) - Number(a === front));
}

function lay(): void {
  frame = 0;
  const held = isHit(lines[chosen]) ? lines[chosen] : null;
  lines = [];
  for (const kind of order()) {
    const group = groups.get(kind);
    if (!group || (!group.hits.length && !group.next)) {
      continue;
    }
    const all = wide === kind || (KINDS.every(one => one === kind || !groups.get(one)?.hits.length));
    lines.push({kind});
    const show = all ? group.hits : group.hits.slice(0, FEW);
    for (const hit of show) {
      lines.push(hit);
    }
    if (show.length < group.hits.length || group.next) {
      lines.push(kind);
    }
  }
  chosen = held ? lines.indexOf(held) : -1;
  if (chosen < 0) {
    chosen = lines.findIndex(isHit);
  }
  const busy = [...groups.values()].some(group => !group.done);
  rows.fill(lines.length);
  rows.element.style.height = `${lines.length * HIGH}px`;
  sheet.dataset.say = wrong || (lines.length || busy ? '' : 'No results');
  sheet.toggleAttribute('data-empty', !lines.length);
  sheet.toggleAttribute('data-busy', busy);
}

function soon(): void {
  frame ||= window.setTimeout(lay, 60);
}

function marked(text: string): HTMLElement {
  const out = make('span', 'f-text');
  let at = 0;
  if (mark) {
    mark.lastIndex = 0;
    for (let hit = mark.exec(text), many = 0; hit?.[0] && many < 20; hit = mark.exec(text), ++many) {
      out.append(text.slice(at, hit.index), make('mark', '', hit[0]));
      at = hit.index + hit[0].length;
    }
  }
  out.append(text.slice(at));
  return out;
}

function draw(index: number, row: HTMLElement): void {
  const line = lines[index];
  if (line === undefined) {
    return;
  }
  if (typeof line === 'string') {
    const group = groups.get(line) ?? empty();
    const all = wide === line || group.hits.length <= FEW;
    row.classList.add('f-more');
    row.append(all ? group.nextName : `All ${count(group.hits.length)}${group.more ? '+' : ''}`);
  } else if (isHit(line)) {
    row.classList.add('f-hit');
    row.toggleAttribute('data-code', Boolean(line.code));
    row.append(marked(line.text()), make('span', 'f-place', make('bdi', '', line.place)));
    row.toggleAttribute('data-brief', line.place.length < 20);
    row.toggleAttribute('data-named', Boolean(line.named));
    row.title = line.place;
  } else {
    const group = groups.get(line.kind) ?? empty();
    row.classList.add('f-head');
    row.append(NAMES[line.kind], make('span', 'f-count', `${count(group.hits.length)}${group.more ? '+' : ''}`));
  }
  row.toggleAttribute('data-chosen', index === chosen);
}

function light(hit: Hit|null): void {
  if (lit !== hit) {
    lit?.over?.(false);
    lit = hit;
    hit?.over?.(true);
  }
}

function open(): void {
  if (sheet.hidden) {
    sheet.hidden = false;
    if (UI.Motion.ready()) {
      UI.Motion.play(sheet, [{opacity: 0, transform: 'translateY(-6px)'}, {opacity: 1, transform: 'none'}], 160);
    }
  }
}

function close(): void {
  ++turn;
  window.clearTimeout(waiting);
  light(null);
  if (sheet.hidden) {
    return;
  }
  if (!UI.Motion.ready()) {
    sheet.hidden = true;
    return;
  }
  const now = turn;
  void UI.Motion.play(sheet, [{opacity: 1}, {opacity: 0}], 120).finished.then(() => {
    if (now === turn) {
      sheet.hidden = true;
    }
  }, () => {});
}

function go(index: number): void {
  const line = lines[index];
  if (line === undefined) {
    return;
  }
  if (isHit(line)) {
    chosen = index;
    close();
    input.blur();
    void line.go();
    return;
  }
  const kind = typeof line === 'string' ? line : line.kind;
  const group = groups.get(kind);
  if (wide === kind && typeof line === 'string') {
    group?.next?.();
    return;
  }
  wide = wide === kind ? null : kind;
  if (wide && group && group.hits.length <= FEW) {
    group.next?.();
  }
  lay();
}

function step(by: number): void {
  let at = chosen;
  do {
    at += by;
  } while (lines[at] !== undefined && typeof lines[at] === 'object' && !isHit(lines[at]));
  if (lines[at] !== undefined) {
    chosen = at;
    rows.reveal(at);
    for (let index = 0; index < lines.length && index < at + 60; ++index) {
      rows.row(index)?.toggleAttribute('data-chosen', index === at);
    }
    const line = lines[at];
    light(isHit(line) ? line : null);
  }
}

function add(kind: Kind, now: Turn, hits: Hit[], more = false): void {
  const group = groups.get(kind);
  if (!now.alive() || !group) {
    return;
  }
  for (const hit of hits) {
    group.hits.push(hit);
  }
  group.more ||= more;
  soon();
}

function told(now: Turn, text: string): boolean {
  now.find.lastIndex = 0;
  return now.find.test(text);
}

function around(text: string, at: number, size: number): string {
  const from = Math.max(text.lastIndexOf('\n', at - 1) + 1, at - 32);
  const end = text.indexOf('\n', at + size);
  return text.slice(from, Math.min(end < 0 ? text.length : end, at + size + 200)).trimStart();
}

function spots(now: Turn, text: string): Array<[number, number]> {
  const out: Array<[number, number]> = [];
  now.find.lastIndex = 0;
  for (let hit = now.find.exec(text); hit && out.length < EACH; hit = now.find.exec(text)) {
    if (!hit[0]) {
      ++now.find.lastIndex;
      continue;
    }
    out.push([hit.index, hit[0].length]);
  }
  return out;
}

const COMMANDS = ['sources.search', 'quick-open.show', 'quick-open.show-command-menu'];

async function commands(now: Turn): Promise<void> {
  const provider = new QuickOpen.CommandMenu.CommandMenuProvider();
  provider.attach();
  const need = now.text.toLowerCase();
  const found: Array<[number, Hit]> = [];
  for (let index = 0; index < provider.itemCount(); ++index) {
    const [category, name, tags] = provider.itemKeyAt(index).split('\0');
    if (COMMANDS.includes(provider.jslogContextAt(index))) {
      continue;
    }
    const title = name.replace(/^Show /, '').replace(/^Application$/, 'Storage');
    const at = title.toLowerCase().indexOf(need);
    if (need && at < 0 && !told(now, name) && !tags.toLowerCase().includes(need)) {
      continue;
    }
    const all = provider.itemKeyAt(index);
    found.push([
      (need ? at === 0 ? 0 : at > 0 ? 1 : 2 : 0) + (category === 'Panel' ? 0 : category === 'Appearance' ? 9 : 3),
      {
        text: () => title,
        place: category,
        named: true,
        go: () => {
          const again = new QuickOpen.CommandMenu.CommandMenuProvider();
          again.attach();
          for (let one = 0; one < again.itemCount(); ++one) {
            if (again.itemKeyAt(one) === all) {
              again.selectItem(one, '');
              break;
            }
          }
        },
      },
    ]);
  }
  add('commands', now, found.sort((a, b) => a[0] - b[0]).map(one => one[1]));
}

function written(node: SDK.DOMModel.DOMNode): string {
  if (node.nodeType() !== Node.ELEMENT_NODE) {
    return node.nodeValue().trim().replace(/\s+/g, ' ');
  }
  const attributes = node.attributes().map(({name, value}) => value ? ` ${name}="${value}"` : ` ${name}`).join('');
  return `<${node.nodeNameInCorrectCase()}${attributes}>`;
}

function element(now: Turn, node: SDK.DOMModel.DOMNode): Hit {
  const text = written(node);
  const parent = node.nodeType() === Node.ELEMENT_NODE ? node : node.parentNode;
  const id = parent?.getAttribute('id');
  return {
    text: () => {
      now.find.lastIndex = 0;
      const at = now.find.exec(text)?.index ?? 0;
      return at > 60 ? text.slice(at - 32, at + 260) : text.slice(0, 300);
    },
    place: parent ? parent.nodeNameInCorrectCase() + (id ? `#${id}` : '') : '',
    go: () => Common.Revealer.reveal(node),
    over: on => on ? node.highlight() : SDK.OverlayModel.OverlayModel.hideDOMNodeHighlight(SDK.TargetManager.TargetManager.instance()),
    code: true,
  };
}

const WALK = `(source, flags) => {
  const find = new RegExp(source, flags.replace('g', ''));
  const out = [];
  const walk = root => {
    const all = document.createTreeWalker(root, 1 | 4 | 128);
    for (let node = all.currentNode; node; node = all.nextNode()) {
      if (node.nodeType === 1) {
        if (find.test('<' + node.localName + [...node.attributes].map(one => ' ' + one.name + '="' + one.value + '"').join('') + '>')) {
          out.push(node);
        }
        if (node.shadowRoot) {
          walk(node.shadowRoot);
        }
      } else if (node.nodeType !== 9 && node.nodeType !== 11 && find.test(node.nodeValue)) {
        out.push(node);
      }
      if (out.length >= 2000) {
        return;
      }
    }
  };
  walk(document);
  return out;
}`;

async function walked(now: Turn, model: SDK.DOMModel.DOMModel): Promise<void> {
  const target = model.target();
  const runtime = target.runtimeAgent();
  for (const one of target.model(SDK.ResourceTreeModel.ResourceTreeModel)?.frames() ?? []) {
    const world = await target.pageAgent().invoke_createIsolatedWorld({frameId: one.id, worldName: 'find'});
    if (world.getError() || !now.alive()) {
      continue;
    }
    const answer = await runtime.invoke_evaluate({
      expression: `(${WALK})(${JSON.stringify(now.find.source)}, ${JSON.stringify(now.find.flags)})`,
      contextId: world.executionContextId,
      objectGroup: 'find',
    });
    const list = answer.getError() ? undefined : answer.result.objectId;
    if (!list) {
      continue;
    }
    const all = await runtime.invoke_getProperties({objectId: list, ownProperties: true});
    for (const property of all.getError() ? [] : all.result) {
      if (!now.alive()) {
        break;
      }
      if (property.value?.subtype === 'node' && property.value.objectId) {
        const node = await model.pushNodeToFrontend(property.value.objectId);
        if (node) {
          add('elements', now, [element(now, node)]);
        }
      }
    }
  }
  void runtime.invoke_releaseObjectGroup({objectGroup: 'find'});
}

async function elements(now: Turn): Promise<void> {
  const exact = options['match-case'] || options['match-whole-word'];
  for (const model of SDK.TargetManager.TargetManager.instance().models(SDK.DOMModel.DOMModel)) {
    await model.requestDocument();
    if (!now.alive()) {
      return;
    }
    if (!now.plain) {
      await walked(now, model);
      continue;
    }
    const answer = await model.agent.invoke_performSearch({query: now.text, includeUserAgentShadowDOM: false});
    if (answer.getError()) {
      continue;
    }
    const {searchId, resultCount} = answer;
    for (let from = 0; from < resultCount && now.alive(); from += 200) {
      const part = await model.agent.invoke_getSearchResults(
          {searchId, fromIndex: from, toIndex: Math.min(resultCount, from + 200)});
      const nodes = (part.getError() ? [] : part.nodeIds).map(id => model.nodeForId(id)).filter(node => node !== null);
      add('elements', now, nodes.filter(node => !exact || told(now, written(node))).map(node => element(now, node)));
      if (from >= EACH) {
        add('elements', now, [], true);
        break;
      }
      await now.rest();
    }
    void model.agent.invoke_discardSearchResults({searchId});
  }
}

const meant = (now: Turn, url: string): boolean => now.only.every(
    one => one.startsWith('-') ? !url.toLowerCase().includes(one.slice(1)) : url.toLowerCase().includes(one));

function named(file: Workspace.UISourceCode.UISourceCode): string {
  const name = file.displayName();
  return document.documentElement.dataset.code && (name === '(index)' || name.endsWith('/')) ? 'index.html' : name;
}

function files(): Workspace.UISourceCode.UISourceCode[] {
  const every = Common.Settings.Settings.instance()
                    .resolve(SettingsUI.SourcesSettings.searchInAnonymousAndContentScriptsSettingDescriptor)
                    .get();
  const all = Workspace.Workspace.WorkspaceImpl.instance()
                  .projects()
                  .filter(project => project.type() !== Workspace.Workspace.projectTypes.Service &&
                              project.type() !== Workspace.Workspace.projectTypes.Formatter &&
                              (every ||
                               (project.type() !== Workspace.Workspace.projectTypes.Debugger &&
                                project.type() !== Workspace.Workspace.projectTypes.ContentScripts)))
                  .flatMap(project => [...project.uiSourceCodes()]);
  const site = SDK.TargetManager.TargetManager.instance().primaryPageTarget()?.inspectedURL() ?? '';
  const host = Common.ParsedURL.ParsedURL.fromString(site as Parameters<typeof Common.ParsedURL.ParsedURL.fromString>[0])
                   ?.securityOrigin() ??
      '-';
  const ignored = Workspace.IgnoreListManager.IgnoreListManager.instance();
  const far = (one: Workspace.UISourceCode.UISourceCode): number =>
      (ignored.isUserOrSourceMapIgnoreListedUISourceCode(one) ? 4 : 0) +
      (one.project().type() === Workspace.Workspace.projectTypes.ContentScripts ? 2 : 0) +
      (one.url().startsWith(host) || one.contentType().isFromSourceMap() ? 0 : 1);
  return all.map(one => [far(one), one] as const).sort((a, b) => a[0] - b[0]).map(one => one[1]);
}

async function inFile(now: Turn, file: Workspace.UISourceCode.UISourceCode): Promise<number> {
  const data = file.isDirty() ? file.workingCopyContentData() : await file.requestContentData();
  if (!now.alive() || TextUtils.ContentData.ContentData.isError(data) || !data.isTextContent) {
    return 0;
  }
  const text = data.textObj;
  const full = text.value();
  const found = spots(now, full);
  const name = named(file);
  add('sources', now, found.map(([at, size]) => {
    const spot = (): [number, number] => {
      const ends = text.lineEndings();
      let [low, high] = [0, ends.length - 1];
      while (low < high) {
        const middle = (low + high) >> 1;
        if (ends[middle] < at) {
          low = middle + 1;
        } else {
          high = middle;
        }
      }
      return [low, at - (low ? ends[low - 1] + 1 : 0)];
    };
    return {
      text: () => around(full, at, size),
      get place() {
        const [line, column] = spot();
        return `${name}:${line + 1}${column > 400 ? `:${column + 1}` : ''}`;
      },
      go: () => {
        const [line, column] = spot();
        const range = new TextUtils.TextRange.TextRange(line, column, line, column + size);
        return Common.Revealer.reveal(new Workspace.UISourceCode.UILocationRange(file, range));
      },
      code: true,
    };
  }), found.length >= EACH);
  return found.length;
}

async function sources(now: Turn): Promise<void> {
  const all = files().filter(file => meant(now, file.url()));
  const [, path, line, column] = /^(.*?)(?::(\d+))?(?::(\d+))?$/.exec(now.text) ?? [];
  const need = (now.plain ? path : '').toLowerCase();
  const names: Array<[number, Hit]> = [];
  for (const file of all) {
    const name = named(file);
    const at = need ? name.toLowerCase().indexOf(need) : -1;
    if (!now.text || at >= 0 || (need && file.url().toLowerCase().includes(need)) || (!now.plain && told(now, file.url()))) {
      names.push([
        at === 0 ? 0 : at > 0 ? 1 : 2,
        {
          text: () => around(name, Math.max(0, at), need.length),
          place: file.url().replace(/^https?:\/\//, ''),
          go: () => Common.Revealer.reveal(
              file.uiLocation(Math.max(0, Number(line ?? 1) - 1), Math.max(0, Number(column ?? 1) - 1))),
        },
      ]);
    }
  }
  add('sources', now, names.sort((a, b) => a[0] - b[0]).map(one => one[1]));
  if (!now.text) {
    return;
  }
  const left: Workspace.UISourceCode.UISourceCode[] = [];
  let many = 0;
  const read = async(list: Workspace.UISourceCode.UISourceCode[], any: boolean): Promise<void> => {
    for (const file of list) {
      if (!now.alive()) {
        return;
      }
      if (many > MOST) {
        add('sources', now, [], true);
        return;
      }
      if (!file.contentType().isTextType()) {
        continue;
      }
      if (!any && file.contentType().isFromSourceMap() && !file.contentLoaded() &&
          typeof (await file.requestMetadata())?.contentSize !== 'number') {
        left.push(file);
        continue;
      }
      many += await inFile(now, file);
      await now.rest();
    }
  };
  await read(all, false);
  const group = groups.get('sources');
  if (left.length && group && now.alive()) {
    group.nextName = `Load ${count(left.length)} more file${left.length === 1 ? '' : 's'}`;
    group.next = () => {
      group.next = null;
      void read(left, true).then(soon);
    };
    soon();
  }
}

async function network(now: Turn): Promise<void> {
  const have = new Set(files().filter(file => !file.contentType().isFromSourceMap()).map(file => file.url() as string));
  const all = now.text ? Logs.NetworkLog.NetworkLog.instance().requests().filter(one => meant(now, one.url())) : [];
  const Place = NetworkForward.UIRequestLocation.UIRequestLocation;
  for (const request of all) {
    const name = request.name();
    const near = (text: string): string => {
      now.find.lastIndex = 0;
      return around(text, now.find.exec(text)?.index ?? 0, 0);
    };
    const hit = (text: string, place: string, to: NetworkForward.UIRequestLocation.UIRequestLocation): void =>
        add('network', now, [{text: () => near(text), place, go: () => Common.Revealer.reveal(to)}]);
    if (told(now, request.url())) {
      hit(request.url(), request.requestMethod, Place.urlMatch(request));
    }
    for (const header of request.requestHeaders()) {
      if (told(now, `${header.name}: ${header.value}`)) {
        hit(`${header.name}: ${header.value}`, name, Place.requestHeaderMatch(request, header));
      }
    }
    for (const header of request.responseHeaders) {
      if (told(now, `${header.name}: ${header.value}`)) {
        hit(`${header.name}: ${header.value}`, name, Place.responseHeaderMatch(request, header));
      }
    }
    await now.rest();
    if (!now.alive()) {
      return;
    }
  }
  const queue = [...all];
  const work = async(): Promise<void> => {
    for (let request = queue.shift(); request && now.alive(); request = queue.shift()) {
      const one = request;
      const sent = await one.requestFormData();
      if (sent) {
        add('network', now, spots(now, sent).map(([at, size]) => ({
                                                   text: () => around(sent, at, size),
                                                   place: one.name(),
                                                   go: () => Common.Revealer.reveal(
                                                       Place.tab(one, NetworkForward.UIRequestLocation.UIRequestTabs.PAYLOAD)),
                                                   code: true,
                                                 })));
      }
      if (!one.finished || !one.contentType().isTextType() || have.has(one.url())) {
        continue;
      }
      const data = await one.requestContentData();
      if (TextUtils.ContentData.ContentData.isError(data) || !data.isTextContent) {
        continue;
      }
      const text = data.text;
      const found = spots(now, text);
      add('network', now, found.map(([at, size]) => ({
                                      text: () => around(text, at, size),
                                      place: one.name(),
                                      go: () => {
                                        const before = text.slice(0, at).split('\n');
                                        const line = before.length - 1;
                                        const column = before[line].length;
                                        return Common.Revealer.reveal(Place.bodyMatch(
                                            one, new TextUtils.ContentProvider.SearchMatch(
                                                     line, text.split('\n')[line], column, size)));
                                      },
                                      code: true,
                                    })), found.length >= EACH);
      await now.rest();
    }
  };
  await Promise.all(Array.from({length: 6}, work));
}

async function resources(now: Turn): Promise<void> {
  const panel = await UI.ViewManager.ViewManager.instance().view('resources').widget() as unknown as Kept;
  await panel.find(now.plain ? now.text : '', text => told(now, text), found => {
    add('resources', now, found.map(one => ({
                                      text: () => {
                                        now.find.lastIndex = 0;
                                        const at = now.find.exec(one.value)?.index ?? 0;
                                        return `${one.key}  ${one.value.slice(Math.max(0, at - 32), at + 260)}`;
                                      },
                                      place: one.place,
                                      go: async () => {
                                        await UI.ViewManager.ViewManager.instance().showView('resources', true);
                                        await panel.reach(one.id, now.text);
                                      },
                                      code: true,
                                    })));
    return now.alive();
  });
}

async function messages(now: Turn): Promise<void> {
  const all = SDK.ConsoleModel.ConsoleModel.allMessagesUnordered(SDK.TargetManager.TargetManager.instance());
  for (const message of all.sort((a, b) => b.timestamp - a.timestamp)) {
    const text = [message.messageText, ...(message.parameters ?? []).map(one => typeof one === 'string' ? one : String(one.value ?? one.description ?? ''))]
                     .filter((one, at, list) => list.indexOf(one) === at)
                     .join(' ');
    if (told(now, text)) {
      now.find.lastIndex = 0;
      const at = now.find.exec(text)?.index ?? 0;
      add('console', now, [{
            text: () => around(text, at, 0),
            place: message.url ? `${message.url.split('/').pop()}:${message.line + 1}` : message.level ?? '',
            go: async () => {
              await UI.ViewManager.ViewManager.instance().showView('console', true);
              const panel = await UI.ViewManager.ViewManager.instance().view('console').widget() as unknown as Consoled;
              await panel.reach(message);
            },
            code: true,
          }]);
    }
    await now.rest();
    if (!now.alive()) {
      return;
    }
  }
}

const WAYS: Record<Kind, (now: Turn) => Promise<void>> = {
  elements,
  sources,
  network,
  resources,
  console: messages,
  commands,
};

function look(): void {
  const only: string[] = [];
  const text = input.value
                   .replace(/(^|\s)(-?)file:(\S+)/g,
                            (_all, _space, not, name) => {
                              only.push(not + name.toLowerCase());
                              return ' ';
                            })
                   .trim();
  const mine = ++turn;
  wrong = '';
  box.toggleAttribute('data-typed', Boolean(input.value));
  light(null);
  if (!text && !first && !only.length) {
    close();
    return;
  }
  let find: RegExp;
  try {
    find = pattern(text);
  } catch {
    wrong = 'Not a valid expression';
    groups.clear();
    open();
    lay();
    return;
  }
  mark = text ? find : null;
  let began = performance.now();
  const now: Turn = {
    text,
    find: new RegExp(find.source, find.flags),
    plain: !options['regular-expression'],
    only,
    alive: () => mine === turn,
    rest: async () => {
      if (performance.now() - began > SLICE) {
        await new Promise(go => window.setTimeout(go, 0));
        began = performance.now();
      }
    },
  };
  groups.clear();
  open();
  for (const kind of only.length ? ['sources', 'network'] as Kind[] : text ? order() : [first as Kind]) {
    const group = empty();
    groups.set(kind, group);
    void WAYS[kind]({...now, find: new RegExp(find.source, find.flags)}).catch(() => {}).then(() => {
      group.done = true;
      if (now.alive()) {
        soon();
      }
    });
  }
  window.clearTimeout(frame);
  frame = window.setTimeout(lay, 90);
}

function type(): void {
  window.clearTimeout(waiting);
  wide = null;
  waiting = window.setTimeout(look, 70);
}

export function focus(kind: Kind|null = null, text = ''): void {
  first = kind;
  input.value = kind ? text : text || input.value;
  wide = kind;
  input.focus();
  input.select();
  look();
}

function toggle(name: keyof typeof options, title: string): HTMLElement {
  const button = press(title, name, () => {
    options[name] = !options[name];
    button.setAttribute('aria-pressed', String(options[name]));
    input.focus();
    look();
  });
  button.setAttribute('aria-pressed', 'false');
  return button;
}

function corner(radius: number): void {
  document.documentElement.style.setProperty('--own-corner', `${radius}px`);
}

export function begin(): HTMLElement {
  const api = (window as unknown as {DevToolsAPI?: {corner?: (radius: number) => void}}).DevToolsAPI;
  corner((Root.Runtime.hostConfig as {corner?: number}).corner ?? 16);
  if (api) {
    api.corner = corner;
  }
  const style = new CSSStyleSheet();
  style.replaceSync(findStyles);
  document.adoptedStyleSheets.push(style);
  input = make('input');
  input.type = 'text';
  input.spellcheck = false;
  const hint = (): void => {
    input.placeholder = window.innerWidth < 440 ? 'Search' : 'Search elements, files, requests, storage and commands';
  };
  hint();
  window.addEventListener('resize', hint);
  input.setAttribute('aria-label', 'Search');
  rows = new Reading.Rows.Rows(HIGH, draw);
  rows.element.tabIndex = -1;
  sheet = make('div', 'f-sheet', rows.element);
  sheet.hidden = true;
  box = make('div', 'f-box', glyph('search'), input, toggle('match-case', 'Match case'),
             toggle('match-whole-word', 'Match whole word'), toggle('regular-expression', 'Use regular expression'));
  const bar = make('div', 'f-bar', box,
                   press('Close', 'cross', () => Host.InspectorFrontendHost.InspectorFrontendHostInstance.closeWindow()),
                   sheet);
  input.addEventListener('input', () => {
    first = null;
    type();
  });
  input.addEventListener('focus', () => {
    if (input.value && sheet.hidden) {
      look();
    }
  });
  bar.addEventListener('keydown', event => {
    const by = {ArrowDown: 1, ArrowUp: -1, PageDown: rows.page(), PageUp: -rows.page()}[event.key];
    if (by && !sheet.hidden) {
      for (let left = Math.abs(by); left; --left) {
        step(Math.sign(by));
      }
    } else if (event.key === 'Enter') {
      go(chosen);
    } else if (event.key === 'Escape') {
      if (sheet.hidden) {
        input.value = '';
        input.blur();
        box.removeAttribute('data-typed');
      }
      close();
    } else {
      return;
    }
    event.preventDefault();
    event.stopPropagation();
  });
  rows.element.addEventListener('mousedown', event => event.preventDefault());
  rows.element.addEventListener('click', event => go(rows.indexOf(event)));
  rows.element.addEventListener('mousemove', event => {
    const line = lines[rows.indexOf(event)];
    light(isHit(line) ? line : null);
  });
  rows.element.addEventListener('mouseleave', () => light(null));
  window.addEventListener('pointerdown', event => {
    if (!sheet.hidden && !event.composedPath().includes(bar)) {
      close();
    }
  }, true);
  const registry = UI.ActionRegistry.ActionRegistry.instance();
  for (const [id, kind] of [['sources.search', null], ['quick-open.show', 'sources'], ['quick-open.show-command-menu', 'commands']] as
       Array<[string, Kind | null]>) {
    if (registry.hasAction(id)) {
      registry.getAction(id).execute = async options => {
        const text = typeof options?.query === 'string' ? options.query :
                                                          kind ? '' : window.getSelection()?.toString().split('\n')[0];
        focus(kind, text);
        return true;
      };
    }
  }
  return bar;
}
