import * as Common from '../../core/common/common.js';
import * as Formatter from '../../models/formatter/formatter.js';
import * as CodeMirror from '../../third_party/codemirror.next/codemirror.next.js';
import * as CodeHighlighter from '../components/code_highlighter/code_highlighter.js';
import * as TextEditor from '../components/text_editor/text_editor.js';

import {Json} from './Json.js';
import {act, around, bytes, command, copy, count, glyph, make, mark, moment, press, put, seek} from './Kit.js';
import {close, looksLikeJson, open, type Opened} from './Layers.js';
import {Rows} from './Rows.js';
import {Tree} from './Tree.js';

const LARGE = 1_500_000;

export interface Value {
  text: string;
  mime?: string;
  typed?: boolean;
  bytes?: Uint8Array;
  name?: string;
}

export class Reader {
  readonly element: HTMLElement;
  readonly #bar: HTMLElement;
  readonly #body: HTMLElement;
  readonly #flaw: HTMLElement;
  #value: Value = {text: ''};
  #opened: Opened = {layers: [], text: '', tree: false};
  #tree: Tree|null = null;
  #editor: TextEditor.TextEditor.TextEditor|null = null;
  #editing = false;
  #stored = false;
  #laid = true;
  #query = '';
  #find: HTMLInputElement|null = null;
  #tell: HTMLElement|null = null;
  #drafts = new Map<string, string>();
  #work: AbortController|null = null;
  #lines: {rows: Rows, text: string[], hits: number[], hit: number}|null = null;
  save: ((text: string) => Promise<string|null>)|null = null;
  more: (() => HTMLElement[])|null = null;
  finds = true;
  #free = false;

  constructor() {
    this.#bar = make('div', 'r-bar');
    this.#flaw = make('div', 'r-flaw');
    this.#body = make('div', 'r-body');
    this.element = make('div', 'r-reader', this.#bar, this.#flaw, this.#body);
    this.element.addEventListener('keydown', event => {
      if (event.key === 'f' && command(event) && !this.#editing && this.#find?.isConnected) {
        event.preventDefault();
        event.stopPropagation();
        this.#find.focus();
        this.#find.select();
      }
    });
  }

  get editing(): boolean {
    return this.#editing;
  }

  get value(): Value {
    return this.#value;
  }

  show(value: Value, keep = false): void {
    if (this.#editing) {
      this.#keep();
    }
    const same = keep && this.#tree !== null && !this.#editing;
    this.#work?.abort();
    this.#editing = false;
    this.#value = value;
    this.#opened = value.typed ? {layers: [], text: value.text, tree: true} : open(value.text);
    if (!keep) {
      this.#stored = false;
      this.#laid = true;
    }
    put(this.#flaw);
    if (same && this.#opened.tree && !this.#stored) {
      this.#tree?.set(Json.parse(this.#opened.text, value.typed), true);
      this.#head();
      return;
    }
    this.#draw();
  }

  find(query: string, go = true): void {
    this.#query = query;
    if (this.#find && this.#find.value !== query) {
      this.#find.value = query;
    }
    if (this.#tree) {
      void this.#tree.find(query, go);
    } else if (this.#lines) {
      this.#findLine(query);
    } else if (this.#editor) {
      this.#findCode(0);
    }
  }

  step(by: number): void {
    if (this.#tree) {
      this.#tree.step(by);
    } else if (this.#lines) {
      this.#stepLine(by);
    } else {
      this.#findCode(by);
    }
  }

  result(): string {
    const text = this.#editor && this.#editing ? this.#editor.state.doc.toString() : this.#before();
    if (!this.#opened.tree || this.#stored) {
      return this.#stored ? text : close(this.#opened, text);
    }
    const json = Json.parse(text, this.#value.typed);
    const tight = !this.#value.typed && !/\n/.test(this.#opened.text.trim());
    return close(this.#opened, json.flaw || !tight ? text : json.compact());
  }

  edit(focus = true): void {
    if (!this.save) {
      return;
    }
    this.#free = !focus;
    const draft = this.#drafts.get(this.#id());
    const text = draft ?? this.#before();
    const mime = this.#mime();
    this.#editing = true;
    this.#tree = null;
    this.#lines = null;
    this.#head();
    put(this.#flaw);
    if (draft !== undefined) {
      put(this.#flaw, make('span', 'r-note', 'This is what you had typed before.'), act('Start from the value', () => {
            this.#drafts.delete(this.#id());
            this.edit();
          }, 'quiet'));
    }
    void this.#mount(text, mime, true, focus);
  }

  focus(): void {
    this.#editor?.editor.focus();
  }

  say(wrong: string): void {
    put(this.#flaw, ...(wrong ? [glyph('warning'), make('span', '', wrong)] : []));
  }

  #tellFound(text: string): void {
    if (this.#tell) {
      this.#tell.textContent = text;
    }
  }

  #id(): string {
    return this.#value.name ?? '';
  }

  #keep(): void {
    const text = this.#editor?.state.doc.toString();
    if (text !== undefined && text !== this.#before()) {
      this.#drafts.set(this.#id(), text);
    }
  }

  #leave(): void {
    this.#keep();
    this.#editing = false;
    put(this.#flaw);
    this.#draw();
  }

  #before(): string {
    if (this.#stored) {
      return this.#value.text;
    }
    return this.#opened.tree ? Json.parse(this.#opened.text, this.#value.typed).pretty() : this.#opened.text;
  }

