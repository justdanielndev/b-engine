import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as Workspace from '../../models/workspace/workspace.js';
import * as ThirdPartyWeb from '../../third_party/third-party-web/third-party-web.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import fileListStyles from './fileList.css.js';
import {Page} from './Page.js';

const {make, seek, menu, bytes, count, glyph, press} = Reading.Kit;

type File = Workspace.UISourceCode.UISourceCode;
type Sort = 'page'|'script'|'style'|'image'|'font'|'media'|'other';

interface Row {
  file: File;
  sort: Sort;
  name: string;
  place: string;
  size: number;
}

interface Group {
  id: string;
  name: string;
  rank: number;
  rows: Row[];
  size: number;
}

const SORTS: ReadonlyArray<[Sort, string]> = [
  ['script', 'Scripts'],
  ['style', 'Styles'],
  ['page', 'Documents'],
  ['image', 'Images'],
  ['font', 'Fonts'],
  ['media', 'Media'],
  ['other', 'Other'],
];
const SIGNS: Record<Sort, string> = {
  page: 'code',
  script: 'brackets',
  style: 'brush',
  image: 'file-image',
  font: 'file-font',
  media: 'play',
  other: 'document',
};
const INNER = /^(debugger|chrome|devtools|chrome-error):/;
const LIBRARY = /\/node_modules\/((?:@[^/]+\/)?[^/]+)/;

function sortOf(file: File): Sort {
  const type = file.contentType();
  const types = Common.ResourceType.resourceTypes;
  const mime = file.mimeType();
  if (type === types.Image || mime.startsWith('image/')) {
    return 'image';
  }
  if (type === types.Font || mime.includes('font')) {
    return 'font';
  }
  if (type === types.Media || /^(audio|video)\//.test(mime)) {
    return 'media';
  }
  if (type.isStyleSheet()) {
    return 'style';
  }
  if (type.isDocument()) {
    return 'page';
  }
  return type.isScript() ? 'script' : 'other';
}

const {getEntity, getRootDomain} = ThirdPartyWeb.ThirdPartyWeb;

export class FileList extends UI.Widget.VBox {
  static #one: FileList|null = null;
  readonly #filter: HTMLInputElement;
  readonly #kinds = make('div', 'f-kinds');
  readonly #list = make('div', 'f-list');
  readonly #rows = new Map<File, HTMLElement>();
  readonly #folded = new Map<string, boolean>();
  #sort: Sort|null = null;
  #query = '';
  #timer = 0;
  #now: File|null = null;
  #shownKinds = '';

