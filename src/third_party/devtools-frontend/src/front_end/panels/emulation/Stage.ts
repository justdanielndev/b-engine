import * as SDK from '../../core/sdk/sdk.js';
import type * as Foundation from '../../foundation/foundation.js';
import * as EmulationModel from '../../models/emulation/emulation.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as ThemeSupport from '../../ui/legacy/theme_support/theme_support.js';

import {closing} from './DeviceBar.js';
import {DeviceModeView} from './DeviceModeView.js';
import {type Bounds, Events, InspectedPagePlaceholder} from './InspectedPagePlaceholder.js';

export interface Host {
  universe: Foundation.Universe.Universe;
  dress: (document: Document) => void;
  send: (method: string, args: unknown[]) => void;
  close: () => void;
}

const PAGE = './device_mode_emulation_frame.html';

let host: Host|null = null;
let view: DeviceModeView|null = null;
let root: UI.RootView.RootView|null = null;
let bounds: Bounds|null = null;
let waiting = 0;

const frame = (): Promise<unknown> => new Promise(done => window.requestAnimationFrame(done));

function place(): void {
  waiting = 0;
  if (bounds && root) {
    host?.send('place', [bounds.x, bounds.y, bounds.width, bounds.height]);
  }
}

async function fill(document: Document): Promise<void> {
  const window = document.defaultView;
  if (!host || !window) {
    return;
  }
  host.dress(document);
  ThemeSupport.ThemeSupport.instance().addDocumentToTheme(document);
  UI.UIUtils.initializeUIUtils(document);
  UI.UIUtils.addPlatformClass(document.documentElement);
  UI.UIUtils.installComponentRootStyles(document.body);
  UI.ContextMenu.ContextMenu.installHandler(document);
  const mine = new UI.RootView.RootView(host.universe);
  root = mine;
  mine.attachToDocument(document);
  await frame();
  await frame();
  if (root !== mine) {
    return;
  }
  EmulationModel.DeviceModeModel.DeviceModeModel.instance().enabledSetting().set(true);
  if (!view) {
    view = new DeviceModeView();
    InspectedPagePlaceholder.instance().addEventListener(Events.UPDATE, ({data}) => {
      bounds = data;
      waiting ||= globalThis.requestAnimationFrame(place);
    });
  }
  view.show(mine.element);
}

export function open(by: Host): boolean {
  host = by;
  closing(by.close);
  const page = {deviceModeEmulationFrameLoaded: (document: Document) => void fill(document)};
  (globalThis as unknown as {Emulation: unknown}).Emulation = {AdvancedApp: {instance: () => page}};
  return Boolean(window.open(PAGE));
}

function quiet(on: boolean): void {
  for (const model of SDK.TargetManager.TargetManager.instance().models(SDK.OverlayModel.OverlayModel)) {
    model.setShowViewportSizeOnResize(!on);
  }
}

export async function shut(): Promise<void> {
  const old = root;
  root = null;
  bounds = null;
  host?.send('unstage', []);
  EmulationModel.DeviceModeModel.DeviceModeModel.instance().enabledSetting().set(false);
  quiet(true);
  await frame();
  await frame();
  if (!root) {
    view?.detach();
    quiet(true);
  }
  old?.detach();
  await new Promise(done => window.setTimeout(done, 600));
  if (!root) {
    quiet(false);
  }
}
