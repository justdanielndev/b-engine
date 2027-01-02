import type * as Common from '../../core/common/common.js';
import * as UI from '../../ui/legacy/legacy.js';
import {Directives, html, type LitTemplate, nothing, render} from '../../ui/lit/lit.js';
import * as Reading from '../../ui/reader/reader.js';

import type * as Ignored from './FrameworkIgnoreListSettingsTab.js';
import type * as Keys from './KeybindsSettingsTab.js';
import type * as Screen from './SettingsScreen.js';
import cardStyles from './settingsCards.css.js';
import pageStyles from './settingsPage.css.js';

const {glyph, make, put} = Reading.Kit;
const {flip, pick, rows, styles, TOPICS} = Reading.Options;
const {repeat} = Directives;

const VIEWS: Record<string, [string, string]> = {
  blackbox: ['Ignore list', 'eye-crossed'],
  keybinds: ['Shortcuts', 'keyboard'],
};

let restore: (() => void)|null = null;

export function back(event: Event): boolean {
  const at = UI.DOMUtilities.deepActiveElement(document);
  if (at instanceof HTMLInputElement && at.value && at.closest('.s-find')) {
    at.value = '';
    at.dispatchEvent(new Event('input'));
  } else if (at?.closest('.o-row.wide')) {
    at.dispatchEvent(new Event('cancel', {bubbles: true}));
  } else {
    return false;
  }
  event.consume(true);
  return true;
}

interface Page {
  root: HTMLElement;
  cards: HTMLElement;
  end: HTMLElement;
  topics: HTMLElement;
  places: Map<string, HTMLElement>;
  drawn: string;
  at: string;
  filter: () => void;
}

const pages = new WeakMap<HTMLElement, Page>();

function sheet(css: string): HTMLStyleElement {
  const style = make('style');
  style.textContent = css;
  return style;
}

function card(id: string, name: string, kids: Node[]): HTMLElement {
  const box = make('section', 's-card', make('div', 's-name', name), make('div', 's-box', ...kids));
  box.dataset.topic = id;
  box.querySelector('.s-name')?.setAttribute('role', 'heading');
  return box;
}

function rootOf(element: Element): ParentNode {
  return element.shadowRoot ?? element;
}

function all(page: Page, what: string): HTMLElement[] {
  return [...page.places.values()].flatMap(place => [...place.children].flatMap(one => [...rootOf(one).querySelectorAll<HTMLElement>(what)]));
}

function build(input: Screen.SettingsScreenViewInput, target: HTMLElement): Page {
  const cards = make('div', 's-cards');
  const topics = make('div', 's-topics');
  const empty = make('div', 's-empty', 'No settings match');
  const fields: HTMLInputElement[] = [];
  const act = make('button', 's-act', 'Restore defaults and reload');
  act.addEventListener('click', () => restore?.());
  const page: Page = {
    root: make('div', 's-page'),
    cards,
    end: make('div', 's-links', act),
    topics,
    places: new Map(),
    drawn: '',
    at: '',
    filter: () => {
      const text = fields[0].value.trim().toLowerCase();
      for (const section of all(page, '.s-card')) {
        const name = section.querySelector('.s-name')?.textContent?.toLowerCase() ?? '';
        let any = false;
        for (const row of section.querySelectorAll<HTMLElement>('.o-row')) {
          const fits = !text || name.includes(text) || (row.textContent ?? '').toLowerCase().replace(/\s+/g, ' ').includes(text);
          row.toggleAttribute('data-out', !fits);
          any ||= fits;
        }
        section.toggleAttribute('data-out', !any);
      }
      for (const links of [page.end, ...all(page, '.s-links')]) {
        links.toggleAttribute('data-out', Boolean(text));
      }
      empty.toggleAttribute('hidden', all(page, '.s-card:not([data-out])').length > 0);
      for (const topic of topics.querySelectorAll<HTMLButtonElement>('.s-topic')) {
        topic.disabled = sections(page, topic.dataset.id ?? '').length === 0;
      }
      mark(page);
    },
  };
  empty.hidden = true;
  const find = (): HTMLElement => {
    const field = make('input');
    field.type = 'text';
    field.placeholder = 'Search settings';
    field.spellcheck = false;
    field.setAttribute('aria-label', 'Search settings');
    field.addEventListener('input', () => {
      for (const one of fields) {
        one.value = field.value;
      }
      cards.scrollTop = 0;
      page.filter();
    });
    fields.push(field);
    return make('label', 's-find', glyph('search'), field);
  };
  put(topics, find());
  topics.setAttribute('role', 'tablist');
  topics.setAttribute('aria-orientation', 'vertical');
  topics.addEventListener('keydown', event => {
    const step = event.key === 'ArrowDown' ? 1 : event.key === 'ArrowUp' ? -1 : 0;
    const list = [...topics.querySelectorAll<HTMLButtonElement>('.s-topic:not(:disabled)')];
    const now = list.indexOf(event.target as HTMLButtonElement);
    if (step && now >= 0) {
      event.preventDefault();
      list[(now + step + list.length) % list.length].focus();
    }
  });
  page.end.hidden = true;
  put(cards, empty, page.end);
  const title = make('div', 's-head', 'Settings');
  title.setAttribute('role', 'heading');
  title.setAttribute('aria-level', '1');
  put(page.root, topics, make('div', 's-side', title, find(), cards));
  cards.addEventListener('scroll', () => mark(page), {passive: true});
  put(target, sheet(pageStyles), sheet(styles), sheet(cardStyles), page.root);
  for (const {id, name, icon} of TOPICS) {
    topic(page, `preferences ${id}`, name, icon, input);
  }
  return page;
}

