import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as TextUtils from '../../core/text_utils/text_utils.js';
import * as UI from '../../ui/legacy/legacy.js';
import * as Reading from '../../ui/reader/reader.js';

import fileListStyles from './fileList.css.js';
import {compare, Kind, type Part, spread, type Spread} from './Lines.js';
import type {Page} from './Page.js';

const {make, press, count} = Reading.Kit;
const AROUND = 3;
const MOST = 1500;

function path(element: Element): string {
  const steps: string[] = [];
  for (let one: Element|null = element; one?.parentElement; one = one.parentElement) {
    steps.unshift(`:nth-child(${[...one.parentElement.children].indexOf(one) + 1})`);
  }
  return ['html', ...steps].join(' > ');
}

export class Difference extends UI.Widget.VBox {
  readonly #page: Page;
  readonly #head = make('div', 'd-head');
  readonly #body = make('div', 'd-body');
  #turn = 0;

  constructor(page: Page) {
    super({useShadowDom: true});
    this.#page = page;
    this.registerRequiredCSS(Reading.readerStyles, fileListStyles);
    this.contentElement.append(this.#head, this.#body);
    page.addEventListener('changed', () => {
      if (this.isShowing()) {
        void this.#draw();
      }
    });
  }

  override wasShown(): void {
    super.wasShown();
    void this.#draw();
  }

  async #draw(): Promise<void> {
    const turn = ++this.#turn;
    const target = SDK.TargetManager.TargetManager.instance().primaryPageTarget();
    const model = target?.model(SDK.DOMModel.DOMModel);
    const [sent, root] = await Promise.all([this.#page.file()?.requestContentData(), model?.requestDocument()]);
    const html = root?.children()?.find(node => node.nodeType() === Node.ELEMENT_NODE);
    const now = await html?.getOuterHTML();
    if (turn !== this.#turn) {
      return;
    }
    if (!sent || TextUtils.ContentData.ContentData.isError(sent) || !now) {
      this.#head.replaceChildren(make('span', 'd-words', 'No source for this page'));
      this.#body.replaceChildren();
      return;
    }
    const parser = new DOMParser();
    const before = spread(parser.parseFromString(sent.text, 'text/html'));
    const after = spread(parser.parseFromString((root?.children()?.length === 2 ? '<!DOCTYPE html>' : '') + now, 'text/html'));
    const parts = compare(before.lines, after.lines);
    const long = (kind: Kind): number =>
        parts.reduce((sum, part) => sum + (part.kind === kind ? part.to - part.from : 0), 0);
    const [fresh, gone] = [long(Kind.NEW), long(Kind.GONE)];
    this.#head.replaceChildren(
        make('span', 'd-words', fresh || gone ? `${count(fresh)} added, ${count(gone)} removed` : 'No differences'),
        press('Refresh', 'refresh', () => void this.#draw()));
    this.#body.replaceChildren(this.#rows(parts, before, after));
  }

  #rows(parts: Part[], before: Spread, after: Spread): DocumentFragment {
    const all = document.createDocumentFragment();
    let left = MOST;
    const add = (kind: Kind, side: Spread, from: number, to: number): void => {
      for (let at = from; at < to; ++at) {
        const line = make('div', kind === Kind.NEW ? 'd-line new' : kind === Kind.GONE ? 'd-line gone' : 'd-line',
                          side.lines[at]);
        const node = kind === Kind.GONE ? null : side.nodes[at];
        if (node) {
          line.addEventListener('click', () => {
            if (this.contentElement.getComponentSelection()?.isCollapsed) {
              void this.#go(node);
            }
          });
        }
        all.append(line);
      }
    };
    const fold = (from: number, to: number): void => {
      const button = make('button', 'd-fold', `${count(to - from)} unchanged`);
      button.addEventListener('click', () => {
        const held = document.createDocumentFragment();
        for (let at = from; at < to; ++at) {
          held.append(make('div', 'd-line', after.lines[at]));
        }
        button.replaceWith(held);
      });
      all.append(button);
    };
    const rest = (index: number): void => {
      const button = make('button', 'd-fold', 'Show more');
      button.addEventListener('click', () => button.replaceWith(this.#rows(parts.slice(index), before, after)));
      all.append(button);
    };
    for (const [index, part] of parts.entries()) {
      if (left <= 0) {
        rest(index);
        break;
      }
      const {kind, from, to} = part;
      if (kind !== Kind.SAME) {
        add(kind, kind === Kind.NEW ? after : before, from, to);
        left -= to - from;
        continue;
      }
      const top = index ? Math.min(AROUND, to - from) : 0;
      const end = index < parts.length - 1 ? Math.min(AROUND, to - from - top) : 0;
      if (to - from - top - end < 2) {
        add(kind, after, from, to);
      } else {
        add(kind, after, from, from + top);
        fold(from + top, to - end);
        add(kind, after, to - end, to);
      }
      left -= top + end;
    }
    return all;
  }

  async #go(node: Element): Promise<void> {
    const model = SDK.TargetManager.TargetManager.instance().primaryPageTarget()?.model(SDK.DOMModel.DOMModel);
    const root = await model?.requestDocument();
    const id = root ? await model?.querySelector(root.id, path(node)) : null;
    const found = id ? model?.nodeForId(id) : null;
    if (found) {
      await Common.Revealer.reveal(found);
    }
  }
}
