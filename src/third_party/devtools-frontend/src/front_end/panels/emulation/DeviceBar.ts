import * as Common from '../../core/common/common.js';
import * as SDK from '../../core/sdk/sdk.js';
import * as EmulationModel from '../../models/emulation/emulation.js';
import * as UI from '../../ui/legacy/legacy.js';
import {Directives, html, type LitTemplate, nothing, render} from '../../ui/lit/lit.js';
import * as SettingsUI from '../../ui/settings/settings.js';
import * as MobileThrottling from '../mobile_throttling/mobile_throttling.js';

import type {ViewInput} from './DeviceModeToolbar.js';
import {DeviceModeView} from './DeviceModeView.js';

const {ifDefined, live, repeat} = Directives;
const {MinDeviceSize, MaxDeviceSize, MaxDeviceScaleFactor} = EmulationModel.DeviceModeModel;

let close: () => void = () => {};

export function closing(done: () => void): void {
  close = done;
}

const SAVING: ReadonlyArray<[SDK.EmulationModel.DataSaverOverride, string]> = [
  [SDK.EmulationModel.DataSaverOverride.UNSET, 'Save-Data'],
  [SDK.EmulationModel.DataSaverOverride.ENABLED, 'Save-Data on'],
  [SDK.EmulationModel.DataSaverOverride.DISABLED, 'Save-Data off'],
];

interface Choice {
  title: string;
  value: string|number;
  selected: boolean;
}

function step(event: KeyboardEvent): void {
  const input = event.target as HTMLInputElement;
  const value = UI.UIUtils.modifiedFloatNumber(Number(input.value || input.placeholder), event);
  if (value !== null) {
    event.preventDefault();
    input.value = String(Math.min(Math.max(value, MinDeviceSize), MaxDeviceSize));
    input.dispatchEvent(new Event('change'));
  } else if (event.key === 'Enter') {
    input.blur();
  }
}

const length = (title: string, value: string, placeholder: string, off: boolean, done: (event: Event) => void):
    LitTemplate => html`
  <input type="number" min=${MinDeviceSize} max=${MaxDeviceSize} title=${title} aria-label=${title}
         .value=${live(value)} placeholder=${ifDefined(placeholder || undefined)} ?disabled=${off}
         @focus=${(event: Event) => (event.target as HTMLInputElement).select()}
         @keydown=${step} @change=${done}>`;

const choose = (title: string, all: Choice[], off: boolean, done: (event: Event) => void): LitTemplate => html`
  <label class="pick"><select title=${title} aria-label=${title} ?disabled=${off} @change=${done}>
    ${repeat(all, one => one.value, one => html`
      <option value=${one.value} .selected=${live(one.selected)}>${one.title}</option>`)}
  </select></label>`;

const flip = (title: string, icon: string, setting: Common.Settings.Setting<boolean>): LitTemplate => html`
  <button class="icon" title=${title} aria-label=${title} aria-pressed=${setting.get()}
          style="--icon: var(--image-file-${icon})" @click=${() => setting.set(!setting.get())}></button>`;

function capture(event: Event): void {
  const select = event.target as HTMLSelectElement;
  const full = select.value === 'full';
  select.selectedIndex = 0;
  DeviceModeView.captureScreenshot(full);
}

const mark = (title: string, on: boolean): string => on ? `✓ ${title}` : title;

function more(event: Event, acts: Array<() => void>): void {
  const select = event.target as HTMLSelectElement;
  const act = acts[Number(select.value)];
  select.selectedIndex = 0;
  act?.();
}

const show = (id: string) => (): void => {
  UI.Dialog.Dialog.getInstance()?.hide();
  void UI.ViewManager.ViewManager.instance().showView(id, true);
};