  private constructor() {
    super({useShadowDom: true});
    this.registerRequiredCSS(Reading.readerStyles, fileListStyles);
    this.#filter = seek('Filter files', text => {
      this.#query = text.trim().toLowerCase();
      this.#draw();
    });
    this.#list.setAttribute('role', 'listbox');
    this.#list.tabIndex = 0;
    this.#list.addEventListener('keydown', event => this.#keyed(event));
    this.contentElement.append(
        make('div', 'f-top', press('Hide files', 'left-panel-close', () => Page.instance().chosen()),
             make('label', 'r-seeks f-seek', this.#filter)),
        this.#kinds, this.#list);
    const workspace = Workspace.Workspace.WorkspaceImpl.instance();
    const later = (): void => this.#later();
    workspace.addEventListener(Workspace.Workspace.Events.UISourceCodeAdded, later);
    workspace.addEventListener(Workspace.Workspace.Events.UISourceCodeRemoved, later);
    workspace.addEventListener(Workspace.Workspace.Events.UISourceCodeRenamed, later);
    workspace.addEventListener(Workspace.Workspace.Events.ProjectRemoved, later);
    SDK.TargetManager.TargetManager.instance().addModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.Load, later);
    Page.instance().addEventListener('changed', () => {
      this.#mark();
      later();
    });
    UI.Context.Context.instance().addFlavorChangeListener(Workspace.UISourceCode.UISourceCode, ({data}) => {
      this.#now = data;
      this.#mark();
    });
  }

  static instance(): FileList {
    FileList.#one ??= new FileList();
    return FileList.#one;
  }

  override wasShown(): void {
    super.wasShown();
    this.#now = UI.Context.Context.instance().flavor(Workspace.UISourceCode.UISourceCode);
    this.#draw();
  }

  reveal(file: File): void {
    this.#now = file;
    const group = this.#groups().find(group => group.rows.some(row => row.file === file));
    if (group) {
      this.#folded.set(group.id, false);
    }
    this.#draw();
    this.#rows.get(file)?.scrollIntoView({block: 'nearest'});
  }

  #later(): void {
    if (!this.#timer && this.isShowing()) {
      this.#timer = window.setTimeout(() => {
        this.#timer = 0;
        this.#draw();
      }, 150);
    }
  }

  #groups(): Group[] {
    const page = Page.instance();
    const ours = Common.ParsedURL.ParsedURL.fromString(page.url);
    const home = getRootDomain(page.url) || ours?.host || '';
    const owner = getEntity(page.url);
    const groups = new Map<string, Group>();
    const seen = new Set<string>();
    const types = Workspace.Workspace.projectTypes;
    const models = SDK.TargetManager.TargetManager.instance();
    const long = new Map<string, number>();
    for (const model of models.models(SDK.DebuggerModel.DebuggerModel)) {
      for (const script of model.scripts()) {
        long.set(script.sourceURL, Math.max(script.contentLength, long.get(script.sourceURL) ?? 0));
      }
    }
    for (const file of Workspace.Workspace.WorkspaceImpl.instance().uiSourceCodes()) {
      const url = file.url();
      const project = file.project().type();
      if ((project !== types.Network && project !== types.ContentScripts) || INNER.test(url) || !url ||
          page.owns(file) || seen.has(url)) {
        continue;
      }
      seen.add(url);
      const parsed = Common.ParsedURL.ParsedURL.fromString(url);
      const library = LIBRARY.exec(url);
      const root = getRootDomain(url) || '';
      const entity = getEntity(url);
      let [id, name, rank] = ['', ours?.host || 'This page', 0];
      if (project === types.ContentScripts || url.startsWith('chrome-extension:')) {
        [id, name, rank] = ['extensions', 'Extensions', 3];
      } else if (library) {
        [id, name, rank] = ['libraries', 'Libraries', 1];
      } else if (/^https?:/.test(url) && root !== home && parsed?.host !== ours?.host &&
                 !(entity && owner && entity.name === owner.name)) {
        [id, name, rank] = [entity?.name ?? root ?? '', entity?.name ?? (root || parsed?.host || ''), 2];
      }
      const group = groups.get(id) ?? {id, name, rank, rows: [], size: 0};
      groups.set(id, group);
      const size = SDK.ResourceTreeModel.ResourceTreeModel.resourceForURL(models, url)?.contentSize() || long.get(url) || 0;
      const host = parsed && parsed.host !== ours?.host && rank !== 1 ? parsed.host : '';
      const folder = library ? library[1] : (parsed?.folderPathComponents ?? '').replace(/^\//, '');
      group.rows.push({
        file,
        sort: sortOf(file),
        name: decode(parsed?.lastPathComponent || folder.split('/').pop() || parsed?.host || url),
        place: decode([host, folder].filter(Boolean).join('/')),
        size,
      });
      group.size += size;
    }
    const order = SORTS.map(([sort]) => sort);
    for (const group of groups.values()) {
      group.rows.sort((a, b) => order.indexOf(a.sort) - order.indexOf(b.sort) || b.size - a.size ||
                          a.name.localeCompare(b.name));
    }
    return [...groups.values()].sort((a, b) => a.rank - b.rank || b.size - a.size || a.name.localeCompare(b.name));
  }

  #draw(): void {
    const top = this.#list.scrollTop;
    const groups = this.#groups();
    this.#switch(groups);
    this.#rows.clear();
    const page = Page.instance();
    const out: HTMLElement[] = [];
    const words = this.#query.split(/\s+/).filter(Boolean);
    const fits = (text: string): boolean => words.every(word => text.includes(word));
    if ((!this.#sort || this.#sort === 'page') && fits(`${page.name} ${page.url}`.toLowerCase())) {
      const row = this.#row('page', page.name, '', 0);
      row.classList.add('f-page');
      row.title = page.url;
      row.addEventListener('click', () => void page.show(page.mode));
      const file = page.file();
      if (file) {
        row.addEventListener('contextmenu', event => menu(event, list => list.appendApplicableItems(file)));
      }
      out.push(row);
    }
    for (const group of groups) {
      const rows = group.rows.filter(
          row => (!this.#sort || row.sort === this.#sort) && fits(`${group.name} ${row.file.url()}`.toLowerCase()));
      if (!rows.length) {
        continue;
      }
      const shut = !words.length && !this.#sort && (this.#folded.get(group.id) ?? group.rank > 0);
      const head = make('button', shut ? 'f-head shut' : 'f-head', glyph('chevron-down', 'f-fold'),
                        make('span', 'f-name', group.name), make('span', 'f-size', count(rows.length)));
      head.setAttribute('aria-expanded', String(!shut));
      head.addEventListener('click', () => {
        this.#folded.set(group.id, !shut);
        this.#draw();
      });
      out.push(head);
      for (const {file, sort, name, place, size} of shut ? [] : rows) {
        const row = this.#row(sort, name, place, size);
        row.title = file.url();
        row.addEventListener('click', () => {
          void Common.Revealer.reveal(file);
          page.chosen();
        });
        row.addEventListener('contextmenu', event => menu(event, list => list.appendApplicableItems(file)));
        this.#rows.set(file, row);
        out.push(row);
      }
    }
    this.#list.replaceChildren(...(out.length ? out : [make('div', 'f-none', 'Nothing matches')]));
    this.#list.scrollTop = top;
    this.#mark();
  }

  #row(sort: Sort, name: string, place: string, size: number): HTMLElement {
    const dot = name.length > 12 ? name.length - 8 : name.length;
    const row = make('div', 'f-row', glyph(SIGNS[sort]),
                     make('span', 'f-name', make('span', '', name.slice(0, dot)), name.slice(dot)),
                     make('span', 'f-place', make('span', '', place)), make('span', 'f-size', size ? bytes(size) : ''));
    row.setAttribute('role', 'option');
    return row;
  }

  #switch(groups: Group[]): void {
    const counts = new Map<Sort, number>([['page', 1]]);
    for (const {sort} of groups.flatMap(group => group.rows)) {
      counts.set(sort, (counts.get(sort) ?? 0) + 1);
    }
    if (this.#sort && !counts.has(this.#sort)) {
      this.#sort = null;
    }
    const all = [...counts.values()].reduce((sum, one) => sum + one, 0);
    const shown = JSON.stringify([...counts, this.#sort]);
    if (shown === this.#shownKinds) {
      return;
    }
    this.#shownKinds = shown;
    const kinds: Array<[Sort|null, string, number]> = [[null, 'All', all]];
    for (const [sort, name] of SORTS) {
      const number = counts.get(sort);
      if (number && (sort !== 'page' || number > 1)) {
        kinds.push([sort, name, number]);
      }
    }
    this.#kinds.replaceChildren(...kinds.map(([sort, name, number]) => {
      const button = make('button', 'f-kind', name, make('span', '', count(number)));
      button.setAttribute('aria-pressed', String(sort === this.#sort));
      button.addEventListener('click', () => {
        this.#sort = sort;
        this.#draw();
      });
      return button;
    }));
  }

  #mark(): void {
    const page = Page.instance().front();
    for (const row of this.#list.querySelectorAll('[aria-selected]')) {
      row.removeAttribute('aria-selected');
    }
    const row = page ? this.#list.querySelector('.f-page') : this.#now && this.#rows.get(this.#now);
    row?.setAttribute('aria-selected', 'true');
  }

  #keyed(event: KeyboardEvent): void {
    const step = event.key === 'ArrowDown' ? 1 : event.key === 'ArrowUp' ? -1 : 0;
    if (!step) {
      return;
    }
    const rows = [...this.#list.querySelectorAll<HTMLElement>('.f-row')];
    const at = rows.findIndex(row => row.hasAttribute('aria-selected'));
    const next = rows[Math.max(0, Math.min(rows.length - 1, at + step))];
    event.consume(true);
    next?.scrollIntoView({block: 'nearest'});
    next?.click();
    window.setTimeout(() => this.#list.focus(), 0);
  }
}

function decode(text: string): string {
  try {
    return decodeURIComponent(text);
  } catch {
    return text;
  }
}
