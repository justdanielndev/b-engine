import * as SDK from '../../core/sdk/sdk.js';
import * as UI from '../../ui/legacy/legacy.js';

import ownStyles from './own.css.js';
import {hang} from './OwnIcons.js';

const AWAY = [
  'elements.dom-breakpoints',
  'elements.dom-properties',
  'elements.event-listeners',
  'backend-linking',
  'comments-status-bar-pill',
  'devices',
  'experiments',
  'navigator-content-scripts',
  'navigator-files',
  'navigator-overrides',
  'navigator-snippets',
  'network.blocked-urls',
  'network.config',
  'rendering',
  'sources.csp-violation-breakpoints',
  'sources.dom-breakpoints',
  'sources.global-listeners',
  'sources.quick',
  'state-changes-status-bar-pills',
  'throttling-conditions',
  'workspace',
];

const SIZES: ReadonlyArray<[string, number, number, number, boolean]> = [
  ['Small phone', 360, 740, 3, true],
  ['Phone', 393, 852, 3, true],
  ['Large phone', 440, 956, 3, true],
  ['Tablet', 820, 1180, 2, true],
  ['Laptop', 1280, 800, 2, false],
];

let size: string|null = null;
let still: UI.Toolbar.ToolbarToggle|null = null;

function hold(on: boolean): void {
  (window as unknown as {DevToolsAPI: {sendMessageToEmbedder: (method: string, args: unknown[], done: null) => void}})
      .DevToolsAPI.sendMessageToEmbedder('still', [on], null);
  still?.setToggled(on);
  still?.setTitle(on ? 'Let the page go on' : 'Freeze the page');
}

class Still implements UI.Toolbar.Provider {
  item(): UI.Toolbar.ToolbarItem|null {
    if (!still) {
      still = new UI.Toolbar.ToolbarToggle('Freeze the page', 'snowflake', 'snowflake', 'still', false);
      still.addEventListener(UI.Toolbar.ToolbarButton.Events.CLICK, () => hold(!still?.isToggled()));
      SDK.TargetManager.TargetManager.instance().addModelListener(
          SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged,
          () => hold(false));
    }
    return still;
  }
}

export function begin(): void {
  for (const id of AWAY) {
    UI.ViewManager.maybeRemoveViewExtension(id);
  }
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(ownStyles);
  document.adoptedStyleSheets.push(sheet);
  hang(document.documentElement.style);
  UI.Toolbar.registerToolbarItem({
    loadItem: async () => new Still(),
    order: 1,
    location: UI.Toolbar.ToolbarItemLocation.MAIN_TOOLBAR_LEFT,
  });
  const attach = Element.prototype.attachShadow;
  Element.prototype.attachShadow = function(init: ShadowRootInit): ShadowRoot {
    const root = attach.call(this, init);
    root.adoptedStyleSheets.push(sheet);
    return root;
  };
}

async function resize(name: string|null): Promise<void> {
  size = name;
  const one = SIZES.find(([other]) => other === name);
  for (const model of SDK.TargetManager.TargetManager.instance().models(SDK.EmulationModel.EmulationModel)) {
    if (model.target() !== model.target().outermostTarget()) {
      continue;
    }
    await model.emulateDevice(one ? {
      width: one[1],
      height: one[2],
      deviceScaleFactor: one[3],
      mobile: one[4],
    } :
                                    null);
    await model.emulateTouch(Boolean(one?.[4]), Boolean(one?.[4]));
  }
}

function show(id: string): void {
  void UI.ViewManager.ViewManager.instance().showView(id, true);
}

export function fill(menu: UI.ContextMenu.ContextMenu): void {
  const first = menu.headerSection();
  first.appendItem('Memory', () => show('heap-profiler'), {jslogContext: 'heap-profiler'});
  first.appendItem('Accessibility', () => show('accessibility.view'), {jslogContext: 'accessibility.view'});
  first.appendAction('sources.search', 'Search in all files', true);
  first.appendAction('main.toggle-drawer',
                     UI.InspectorView.InspectorView.instance().drawerVisible() ? 'Hide the console below' :
                                                                                 'Console below');
  first.appendItem('Freeze in 3 seconds', () => window.setTimeout(() => hold(true), 3000), {jslogContext: 'still'});
  const sizes = menu.defaultSection().appendSubMenuItem('Page size', false, 'size');
  sizes.defaultSection().appendCheckboxItem('As it is', () => void resize(null),
                                            {checked: !size, jslogContext: 'size'});
  for (const [name, width, height] of SIZES) {
    sizes.defaultSection().appendCheckboxItem(`${name}  ${width} × ${height}`, () => void resize(name),
                                              {checked: size === name, jslogContext: 'size'});
  }
  menu.footerSection().appendAction('settings.show', 'Settings', true);
}
