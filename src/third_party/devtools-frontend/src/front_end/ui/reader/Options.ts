import * as Common from '../../core/common/common.js';
import * as UI from '../legacy/legacy.js';
import * as Stored from '../settings/settings.js';

import {glyph, type Kid, make, menu, put} from './Kit.js';
import optionsStyles from './options.css.js';

type Setting = Common.Settings.Setting<unknown>;

export interface Row {
  id: string;
  name: string;
  about?: string;
  values?: Array<[string, string]>;
  begins?: boolean;
}

export interface Topic {
  id: string;
  name: string;
  icon: string;
  rows: Row[];
}

export const TOPICS: Topic[] = [
  {
    id: 'sources',
    name: 'Sources',
    icon: 'brackets',
    rows: [
      {id: 'code-tab', name: 'Elements and Sources in one tab'},
      {id: 'sources.word-wrap', name: 'Word wrap'},
      {
        id: 'text-editor-indent',
        name: 'Indentation',
        values: [['  ', '2 spaces'], ['    ', '4 spaces'], ['        ', '8 spaces'], ['\t', 'Tab']],
      },
      {id: 'show-whitespaces-in-editor', name: 'Whitespace characters', values: [['none', 'None'], ['trailing', 'Trailing'], ['all', 'All']]},
      {id: 'auto-pretty-print-minified', name: 'Pretty print minified files'},
      {id: 'text-editor-autocompletion', name: 'Autocompletion'},
      {id: 'text-editor-bracket-closing', name: 'Auto closing brackets'},
      {id: 'inline-variable-values', name: 'Inline variable values', about: 'While the debugger is paused'},
      {id: 'js-source-maps-enabled', name: 'JavaScript source maps'},
      {id: 'css-source-maps-enabled', name: 'CSS source maps'},
    ],
  },
  {
    id: 'elements',
    name: 'Elements',
    icon: 'code',
    rows: [
      {id: 'dom-word-wrap', name: 'Word wrap'},
      {id: 'show-html-comments', name: 'HTML comments'},
      {id: 'show-ua-shadow-dom', name: 'User agent shadow DOM'},
      {id: 'show-detailed-inspect-tooltip', name: 'Detailed inspect tooltip', about: 'Size, font and contrast while picking an element'},
      {id: 'show-metrics-rulers', name: 'Rulers on hover'},
    ],
  },
  {
    id: 'console',
    name: 'Console',
    icon: 'terminal',
    rows: [
      {id: 'preserve-console-log', name: 'Preserve log', about: 'When the page changes'},
      {id: 'console-timestamps-enabled', name: 'Timestamps'},
      {id: 'console-group-similar', name: 'Group similar messages'},
      {id: 'network-messages', name: 'Network messages'},
      {id: 'monitoring-xhr-enabled', name: 'Log XMLHttpRequests'},
      {id: 'console-shows-cors-errors', name: 'CORS errors'},
      {id: 'selected-context-filter-enabled', name: 'Selected context only'},
      {id: 'console-eager-eval', name: 'Eager evaluation', about: 'Shows the result while typing'},
      {id: 'console-history-autocomplete', name: 'Autocomplete from history'},
      {id: 'console-user-activation-eval', name: 'Treat evaluation as user action', about: 'Code run here may open windows or play sound'},
    ],
  },
  {
    id: 'network',
    name: 'Network',
    icon: 'arrow-up-down',
    rows: [
      {id: 'network-log.preserve-log', name: 'Preserve log', about: 'When the page changes'},
      {id: 'cache-disabled', name: 'Disable cache', about: 'While the developer tools are open'},
      {id: 'network-log-show-overview', name: 'Timeline', begins: false},
      {id: 'network-log-large-rows', name: 'Large rows', begins: false},
      {id: 'network-record-film-strip-setting', name: 'Screenshots while loading', begins: false},
    ],
  },
  {
    id: 'debugger',
    name: 'Page',
    icon: 'global',
    rows: [{id: 'java-script-disabled', name: 'Disable JavaScript'}],
  },
];

export const styles: string = optionsStyles;

function settingOf(row: Row): Setting|null {
  const settings = Common.Settings.Settings.instance();
  const one = Stored.SettingUIRegistration.getRegisteredSettings().find(({descriptor}) => descriptor.name === row.id);
  return one                   ? settings.resolve(one.descriptor) :
      row.begins !== undefined ? settings.createSetting(row.id, row.begins) as Setting :
                                 null;
}

function follow(element: HTMLElement, setting: Setting, draw: () => void): void {
  let seen = false;
  const change = (): void => {
    seen ||= element.isConnected;
    if (seen && !element.isConnected) {
      setting.removeChangeListener(change);
    } else {
      draw();
    }
  };
  setting.addChangeListener(change);
  draw();
}

