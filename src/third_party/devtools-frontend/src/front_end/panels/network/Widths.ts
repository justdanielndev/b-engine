import * as Platform from '../../core/platform/platform.js';
import type * as DataGrid from '../../ui/legacy/components/data_grid/data_grid.js';

const FIT = ['method', 'status', 'type', 'size', 'time'];
const known = new Map<string, number>();
let pen: CanvasRenderingContext2D|null = null;
let extra = 0;
let late: Array<[DataGrid.DataGrid.DataGridImpl<unknown>, HTMLElement]> = [];
let tries = 0;

function isReady(row: HTMLElement): boolean {
  const cell = pen ? null : row.querySelector('td');
  const style = cell && getComputedStyle(cell);
  if (style?.fontSize) {
    pen = document.createElement('canvas').getContext('2d') as CanvasRenderingContext2D;
    pen.font = `${style.fontWeight} ${style.fontSize} ${style.fontFamily}`;
    extra = parseFloat(style.paddingLeft) + parseFloat(style.paddingRight) + 3;
  }
  return pen !== null;
}

const shown = new ResizeObserver(entries => {
  if (entries.some(entry => entry.contentRect.width)) {
    tries = 40;
    again();
  }
});

function again(): void {
  const all = late;
  if (all.some(([, row]) => isReady(row))) {
    shown.disconnect();
    late = [];
    for (const [grid, row] of all) {
      fit(grid, row);
    }
  } else if (all.length && --tries > 0) {
    window.setTimeout(again, 50);
  }
}

function wide(text: string): number {
  let out = known.get(text);
  if (out === undefined) {
    out = Math.ceil((pen?.measureText(text).width ?? 0) + extra);
    known.set(text, out);
  }
  return out;
}

export function fit(grid: DataGrid.DataGrid.DataGridImpl<unknown>|null, row: HTMLElement): void {
  if (!grid) {
    return;
  }
  if (!isReady(row)) {
    shown.observe(grid.element);
    late = [...late.slice(-300), [grid, row]];
    return;
  }
  for (const id of FIT) {
    const cell = row.querySelector(`.${id}-column`);
    if (!cell) {
      continue;
    }
    const text = [...cell.childNodes].filter(one => one.nodeType === Node.TEXT_NODE).map(one => one.textContent).join('').trim();
    if (text) {
      const more = cell.querySelector('.always-visible') ? ' …' : '';
      grid.widen(id, wide(Platform.StringUtilities.trimMiddle(text, 24) + more));
    }
  }
  const name = row.querySelector('.name-column');
  const owner = name?.querySelector('.network-owner');
  if (name && owner) {
    const text = owner.previousElementSibling?.textContent ?? '';
    const icons = name.querySelectorAll(':scope > :not(.network-named, .network-cell-subtitle)').length;
    grid.widen('name', Math.min(60, wide(text) - extra) + wide(owner.textContent ?? '') + owner.querySelectorAll('.network-unsure').length * 16 + 30 + icons * 21, true);
  }
}
