import * as Root from '../../core/root/root.js';
import type * as Foundation from '../../foundation/foundation.js';
import type * as Emulation from '../../panels/emulation/emulation.js';
import * as UI from '../../ui/legacy/legacy.js';

import * as Ground from './Ground.js';
import ownStyles from './own.css.js';

interface Embedder {
  sendMessageToEmbedder: (method: string, args: unknown[], done: null) => void;
  unstaged?: () => void;
}

const api = (window as unknown as {DevToolsAPI?: Embedder}).DevToolsAPI;

let universe: Foundation.Universe.Universe|null = null;
let button: UI.Toolbar.ToolbarToggle|null = null;
let loading: Promise<typeof Emulation>|null = null;
let stage: typeof Emulation.Stage|null = null;
let on = false;
let there = false;
let leaving = false;

const load = (): Promise<typeof Emulation> => loading ??= import('../../panels/emulation/emulation.js');

function dress(document: Document): void {
  const style = document.createElement('style');
  style.textContent = ownStyles;
  document.head.append(style);
  document.title = 'Devices';
  Ground.join(document);
}

function want(now: boolean): void {
  on = now;
  button?.setToggled(now);
  void settle();
}

const off = (): void => want(false);

async function settle(): Promise<void> {
  if (!on && there && !leaving) {
    leaving = true;
    Ground.join(null);
    void stage?.shut();
  }
  if (!on || there || !universe) {
    return;
  }
  Root.Runtime.hostConfig.devToolsMobileSafeAreaEmulation = {enabled: true};
  stage = (await load()).Stage;
  if (!on || there) {
    return;
  }
  there = stage.open({
    universe,
    dress,
    send: (method, args) => api?.sendMessageToEmbedder(method, args, null),
    close: off,
  });
  if (!there) {
    off();
  }
}

function unstaged(): void {
  const asked = leaving;
  if (!asked && there) {
    Ground.join(null);
    void stage?.shut();
  }
  there = false;
  leaving = false;
  want(asked && on);
}

export function turn(): void {
  want(!on);
}

class Delegate implements UI.ActionRegistration.ActionDelegate {
  handleAction(_context: UI.Context.Context, id: string): boolean {
    if (id === 'emulation.toggle-device-mode') {
      turn();
    } else {
      void load().then(({DeviceModeView}) =>
                           DeviceModeView.DeviceModeView.captureScreenshot(id === 'emulation.capture-full-height-screenshot'));
    }
    return true;
  }
}

export function devices(): UI.Toolbar.ToolbarToggle {
  if (!button) {
    button = new UI.Toolbar.ToolbarToggle('Devices', 'devices', 'devices', 'devices', false);
    button.addEventListener(UI.Toolbar.ToolbarButton.Events.CLICK, () => turn());
    button.element.addEventListener('pointerenter', () => void load(), {once: true});
  }
  return button;
}

export function know(one: Foundation.Universe.Universe): void {
  universe = one;
}

export function begin(): void {
  const title = (text: string) => (): ReturnType<NonNullable<UI.ActionRegistration.ActionRegistration['title']>> =>
      text as ReturnType<NonNullable<UI.ActionRegistration.ActionRegistration['title']>>;
  const loadActionDelegate = async(): Promise<Delegate> => new Delegate();
  UI.ActionRegistration.registerActionExtension({
    actionId: 'emulation.toggle-device-mode',
    category: UI.ActionRegistration.ActionCategory.MOBILE,
    toggleable: true,
    title: title('Devices'),
    loadActionDelegate,
    bindings: [
      {platform: UI.ActionRegistration.Platforms.WINDOWS_LINUX, shortcut: 'Shift+Ctrl+M'},
      {platform: UI.ActionRegistration.Platforms.MAC, shortcut: 'Shift+Meta+M'},
    ],
  });
  for (const [actionId, text] of [
           ['emulation.capture-screenshot', 'Capture screenshot'],
           ['emulation.capture-full-height-screenshot', 'Capture full size screenshot'],
         ]) {
    UI.ActionRegistration.registerActionExtension({
      actionId,
      category: UI.ActionRegistration.ActionCategory.SCREENSHOT,
      title: title(text),
      loadActionDelegate,
    });
  }
  if (api) {
    api.unstaged = unstaged;
  }
}