function topic(page: Page, id: string, name: string, icon: string, input: Screen.SettingsScreenViewInput): void {
  const button = make('button', 's-topic', glyph(icon), make('span', '', name));
  button.dataset.id = id;
  button.title = name;
  button.setAttribute('role', 'tab');
  button.addEventListener('click', () => {
    reach(page, id);
    page.at = id.split(' ')[0];
    input.onTabInvoked({tabId: page.at, isUserGesture: true});
  });
  page.topics.append(button);
}

function sections(page: Page, id: string): HTMLElement[] {
  const [view, part] = id.split(' ');
  const place = page.places.get(view);
  const found = place ? [...place.children].flatMap(one => [...rootOf(one).querySelectorAll<HTMLElement>('.s-card:not([data-out])')]) : [];
  return part ? found.filter(one => one.dataset.topic === part) : found;
}

function choose(page: Page, id: string): void {
  for (const one of page.topics.querySelectorAll<HTMLElement>('.s-topic')) {
    one.setAttribute('aria-selected', String(one.dataset.id === id));
  }
}

let held = 0;

function reach(page: Page, id: string): void {
  const first = sections(page, id)[0];
  if (!first) {
    return;
  }
  page.cards.scrollTop += first.getBoundingClientRect().top - page.cards.getBoundingClientRect().top - 4;
  choose(page, id);
  held = performance.now() + 150;
}

function mark(page: Page): void {
  if (performance.now() < held) {
    return;
  }
  const top = page.cards.getBoundingClientRect().top + 40;
  const ids = [...page.topics.querySelectorAll<HTMLElement>('.s-topic')].map(one => one.dataset.id ?? '').filter(id => sections(page, id).length);
  choose(page, ids.filter(id => sections(page, id)[0].getBoundingClientRect().top <= top).at(-1) ?? ids[0] ?? '');
}

export const SCREEN_VIEW: Screen.SettingsScreenView = (input, _output, target) => {
  let page = pages.get(target);
  if (!page) {
    page = build(input, target);
    pages.set(target, page);
  }
  const now = page;
  const ids = input.views.map(view => view.viewId());
  if (ids.join() !== now.drawn) {
    now.drawn = ids.join();
    const fresh = input.views.filter(view => !now.places.has(view.viewId()));
    for (const view of fresh) {
      const id = view.viewId();
      const place = make('div', 's-place');
      now.places.set(id, place);
      now.cards.insertBefore(place, now.end);
      if (id !== 'preferences') {
        topic(now, id, VIEWS[id]?.[0] ?? view.title(), VIEWS[id]?.[1] ?? 'gear', input);
      }
    }
    void Promise.all(fresh.map(view => view.widget())).then(widgets => {
      for (const [index, widget] of widgets.entries()) {
        widget.show(now.places.get(fresh[index].viewId()) as HTMLElement);
      }
      window.requestAnimationFrame(() => {
        now.end.hidden = false;
        now.filter();
        if (now.at !== 'preferences') {
          reach(now, now.at);
        }
      });
    });
  }
  if (input.selectedTabId !== now.at || input.focusTabHeader) {
    now.at = input.selectedTabId;
    if (now.at === 'preferences') {
      now.cards.scrollTop = 0;
      mark(now);
    } else {
      reach(now, now.at);
    }
  }
};

