import * as Common from '../../core/common/common.js';
import * as Host from '../../core/host/host.js';
import * as i18n from '../../core/i18n/i18n.js';
import * as UI from '../../ui/legacy/legacy.js';

import {freeze, tend} from './Bar.js';
import {begin as prepare, devices} from './Devices.js';
import ownStyles from './own.css.js';
import {hang} from './OwnIcons.js';

const AWAY = [
  'elements.dom-breakpoints',
  'elements.dom-properties',
  'elements.event-listeners',
  'backend-linking',
  'comments-status-bar-pill',
  'experiments',
  'navigator-content-scripts',
  'navigator-files',
  'navigator-overrides',
  'navigator-snippets',
  'sources.csp-violation-breakpoints',
  'sources.dom-breakpoints',
  'sources.global-listeners',
  'sources.quick',
  'sources.search-sources-tab',
  'state-changes-status-bar-pills',
  'workspace',
];

class Devices implements UI.Toolbar.Provider {
  item(): UI.Toolbar.ToolbarItem|null {
    return devices();
  }
}

class Still implements UI.Toolbar.Provider {
  item(): UI.Toolbar.ToolbarItem|null {
    watch();
    tend();
    return freeze();
  }
}

const CODE = 'code-tab';

function one(prefs: Record<string, string>): void {
  const key = Object.keys(prefs).find(key => key.endsWith(CODE));
  if (!key || prefs[key] !== 'true') {
    return;
  }
  document.documentElement.dataset.code = 'one';
  for (const view of UI.ViewManager.getRegisteredViewExtensions()) {
    if (view.id === 'elements') {
      view.location = UI.ViewManager.ViewLocationValues.LIVE_PAGE;
    } else if (view.id === 'sources') {
      view.title = () => i18n.i18n.lockedString('Code');
      view.order = 10;
      view.persistence = UI.ViewManager.ViewPersistence.PERMANENT;
    }
  }
}

let watched = false;

function watch(): void {
  if (watched) {
    return;
  }
  watched = true;
  const setting =
      Common.Settings.Settings.instance().createSetting(CODE, false, Common.Settings.SettingStorageType.SYNCED);
  let wait = 0;
  setting.addChangeListener(() => {
    window.clearTimeout(wait);
    wait = window.setTimeout(() => {
      if (setting.get() !== (document.documentElement.dataset.code === 'one')) {
        Host.InspectorFrontendHost.InspectorFrontendHostInstance.reattach(() => window.location.reload());
      }
    }, 120);
  });
}

export function begin(prefs: Record<string, string>): void {
  one(prefs);
  for (const id of AWAY) {
    UI.ViewManager.maybeRemoveViewExtension(id);
  }
  prepare();
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(ownStyles);
  document.adoptedStyleSheets.push(sheet);
  hang(document.documentElement.style);
  UI.Toolbar.registerToolbarItem({
    loadItem: async () => new Devices(),
    order: 0.5,
    location: UI.Toolbar.ToolbarItemLocation.MAIN_TOOLBAR_LEFT,
  });
  UI.Toolbar.registerToolbarItem({
    loadItem: async () => new Still(),
    order: 1,
    location: UI.Toolbar.ToolbarItemLocation.MAIN_TOOLBAR_LEFT,
  });
  UI.Toolbar.registerToolbarItem({
    actionId: 'settings.show',
    order: 101,
    location: UI.Toolbar.ToolbarItemLocation.MAIN_TOOLBAR_RIGHT,
  });
  const attach = Element.prototype.attachShadow;
  Element.prototype.attachShadow = function(init: ShadowRootInit): ShadowRoot {
    const root = attach.call(this, init);
    if (this.ownerDocument === document) {
      root.adoptedStyleSheets.push(sheet);
    }
    return root;
  };
}

const MORE: ReadonlyArray<[string, string]> = [
  ['rendering', 'Rendering'],
  ['sensors', 'Sensors'],
  ['network.config', 'Network conditions'],
  ['network.blocked-urls', 'Request blocking'],
  ['coverage', 'Coverage'],
];

function show(id: string): void {
  void UI.ViewManager.ViewManager.instance().showView(id, true);
}

export function fill(menu: UI.ContextMenu.ContextMenu): void {
  const first = menu.headerSection();
  first.appendItem('Memory', () => show('heap-profiler'), {jslogContext: 'heap-profiler'});
  first.appendItem('Accessibility', () => show('accessibility.view'), {jslogContext: 'accessibility.view'});
  for (const [id, name] of MORE) {
    menu.defaultSection().appendItem(name, () => show(id), {jslogContext: id});
  }
}
