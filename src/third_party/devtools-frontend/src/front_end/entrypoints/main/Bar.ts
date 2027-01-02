import * as SDK from '../../core/sdk/sdk.js';
import * as UI from '../../ui/legacy/legacy.js';

const HOLD = 400;

interface Embedder {
  sendMessageToEmbedder: (method: string, args: unknown[], done: null) => void;
}

let still: UI.Toolbar.ToolbarToggle|null = null;
let waiting = 0;

export function asked(element: Element, one: (event: Event) => Element|null, go: (place: Element) => void): void {
  let timer = 0;
  const end = (): void => window.clearTimeout(timer);
  element.addEventListener('contextmenu', event => {
    const place = one(event);
    if (place) {
      event.preventDefault();
      event.stopImmediatePropagation();
      end();
      go(place);
    }
  }, true);
  element.addEventListener('pointerdown', event => {
    const place = one(event);
    end();
    if (place && (event as PointerEvent).button === 0) {
      timer = window.setTimeout(() => {
        const skip = (click: Event): void => {
          click.preventDefault();
          click.stopImmediatePropagation();
        };
        window.addEventListener('click', skip, {capture: true, once: true});
        window.addEventListener('pointerup', () => {
          window.setTimeout(() => window.removeEventListener('click', skip, true), 50);
        }, {capture: true, once: true});
        go(place);
      }, HOLD);
    }
  }, true);
  for (const kind of ['pointerup', 'pointercancel', 'pointerleave', 'dragstart']) {
    element.addEventListener(kind, end, true);
  }
}

export function offer(place: Element, lines: ReadonlyArray<[string, () => void]>): void {
  const box = place.getBoundingClientRect();
  const event = new PointerEvent('pointerdown', {pointerType: 'mouse'});
  document.createElement('div').dispatchEvent(event);
  const menu = new UI.ContextMenu.ContextMenu(event, {useSoftMenu: true, x: box.left, y: box.bottom + 4});
  for (const [name, go] of lines) {
    menu.defaultSection().appendItem(name, go, {jslogContext: 'own'});
  }
  void menu.show();
}

function stop(): void {
  window.clearTimeout(waiting);
  waiting = 0;
  still?.element.removeAttribute('data-count');
  name(still?.isToggled() ?? false);
}

function name(on: boolean): void {
  still?.setTitle(waiting ? 'Cancel' : on ? 'Unfreeze' : 'Freeze the page, or right click for 3 seconds later');
}

function hold(on: boolean): void {
  stop();
  (window as unknown as {DevToolsAPI: Embedder}).DevToolsAPI.sendMessageToEmbedder('still', [on], null);
  still?.setToggled(on);
  name(on);
}

function count(left: number): void {
  if (!left) {
    hold(true);
    return;
  }
  still?.element.setAttribute('data-count', String(left));
  waiting = window.setTimeout(() => count(left - 1), 1000);
  name(false);
}

export function freeze(): UI.Toolbar.ToolbarToggle {
  if (!still) {
    still = new UI.Toolbar.ToolbarToggle('', 'snowflake', 'snowflake', 'still', false);
    name(false);
    still.addEventListener(UI.Toolbar.ToolbarButton.Events.CLICK,
                           () => waiting ? stop() : hold(!still?.isToggled()));
    asked(still.element, () => still?.element ?? null, place => {
      if (still?.isToggled()) {
        offer(place, [['Unfreeze', () => hold(false)]]);
        return;
      }
      offer(place, [
        ['Freeze now', () => hold(true)],
        [
          'Freeze in 3 seconds',
          () => {
            stop();
            count(3);
          },
        ],
      ]);
    });
    SDK.TargetManager.TargetManager.instance().addModelListener(
        SDK.ResourceTreeModel.ResourceTreeModel, SDK.ResourceTreeModel.Events.PrimaryPageChanged, () => hold(false));
  }
  return still;
}

async function below(): Promise<void> {
  const pane = UI.InspectorView.InspectorView.instance().tabbedPane;
  if (pane.selectedTabId === 'console') {
    pane.selectTab(pane.lastOpenedTabIds(9).find(id => id !== 'console') ?? pane.tabIds()[0], true);
  }
  await UI.ViewManager.ViewManager.instance().showView('console-view', true);
}

const AHEAD = ['console/console', 'network/network', 'sources/sources', 'application/application', 'timeline/timeline'];

function ahead(at = 0): void {
  if (at < AHEAD.length) {
    window.requestIdleCallback(() => {
      const path = `../../panels/${AHEAD[at]}.js`;
      void import(path).then(() => ahead(at + 1), () => {});
    });
  }
}

export function tend(): void {
  window.setTimeout(ahead, 1200);
  const view = UI.InspectorView.InspectorView.instance();
  const find = (event: Event): Element|null =>
      event.composedPath().find((one): one is Element => one instanceof Element && one.id === 'tab-console') ?? null;
  asked(view.tabbedPane.element, find, place => {
    offer(place, [
      view.drawerVisible() ? ['Show as tab', () => void UI.ViewManager.ViewManager.instance().showView('console', true)] :
                             ['Show below', () => void below()],
    ]);
  });
}