export const CARDS_VIEW: Screen.GenericSettingsTabView = (input, output, target) => {
  if (!target.querySelector('.s-card')) {
    restore = () => input.onRestoreDefaults();
    put(target, ...TOPICS.map(({id, name}) => card(id, name, rows(id))));
  }
  output.highlightSetting = setting => {
    const row = [...target.querySelectorAll<HTMLElement>('.o-row')].find(one => one.dataset.id === setting.name);
    row?.scrollIntoView({block: 'center'});
    row?.removeAttribute('data-lit');
    window.requestAnimationFrame(() => row?.setAttribute('data-lit', ''));
  };
};

const kept = new WeakMap<object, Map<string, HTMLElement>>();

function once(setting: Common.Settings.Setting<unknown>, where: HTMLElement|DocumentFragment, draw: () => HTMLElement): HTMLElement {
  let held = kept.get(where);
  if (!held) {
    held = new Map();
    kept.set(where, held);
  }
  let element = held.get(setting.name);
  if (!element) {
    element = draw();
    held.set(setting.name, element);
  }
  return element;
}

const act = (title: string, icon: string, go: () => void, off = false): LitTemplate =>
    html`<button class="s-press" title=${title} aria-label=${title} ?disabled=${off} @click=${go}>${glyph(icon)}</button>`;

export const IGNORE_VIEW: Ignored.View = (input, _output, target) => {
  const own = (setting: Common.Settings.Setting<boolean>, name: string, about = '', main = false): LitTemplate => {
    const button = once(setting, target, () => flip(setting, name)) as HTMLButtonElement;
    button.disabled = !main && !input.enabled;
    return html`<div class="o-row ${!main && !input.enabled ? 'off' : ''}">
      <div class="o-name"><div>${name}</div>${about ? html`<div class="o-about">${about}</div>` : nothing}</div>${button}</div>`;
  };
  const isNew = input.editingIndex === input.patterns.length;
  const wrong = input.showValidationError && input.validationError;
  const editor = (): LitTemplate => html`<div class="o-row wide" @cancel=${input.onCancelEdit} @keydown=${(event: KeyboardEvent) => {
    if (event.key === 'Enter' && !event.isComposing && event.target instanceof HTMLInputElement) {
      event.consume(true);
      input.onCommitEdit();
    }
  }}>
      <input class="s-write" type="text" autofocus spellcheck="false" placeholder="/framework\\.js$" aria-label="Regular expression for the script’s URL"
        aria-invalid=${wrong ? 'true' : 'false'} .value=${Directives.live(input.editingValue)}
        @input=${(event: Event) => input.onEditorInput((event.target as HTMLInputElement).value)}>
      <div class="s-tools">
        <button class="s-act" @click=${input.onCancelEdit}>Cancel</button>
        <button class="s-act" ?disabled=${input.validationError !== null} @click=${input.onCommitEdit}>${isNew ? 'Add' : 'Save'}</button>
      </div>
      ${wrong ? html`<div class="s-bad" role="alert">${wrong}</div>` : nothing}
    </div>`;
  render(html`
    <style>${styles}</style><style>${cardStyles}</style>
    <section class="s-card">
      <div class="s-name" role="heading">Ignore list</div>
      <div class="s-box">
        ${own(input.enabledSetting, 'Ignore listing', 'The debugger skips these scripts and hides them in stack traces', true)}
        ${own(input.skipContentScriptsSetting, 'Content scripts', 'Injected by extensions')}
        ${own(input.automaticallyIgnoreListSetting, 'Known third-party scripts', 'As marked in source maps')}
        ${own(input.skipAnonymousScriptsSetting, 'Anonymous scripts', 'From eval or the Console')}
        ${input.patterns.map((item, index) => index === input.editingIndex ? editor() : html`
          <div class="o-row ${input.enabled ? '' : 'off'}">
            <div class="o-name s-mono">${item.pattern}</div>
            <div class="s-tools">
              ${act('Edit', 'edit', () => input.onBeginEdit(index), !input.enabled)}
              ${act('Delete', 'bin', () => input.onRemovePattern(index), !input.enabled)}
            </div>
            <button class="o-switch" role="switch" aria-label=${item.pattern} aria-checked=${item.disabled ? 'false' : 'true'} ?disabled=${!input.enabled}
              @click=${() => input.onTogglePattern(index, Boolean(item.disabled))}><i></i></button>
          </div>`)}
        ${isNew ? editor() : html`
          <div class="o-row ${input.enabled ? '' : 'off'}">
            <div class="o-name">Scripts whose URL matches a pattern</div>
            <button class="s-act" ?disabled=${!input.enabled} @click=${input.onAddPatternClick}>Add</button>
          </div>`}
      </div>
    </section>`, target);
};

