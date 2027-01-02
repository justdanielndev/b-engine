import * as Host from '../../../core/host/host.js';
import type * as Platform from '../../../core/platform/platform.js';
import * as CM from '../../../third_party/codemirror.next/codemirror.next.js';
import * as UI from '../../legacy/legacy.js';
import * as Lit from '../../lit/lit.js';

const {html} = Lit;
const ADDRESS = /https?:\/\/[^\s"'`<>()\\{}|^\[\]]+/g;

export function addressesIn(text: string): Array<{from: number, to: number, address: string}> {
  return [...text.matchAll(ADDRESS)].map(found => {
    const address = found[0].replace(/[.,;:!?*]+$/, '');
    return {from: found.index, to: found.index + address.length, address};
  });
}

export function openAddress(event: MouseEvent, address: string): boolean {
  if (event.button !== 0 || !UI.KeyboardShortcut.KeyboardShortcut.eventHasCtrlEquivalentKey(event)) {
    return false;
  }
  event.consume(true);
  Host.InspectorFrontendHost.InspectorFrontendHostInstance.openInNewTab(address as Platform.DevToolsPath.UrlString);
  return true;
}

export function withAddresses(text: string): Lit.LitTemplate|string {
  const found = text.length < 20000 ? addressesIn(text) : [];
  if (!found.length) {
    return text;
  }
  const parts: Array<Lit.LitTemplate|string> = [];
  let at = 0;
  for (const {from, to, address} of found) {
    parts.push(text.slice(at, from), html`<span class="own-address" @click=${(event: MouseEvent) => {
                 openAddress(event, address);
               }}>${text.slice(from, to)}</span>`);
    at = to;
  }
  parts.push(text.slice(at));
  return html`${parts}`;
}

const marked = new CM.MatchDecorator({regexp: ADDRESS, decoration: CM.Decoration.mark({class: 'own-address'})});

const marks = CM.ViewPlugin.fromClass(class {
  decorations: CM.DecorationSet;
  constructor(view: CM.EditorView) {
    this.decorations = marked.createDeco(view);
  }
  update(update: CM.ViewUpdate): void {
    this.decorations = marked.updateDeco(update, this.decorations);
  }
}, {decorations: plugin => plugin.decorations});

export function addresses(): CM.Extension {
  return [
    marks,
    CM.Prec.highest(CM.EditorView.domEventHandlers({
      mousedown: (event, view) => {
        const at = view.posAtCoords({x: event.clientX, y: event.clientY});
        if (at === null) {
          return false;
        }
        const line = view.state.doc.lineAt(at);
        const start = Math.max(0, at - line.from - 2000);
        const place = at - line.from - start;
        const found = addressesIn(line.text.slice(start, start + 4000)).find(one => one.from <= place && place <= one.to);
        return found ? openAddress(event, found.address) : false;
      },
    })),
  ];
}