  #mime(): string {
    if (this.#value.typed) {
      return 'text/javascript';
    }
    return this.#opened.tree && !this.#stored ?
        'application/json' :
        this.#value.mime || (/^\s*<[!a-z]/i.test(this.#opened.text) ? 'text/html' : 'text/plain');
  }

  #codes(): boolean {
    return /javascript|css|html|xml|svg/.test(this.#mime()) && !this.#value.typed;
  }

  #head(): void {
    this.element.toggleAttribute('data-editing', this.#editing);
    const opened = this.#opened;
    const names = opened.layers.map(layer => layer.name);
    if (opened.tree && !this.#value.typed && !names.includes('JWT') && !names.includes('Form')) {
      names.push('JSON');
    }
    const chips = make('button', 'r-layers', ...names.map(name => make('span', 'r-chip', name)));
    chips.title = this.#stored ? 'Show it readable' : 'Show it as it is stored';
    chips.toggleAttribute('data-off', this.#stored);
    chips.addEventListener('click', () => {
      this.#stored = !this.#stored;
      this.#draw();
    });
    const time = !opened.tree ? moment(opened.text.trim()) : null;
    if (this.#editing && this.#free) {
      put(this.#bar, names.length > 0 && chips);
      return;
    }
    if (this.#editing) {
      const keep = act('Save', () => void this.#apply(), 'main');
      put(this.#bar, names.length > 0 && !this.#stored && chips, make('span', 'r-gap'),
          act('Cancel', () => this.#leave(), 'quiet'), keep);
      return;
    }
    const find = this.#find = seek('Find', text => this.find(text));
    find.classList.add('small');
    find.value = this.#query;
    find.addEventListener('keydown', event => {
      if (event.key === 'Enter') {
        event.preventDefault();
        this.step(event.shiftKey ? -1 : 1);
      } else if (event.key === 'Escape' && find.value) {
        event.stopPropagation();
        this.find('');
      }
    });
    this.#tell = make('span', 'r-tell');
    const many = (this.#tree?.json?.length ?? 0) > 12;
    const lay = this.#codes() && !this.#value.bytes && press(this.#laid ? 'As it was sent' : 'Laid out', 'brackets', () => {
      this.#laid = !this.#laid;
      this.#draw();
    });
    lay && lay.toggleAttribute('data-on', this.#laid);
    put(this.#bar, names.length > 0 && chips, time !== null && make('span', 'r-hint', around(time)),
        make('span', 'r-gap'), this.#tell, this.finds && opened.text.length > 60 && find,
        many && press('Open all', 'r-open-all', () => this.#tree?.openAll()),
        many && press('Close all', 'r-close-all', () => this.#tree?.closeAll()), lay,
        this.save && press('Edit as text', 'edit', () => this.edit()), ...(this.more?.() ?? []),
        !this.#value.bytes && press('Copy', 'copy', () => copy(this.#before())));
  }

  #draw(): void {
    this.#work?.abort();
    const work = this.#work = new AbortController();
    this.#tree = null;
    this.#editor = null;
    this.#lines = null;
    const opened = this.#opened;
    if (this.#value.bytes) {
      this.#head();
      this.#hex(this.#value.bytes);
      return;
    }
    if (opened.tree && !this.#stored) {
      this.#plant(Json.parse(opened.text, this.#value.typed));
      return;
    }
    const text = this.#stored ? this.#value.text : opened.text;
    if (!this.#stored && !opened.layers.length && text.length > LARGE && looksLikeJson(text)) {
      void this.#large(text, work.signal);
      return;
    }
    this.#head();
    if (!this.#stored && this.#codes() && text.length < LARGE) {
      void this.#code(text, work.signal);
      return;
    }
    this.#plain(text);
  }

  #plant(json: Json): void {
    const tree = this.#tree = new Tree();
    tree.found = find =>
        this.#tellFound(!this.#query ? '' : find.all ? `${count(find.at)} of ${count(find.all)}` : 'None');
    if (this.save) {
      tree.edit = text => void this.#put(text);
    }
    put(this.#body, tree.element);
    this.#head();
    tree.set(json);
    if (this.#query) {
      void tree.find(this.#query, false);
    }
  }

  async #large(text: string, signal: AbortSignal): Promise<void> {
    put(this.#bar);
    put(this.#body, make('div', 'r-none', `Reading ${bytes(text.length)}`));
    const json = await Json.read(text, false, signal).catch(() => null);
    if (!json || signal.aborted) {
      return;
    }
    if (json.flaw) {
      this.#head();
      this.#plain(text);
      return;
    }
    this.#opened = {layers: [], text, tree: true};
    this.#plant(json);
  }

  async #code(text: string, signal: AbortSignal): Promise<void> {
    const mime = this.#mime();
    if (this.#laid) {
      const type = Common.ResourceType.ResourceType.fromMimeType(mime);
      const done = await Formatter.ScriptFormatter.format(type, mime, text, '  ').catch(() => null);
      if (signal.aborted) {
        return;
      }
      text = done?.formattedContent ?? text;
    }
    await this.#mount(text, mime, false);
  }

  async #mount(text: string, mime: string, change: boolean, focus = true): Promise<void> {
    const language = await CodeHighlighter.CodeHighlighter.languageFromMIME(mime);
    const keys = CodeMirror.keymap.of([
      {
        key: 'Mod-s',
        run: () => {
          void this.#apply(true);
          return true;
        },
      },
      {
        key: 'Escape',
        run: () => {
          this.#leave();
          return true;
        },
      },
    ]);
    const state = CodeMirror.EditorState.create({
      doc: text,
      extensions: [
        change ? CodeMirror.Prec.highest(keys) : [],
        TextEditor.Config.baseConfiguration(text),
        language ?? [],
        change ? CodeMirror.placeholder('Value') : [],
        change ? TextEditor.Config.closeBrackets.instance() : CodeMirror.EditorState.readOnly.of(true),
        TextEditor.Config.codeFolding.instance(),
        CodeMirror.EditorView.lineWrapping,
      ],
    });
    const editor = this.#editor = new TextEditor.TextEditor.TextEditor(state);
    editor.className = 'r-editor';
    editor.addEventListener('mousedown', event => {
      if (change && !event.composedPath().some(one => one instanceof HTMLElement && one.matches('.cm-content, .cm-gutters'))) {
        event.preventDefault();
        editor.editor.focus();
        editor.dispatch({selection: {anchor: editor.state.doc.length}});
      }
    });
    put(this.#body, editor);
    if (change && focus) {
      editor.editor.focus();
    } else if (this.#query) {
      this.#findCode(0);
    }
  }

  #findCode(by: number): void {
    const editor = this.#editor;
    if (!editor) {
      return;
    }
    const need = this.#query.toLowerCase();
    const text = need ? editor.state.doc.toString().toLowerCase() : '';
    const hits: number[] = [];
    for (let at = need ? text.indexOf(need) : -1; at >= 0; at = text.indexOf(need, at + need.length)) {
      hits.push(at);
    }
    if (!hits.length) {
      this.#tellFound(need ? 'None' : '');
      return;
    }
    const now = hits.findIndex(at => at >= editor.state.selection.main.from);
    const next = ((now < 0 ? 0 : now) + by + hits.length) % hits.length;
    editor.dispatch({
      selection: {anchor: hits[next], head: hits[next] + need.length},
      effects: CodeMirror.EditorView.scrollIntoView(hits[next], {y: 'center'}),
    });
    this.#tellFound(`${count(next + 1)} of ${count(hits.length)}`);
  }

  #plain(text: string): void {
    if (!text) {
      put(this.#body, make('div', 'r-none', 'Empty'));
      return;
    }
    const wide = Math.max(20, Math.floor(((this.#body.clientWidth || 400) - 30) / 7.23));
    const lines: string[] = [];
    for (const line of text.split('\n')) {
      let at = 0;
      do {
        lines.push(line.slice(at, at + wide));
        at += wide;
      } while (at < line.length);
    }
    const rows = new Rows(20, (index, row) => {
      row.classList.add('r-line');
      row.toggleAttribute('data-chosen', this.#lines !== null && this.#lines.hits[this.#lines.hit] === index);
      put(row, ...mark(lines[index], this.#query));
    });
    rows.element.classList.add('r-plain');
    rows.element.addEventListener('dblclick', () => this.save && !this.#stored && text.length < 400 && this.edit());
    this.#lines = {rows, text: lines, hits: [], hit: -1};
    put(this.#body, rows.element);
    rows.fill(lines.length);
    if (this.#query) {
      this.#findLine(this.#query);
    }
  }

  #findLine(query: string): void {
    const lines = this.#lines;
    if (!lines) {
      return;
    }
    const need = query.toLowerCase();
    lines.hits = [];
    lines.hit = -1;
    if (need) {
      lines.text.forEach((line, index) => line.toLowerCase().includes(need) && lines.hits.push(index));
    }
    if (lines.hits.length) {
      this.#stepLine(1);
    } else {
      lines.rows.redraw();
      this.#tellFound(need ? 'None' : '');
    }
  }

  #stepLine(by: number): void {
    const lines = this.#lines;
    if (!lines?.hits.length) {
      return;
    }
    lines.hit = (lines.hit + by + lines.hits.length) % lines.hits.length;
    lines.rows.reveal(lines.hits[lines.hit], true);
    lines.rows.redraw();
    this.#tellFound(`${count(lines.hit + 1)} of ${count(lines.hits.length)}`);
  }

  #hex(data: Uint8Array): void {
    const many = (this.#body.clientWidth || 400) > 640 ? 16 : 8;
    const rows = new Rows(20, (index, row) => {
      const part = [...data.subarray(index * many, (index + 1) * many)];
      row.classList.add('r-line');
      put(row, make('span', 'r-size', (index * many).toString(16).padStart(6, '0')),
          make('span', 'r-hex', part.map(one => one.toString(16).padStart(2, '0')).join(' ').padEnd(many * 3 - 1)),
          make('span', 'r-string', part.map(one => one > 31 && one < 127 ? String.fromCharCode(one) : '.').join('')));
    });
    rows.element.classList.add('r-plain');
    put(this.#body, rows.element);
    rows.fill(Math.ceil(data.length / many));
  }

  async #apply(stay = false, anyway = false): Promise<void> {
    const editor = this.#editor;
    if (!editor || !this.#editing) {
      return;
    }
    const text = editor.state.doc.toString();
    if (!this.#opened.tree || this.#stored || this.#value.typed) {
      await this.#put(text, stay);
      return;
    }
    const json = Json.parse(text);
    if (json.flaw && !anyway) {
      const at = Math.min(json.flaw.at, text.length);
      const line = editor.state.doc.lineAt(at);
      put(this.#flaw, glyph('warning'),
          make('span', 'r-note', `Line ${line.number}, character ${at - line.from + 1}: ${json.flaw.message}.`),
          act('Save it as text', () => void this.#apply(stay, true), 'quiet'));
      editor.dispatch({selection: {anchor: at}, scrollIntoView: true});
      editor.editor.focus();
      return;
    }
    const tight = !/\n/.test(this.#opened.text.trim());
    await this.#put(json.flaw || !tight ? text : json.compact(), stay);
  }

  async #put(text: string, stay = false): Promise<void> {
    if (!this.save) {
      return;
    }
    const whole = this.#stored ? text : close(this.#opened, text);
    const note = this.#stored ? undefined : this.#opened.layers.find(layer => layer.note)?.note;
    const tree = this.#tree;
    const name = this.#id();
    const wrong = await this.save(whole);
    if (wrong) {
      this.say(wrong);
      return;
    }
    this.#drafts.delete(name);
    put(this.#flaw);
    if (this.#id() !== name) {
      return;
    }
    this.#value = {...this.#value, text: whole};
    if (!this.#stored) {
      this.#opened = this.#value.typed ? {layers: [], text: whole, tree: true} : open(whole);
    }
    if (stay && this.#editing) {
      return;
    }
    this.#editing = false;
    if (tree && this.#opened.tree) {
      this.#tree = tree;
      tree.set(Json.parse(this.#opened.text, this.#value.typed), true);
      this.#head();
    } else {
      this.#draw();
    }
    if (note) {
      put(this.#flaw, make('span', 'r-note', note));
    }
  }
}