const SETS: Array<[string, string]> = [['devToolsDefault', 'DevTools'], ['vsCode', 'Visual Studio Code']];

function keysOf(item: Keys.ActionRowViewData): string {
  return item.rows.map(row => row.value).join(', ');
}

function shortcut(item: Keys.ActionRowViewData, input: Keys.ViewInput, wasEditing: boolean): LitTemplate {
  const isOwn = item.hasDefaultShortcutWhenEmpty || item.rows.some(row => row.isModified);
  return html`
    <div class="o-row ${item.isEditing ? 'wide' : ''}" role="listitem" tabindex=${item.tabIndex} ?autofocus=${item.isAutofocus && wasEditing} @cancel=${input.onDiscardChanges}
      @focusin=${() => input.onActionFocused(item.action)} @keydown=${item.isEditing ? input.onEditingRowKeyDown : nothing}>
      <div class="o-name">${item.actionTitle}</div>
      ${item.isEditing ? html`
        <div class="s-tools">
          ${repeat(item.rows, row => row.shortcut, row => html`
            <input class="s-write" placeholder="Press keys" spellcheck="false" maxlength="0" ?autofocus=${row.isAutofocus} aria-label="Shortcut"
              aria-invalid=${row.isInvalid ? 'true' : 'false'} .value=${row.value}
              @keydown=${(event: KeyboardEvent) => input.onShortcutInputKeyDown(row.shortcut, event)}
              @focus=${() => input.onShortcutInputFocus(row.shortcut)} @blur=${input.onShortcutInputBlur}>
            ${act('Remove shortcut', 'bin', () => input.onDeleteShortcut(row.shortcut))}`)}
          <button class="s-act" ?autofocus=${item.rows.length === 0} @click=${input.onAddShortcut}>Add a shortcut</button>
          ${act('Reset shortcuts for this action', 'undo', input.onResetShortcutsToDefaults)}
          <button class="s-act" @click=${input.onDiscardChanges}>Cancel</button>
          <button class="s-act" ?disabled=${item.isConfirmDisabled} @click=${input.onConfirmChanges}>Save</button>
        </div>
        ${item.errorMessage ? html`<div class="s-bad" role="alert">${item.errorMessage}</div>` : nothing}` : html`
        <button class="s-keys ${isOwn ? 'own' : ''}" tabindex=${item.tabIndex} title=${isOwn ? 'Changed by you. Click to change it' : 'Click to change it'}
          aria-label=${`Change shortcut, now ${keysOf(item) || 'none'}`} @click=${() => input.onStartEditing(item.action)}>${keysOf(item) || 'None'}</button>`}
    </div>`;
}

export const KEYS_VIEW: Keys.View = (input, _output, target) => {
  const wasEditing = (target as HTMLElement|DocumentFragment).querySelector('.o-row.wide') !== null;
  const groups: Array<{name: string, items: Keys.ActionRowViewData[]}> = [];
  for (const item of input.items) {
    if (typeof item === 'string') {
      groups.push({name: `${UI.ActionRegistration.getLocalizedActionCategory(item) || 'Other'} shortcuts`, items: []});
    } else {
      groups.at(-1)?.items.push(item);
    }
  }
  render(html`
    <style>${styles}</style><style>${cardStyles}</style>
    <section class="s-card">
      <div class="s-name" role="heading">Shortcuts</div>
      <div class="s-box"><div class="o-row"><div class="o-name">Match shortcuts from</div>
        ${once(input.keybindsSetSetting, target, () => pick(input.keybindsSetSetting, 'Match shortcuts from', SETS))}</div></div>
    </section>
    <div role="list" @keydown=${input.onListKeyDown}>
      ${repeat(groups, group => group.name, group => html`
        <section class="s-card">
          <div class="s-name" role="heading">${group.name}</div>
          <div class="s-box">${repeat(group.items, item => item.actionId, item => shortcut(item, input, wasEditing))}</div>
        </section>`)}
    </div>
    <div class="s-links"><button class="s-act" @click=${input.onRestoreDefaultShortcuts}>Restore default shortcuts</button></div>`, target);
};