export function draw(input: ViewInput, _output: undefined, target: HTMLElement|DocumentFragment): void {
  const model = EmulationModel.DeviceModeModel.DeviceModeModel.instance();
  const settings = Common.Settings.Settings.instance();
  const saving = settings.resolve(SDK.SDKSettings.dataSaverSettingDescriptor);
  const media = settings.resolve(SettingsUI.EmulationSettings.showMediaQueryInspectorSettingDescriptor);
  const rulers = settings.resolve(SettingsUI.EmulationSettings.showRulersSettingDescriptor);
  const postures: Array<[string, string]> = input.showPostureItem ? [['Closed', 'Continuous'], ['Open', 'Folded']] : [];
  const posture = (value: string): void => {
    const select = document.createElement('select');
    select.append(new Option(value, value));
    select.addEventListener('change', input.onPostureChange);
    select.dispatchEvent(new Event('change'));
  };
  const fixed = !input.isResponsive;
  const {responsive, standard, custom} = input.deviceModeOptions;
  const density = (event: Event): void => {
    const value = Number((event.target as HTMLInputElement).value);
    model.deviceScaleFactorSetting().set(Math.min(Math.max(value || 0, 0), MaxDeviceScaleFactor));
  };
  const kinds = fixed ? input.uaOptions.map(one => ({...one, selected: one.value === model.appliedUserAgentType()})) :
                        input.uaOptions;
  const option = (one: {title: string, selected: boolean}): LitTemplate =>
      html`<option value=${one.title} .selected=${live(one.selected)}>${one.title}</option>`;
  const shut = html`
    <button class="icon" title="Close device view" aria-label="Close device view" style="--icon: var(--image-file-cross)"
            @click=${() => close()}></button>`;
  render(html`
    <span class="part">
    <label class="pick strong"><select title="Device" aria-label="Device" @change=${input.onDeviceChange}>
      <option value="Responsive" .selected=${live(responsive.selected)}>${responsive.title}</option>
      ${custom.length ? html`<optgroup label="Custom">${repeat(custom, one => one.title, option)}</optgroup>` : nothing}
      ${standard.map(group => html`
        <optgroup label=${EmulationModel.EmulatedDevices.getCategoryTitle(group.category)}>
          ${repeat(group.options, one => one.title, option)}
        </optgroup>`)}
      <option value="Edit">Edit devices</option>
    </select></label>
    <span class="size">
      ${length('Width', input.widthValue, '', fixed, input.onWidthChange)}
      <span>×</span>
      ${length('Height', input.heightValue, input.heightPlaceholder, fixed, input.onHeightChange)}
    </span>
    <button class="icon" title=${input.modeButtonTitle} aria-label=${input.modeButtonTitle}
            style="--icon: var(--image-file-rotate)" ?disabled=${input.modeButtonDisabled}
            @click=${input.onModeMenuClick}></button>
    ${input.showPostureItem ? html`<span class="wide">${choose('Fold', [
      {title: 'Closed', value: 'Continuous', selected: input.postureText === 'Continuous'},
      {title: 'Open', value: 'Folded', selected: input.postureText === 'Folded'},
    ], false, input.onPostureChange)}</span>` : nothing}
    ${input.showSpanButton ? html`
      <button class="icon" title="Both screens" aria-label="Both screens" style="--icon: var(--image-file-columns)"
              @click=${input.onSpanClick}></button>` : nothing}
    ${choose('Zoom', input.scaleOptions.map(one => one.value ? one : {
      ...one, title: one.selected ? `Fit ${Math.round(model.scale() * 100)}%` : 'Fit'}), false, input.onScaleChange)}
    <span class="shut early">${shut}</span>
    </span>
    <span class="part">
    <label class="ratio" title="Device pixel ratio">DPR
      <input type="number" min="0" max=${MaxDeviceScaleFactor} step="0.125" aria-label="Device pixel ratio"
             .value=${live(String(Number(model.appliedDeviceScaleFactor().toFixed(3))))} ?disabled=${fixed}
             @focus=${(event: Event) => (event.target as HTMLInputElement).select()}
             @keydown=${(event: KeyboardEvent) => event.key === 'Enter' && (event.target as HTMLElement).blur()}
             @change=${density}></label>
    ${choose('Device type', kinds, fixed, input.onUAChange)}
    <label class="pick"><select ${UI.Widget.widget(MobileThrottling.NetworkThrottlingSelector.NetworkThrottlingSelect, {
      title: 'Network',
      bindToGlobalConditions: true,
    })}></select></label>
    <span class="save">${choose('Save-Data header', SAVING.map(([value, title]) => ({value, title, selected: saving.get() === value})), false,
             (event: Event) => saving.set((event.target as HTMLSelectElement).value as SDK.EmulationModel.DataSaverOverride))}</span>
    <span class="end">
      ${flip('Media queries', 'queries', media)}
      ${flip('Rulers', 'rulers', rulers)}
      <label class="icon" style="--icon: var(--image-file-camera)"><select title="Screenshot" aria-label="Screenshot" @change=${capture}>
        <option value="" hidden selected></option>
        <option value="view">Visible part</option>
        <option value="full">Full page</option>
      </select></label>
      <button class="icon" title="Rendering" aria-label="Rendering" style="--icon: var(--image-file-brightness)"
              @click=${show('rendering')}></button>
      <button class="icon" title="Sensors" aria-label="Sensors" style="--icon: var(--image-file-place)"
              @click=${show('sensors')}></button>
    </span>
    <label class="icon rest" style="--icon: var(--image-file-dots-horizontal)"><select title="More" aria-label="More"
        @change=${(event: Event) => more(event, [
          ...postures.map(([, value]) => (): void => posture(value)),
          ...SAVING.map(([value]) => (): void => saving.set(value)),
          () => media.set(!media.get()),
          () => rulers.set(!rulers.get()),
          () => DeviceModeView.captureScreenshot(false),
          () => DeviceModeView.captureScreenshot(true),
          show('rendering'),
          show('sensors'),
        ])}>
      <option value="" hidden selected></option>
      ${postures.length ? html`<optgroup label="Fold">${postures.map(([title, value], index) => html`
        <option value=${index}>${mark(title, input.postureText === value)}</option>`)}</optgroup>` : nothing}
      <optgroup label="Save-Data" class="narrow">${SAVING.map(([value], index) => html`
        <option value=${postures.length + index}>${mark(['Default', 'On', 'Off'][index], saving.get() === value)}</option>`)}</optgroup>
      <optgroup label="View">
        ${[mark('Media queries', media.get()), mark('Rulers', rulers.get()), 'Screenshot of visible part', 'Screenshot of full page',
           'Rendering', 'Sensors'].map((title, index) => html`
          <option value=${postures.length + SAVING.length + index}>${title}</option>`)}
      </optgroup>
    </select></label>
    <span class="shut late">${shut}</span>
    </span>
  `, target, {container: {classes: ['device-mode-toolbar']}});
}