export function flip(setting: Setting, name: string): HTMLButtonElement {
  const button = make('button', 'o-switch', make('i'));
  button.setAttribute('role', 'switch');
  button.setAttribute('aria-label', name);
  button.addEventListener('click', () => setting.set(!setting.get()));
  follow(button, setting, () => button.setAttribute('aria-checked', String(Boolean(setting.get()))));
  return button;
}

export function pick(setting: Setting, name: string, values: ReadonlyArray<[string, string]>): HTMLButtonElement {
  const text = make('span');
  const chosen = (): [string, string] => values.find(([value]) => value === setting.get()) ?? values[0];
  const button = make('button', 'o-pick', text, glyph('r-updown'));
  button.setAttribute('aria-haspopup', 'menu');
  button.addEventListener('click', event => menu(event, list => {
                                     for (const [value, title] of values) {
                                       list.defaultSection().appendCheckboxItem(
                                           title, () => setting.set(value), {checked: chosen()[0] === value, jslogContext: 'value'});
                                     }
                                   }));
  follow(button, setting, () => {
    const now = chosen()[1];
    text.textContent = now;
    button.setAttribute('aria-label', `${name}: ${now}`);
  });
  return button;
}

export function line(name: Kid, about: Kid, ...controls: Kid[]): HTMLElement {
  return make('div', 'o-row', make('div', 'o-name', make('div', '', name), about && make('div', 'o-about', about)), ...controls);
}

function rowOf(row: Row): HTMLElement|null {
  const setting = settingOf(row);
  if (!setting) {
    return null;
  }
  const element = line(row.name, row.about, row.values ? pick(setting, row.name, row.values) : flip(setting, row.name));
  element.dataset.id = row.id;
  return element;
}

export function rows(id: string): HTMLElement[] {
  return TOPICS.find(topic => topic.id === id)?.rows.map(rowOf).filter(row => row !== null) ?? [];
}

const ICONS: Record<string, string> = {
  updown: 'M8 9l4 -4l4 4 M16 15l-4 4l-4 -4',
  sliders: 'M12 6a2 2 0 1 0 4 0a2 2 0 1 0 -4 0 M4 6l8 0 M16 6l4 0 M6 12a2 2 0 1 0 4 0a2 2 0 1 0 -4 0 M4 12l2 0 M10 12l10 0 M15 18a2 2 0 1 0 4 0a2 2 0 1 0 -4 0 M4 18l11 0 M19 18l1 0',
};

for (const [name, path] of Object.entries(ICONS)) {
  const svg =
      `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="black" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="${
          path}"/></svg>`;
  document.documentElement.style.setProperty(`--image-file-r-${name}`,
                                             `url("data:image/svg+xml,${encodeURIComponent(svg)}")`);
}

let shown: {pane: UI.GlassPane.GlassPane, from: Element}|null = null;

export function shut(): void {
  const now = shown;
  shown = null;
  now?.pane.hide();
}

export function open(id: string, from: HTMLElement): void {
  const again = shown?.from === from;
  shut();
  if (again) {
    return;
  }
  const pane = new UI.GlassPane.GlassPane();
  const box = make('div', 'o-sheet', ...rows(id));
  box.tabIndex = -1;
  box.setAttribute('role', 'dialog');
  box.setAttribute('aria-label', from.title);
  pane.registerRequiredCSS(optionsStyles);
  pane.setPointerEventsBehavior(UI.GlassPane.PointerEventsBehavior.PIERCE_GLASS_PANE);
  pane.setSizeBehavior(UI.GlassPane.SizeBehavior.MEASURE_CONTENT);
  pane.setAnchorBehavior(UI.GlassPane.AnchorBehavior.PREFER_BOTTOM);
  pane.setMarginBehavior(UI.GlassPane.MarginBehavior.NO_MARGIN);
  const at = from.getBoundingClientRect();
  pane.setContentAnchorBox(new AnchorBox(Math.max(0, at.right - 326), at.top - 4, Math.min(326, at.right), at.height + 8));
  pane.setOutsideClickCallback(event => {
    const path = event.composedPath();
    if (!path.includes(from) && !path.some(one => one instanceof Element && one.matches('.soft-context-menu'))) {
      shut();
    }
  });
  box.addEventListener('keydown', event => {
    if (event.key === 'Escape') {
      event.preventDefault();
      event.stopPropagation();
      shut();
      from.focus();
    }
  });
  put(pane.contentElement, box);
  pane.show(from.ownerDocument);
  shown = {pane, from};
  box.focus();
}
