import * as Common from '../../core/common/common.js';
import type * as Platform from '../../core/platform/platform.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as Workspace from '../../models/workspace/workspace.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import {Difference} from './Difference.js';

const {make, menu, choose, glyph} = Reading.Kit;

export type Mode = 'live'|'sent'|'difference';

const MODES: ReadonlyArray<[Mode, string]> = [['live', 'Live'], ['sent', 'As sent'], ['difference', 'Difference']];

export interface Holder {
  showPage(file: Workspace.UISourceCode.UISourceCode|null): void;
  pageInFront(): boolean;
}

export const TAB = 'page';

export class Page extends Common.ObjectWrapper.ObjectWrapper<{changed: void}> {
  static #one: Page|null = null;
  readonly widget: UI.Widget.VBox = new UI.Widget.VBox();
  readonly switcher: HTMLElement = make('div', 'page-switch');
  chosen: () => void = () => {};
  #mode: Mode = 'live';
  #holder: Holder|null = null;
  #inside: UI.Widget.AnyWidget|null = null;
  #difference: Difference|null = null;
  #url = '';

  private constructor() {
    super();
    const models = SDK.TargetManager.TargetManager.instance();
    const {ResourceTreeModel, Events} = SDK.ResourceTreeModel;
    const changed = (): void => this.#renamed();
    models.addModelListener(ResourceTreeModel, Events.PrimaryPageChanged, changed, undefined, {scoped: true});
    models.addModelListener(ResourceTreeModel, Events.CachedResourcesLoaded, changed, undefined, {scoped: true});
    models.addModelListener(ResourceTreeModel, Events.FrameNavigated, changed, undefined, {scoped: true});
    models.addScopeChangeListener(changed);
    Workspace.Workspace.WorkspaceImpl.instance().addEventListener(
        Workspace.Workspace.Events.UISourceCodeAdded, ({data: file}) => {
          if (this.#mode === 'sent' && this.front() && this.owns(file)) {
            this.#holder?.showPage(file);
          }
        });
    this.#draw();
  }

  static get on(): boolean {
    return document.documentElement.dataset.code === 'one';
  }

  static instance(): Page {
    Page.#one ??= new Page();
    return Page.#one;
  }

  get mode(): Mode {
    return this.#mode;
  }

  get url(): Platform.DevToolsPath.UrlString {
    const models = SDK.TargetManager.TargetManager.instance();
    const target = models.scopeTarget() ?? models.primaryPageTarget();
    const url = target?.model(SDK.ResourceTreeModel.ResourceTreeModel)?.mainFrame?.url ?? '';
    return url.replace(/#.*$/, '') as Platform.DevToolsPath.UrlString;
  }

  get name(): string {
    const name = Common.ParsedURL.ParsedURL.fromString(this.url)?.lastPathComponent;
    return !name || name.endsWith('/') ? 'index.html' : name;
  }

  hold(holder: Holder): void {
    this.#holder = holder;
    void this.#fill();
  }

  file(): Workspace.UISourceCode.UISourceCode|null {
    const workspace = Workspace.Workspace.WorkspaceImpl.instance();
    for (const project of workspace.projectsForType(Workspace.Workspace.projectTypes.Network)) {
      const file = project.uiSourceCodeForURL(this.url);
      if (file && this.owns(file)) {
        return file;
      }
    }
    return null;
  }

  owns(file: Workspace.UISourceCode.UISourceCode): boolean {
    return file.contentType() === Common.ResourceType.resourceTypes.Document && file.url() === this.url &&
        file.project().type() === Workspace.Workspace.projectTypes.Network;
  }

  front(): boolean {
    return Boolean(this.#holder?.pageInFront());
  }

  sent(): void {
    this.#set('sent');
  }

  moved(): void {
    this.dispatchEventToListeners('changed');
  }

  async show(mode: Mode): Promise<void> {
    const file = mode === 'sent' ? this.file() : null;
    this.#set(mode === 'sent' && !file ? 'live' : mode);
    this.#holder?.showPage(file);
    this.chosen();
    await this.#fill();
  }

  searchable(): UI.SearchableView.SearchableView|null {
    const inside = this.#inside as (UI.Widget.Widget & {searchableView?: () => UI.SearchableView.SearchableView})|null;
    return this.front() && this.#mode === 'live' ? inside?.searchableView?.() ?? null : null;
  }

  async #fill(): Promise<void> {
    const mode = this.#mode;
    if (mode === 'sent') {
      return;
    }
    let inside: UI.Widget.AnyWidget;
    if (mode === 'difference') {
      this.#difference ??= new Difference(this);
      inside = this.#difference;
    } else {
      inside = await UI.ViewManager.ViewManager.instance().view('elements').widget();
    }
    if (mode !== this.#mode || this.#inside === inside) {
      return;
    }
    this.#inside?.detach();
    this.#inside = inside;
    inside.show(this.widget.element);
  }

  #set(mode: Mode): void {
    if (mode !== this.#mode) {
      this.#mode = mode;
      this.#draw();
      this.moved();
    }
  }

  #renamed(): void {
    if (this.url !== this.#url) {
      this.#url = this.url;
      this.moved();
    }
  }

  #draw(): void {
    const row = choose(MODES, this.#mode, mode => void this.show(mode as Mode));
    const name = MODES.find(([mode]) => mode === this.#mode)?.[1] ?? '';
    const small = make('button', 'page-small', name, glyph('chevron-down'));
    small.addEventListener('click', event => menu(event, list => {
      for (const [mode, title] of MODES) {
        list.defaultSection().appendCheckboxItem(title, () => void this.show(mode),
                                                 {checked: mode === this.#mode, jslogContext: 'page'});
      }
    }));
    this.switcher.replaceChildren(row, small);
  }

  readonly location: UI.View.ViewLocation = {
    appendApplicableItems: () => {},
    appendView: () => {},
    removeView: () => {},
    reveal: () => {},
    widget: () => this.widget,
    isViewVisible: () => this.widget.isShowing() && this.#mode === 'live',
    showView: async (_view, _before, _gesture, omitFocus) => {
      await UI.ViewManager.ViewManager.instance().showView('sources', false, true);
      await this.show('live');
      if (!omitFocus) {
        this.#inside?.focus();
      }
    },
  };
}
