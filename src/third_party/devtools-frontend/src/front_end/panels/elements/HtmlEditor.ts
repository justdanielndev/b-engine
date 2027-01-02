import * as CodeMirror from '../../third_party/codemirror.next/codemirror.next.js';
import * as TextEditor from '../../ui/components/text_editor/text_editor.js';

const STEP = '  ';
const LONG = 90;
const NO_CLOSE = new Set([
  'area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta', 'param', 'source', 'track', 'wbr',
]);
const AS_IT_IS = new Set(['pre', 'script', 'style', 'textarea', 'title', 'xmp', 'plaintext', 'noscript']);
const BLOCKS = new Set([
  'address', 'article', 'aside', 'blockquote', 'body', 'dd', 'details', 'dialog', 'div', 'dl', 'dt', 'fieldset',
  'figcaption', 'figure', 'footer', 'form', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'head', 'header', 'hr', 'html', 'li',
  'link', 'main', 'menu', 'meta', 'nav', 'ol', 'optgroup', 'option', 'p', 'pre', 'script', 'section', 'select',
  'source', 'style', 'summary', 'svg', 'table', 'tbody', 'td', 'template', 'tfoot', 'th', 'thead', 'title', 'tr', 'ul',
]);
const MAY_STAY_OPEN = new Set([
  'li', 'dt', 'dd', 'p', 'rt', 'rp', 'optgroup', 'option', 'thead', 'tbody', 'tfoot', 'tr', 'td', 'th', 'colgroup',
  'caption', 'html', 'head', 'body',
]);
const TAGS = /<!--[\s\S]*?-->|<(\/?)([a-zA-Z][^\s\/>]*)(?:"[^"]*"|'[^']*'|[^'">])*>/g;

interface Piece {
  name: string;
  from: number;
  to: number;
  inside: number;
  end: number;
  children: Piece[];
}

interface Gap {
  at: number;
  text: string;
}

function read(html: string): Piece {
  const whole: Piece = {name: '', from: 0, to: html.length, inside: 0, end: html.length, children: []};
  const open = [whole];
  TAGS.lastIndex = 0;
  for (let found = TAGS.exec(html); found; found = TAGS.exec(html)) {
    const name = found[2]?.toLowerCase() ?? '';
    const from = found.index;
    const to = TAGS.lastIndex;
    if (found[1]) {
      const at = open.findLastIndex(piece => piece.name === name);
      if (at > 0) {
        for (const piece of open.splice(at)) {
          piece.end = from;
          piece.to = piece.name === name ? to : from;
        }
      }
      continue;
    }
    const piece: Piece = {name, from, to, inside: to, end: to, children: []};
    open.at(-1)?.children.push(piece);
    if (!name || NO_CLOSE.has(name) || found[0].endsWith('/>')) {
      continue;
    }
    if (AS_IT_IS.has(name)) {
      const close = new RegExp(`</${name}[^>]*>`, 'gi');
      close.lastIndex = to;
      const end = close.exec(html);
      piece.end = end ? end.index : html.length;
      piece.to = end ? close.lastIndex : html.length;
      TAGS.lastIndex = piece.to;
      continue;
    }
    open.push(piece);
  }
  for (const piece of open.slice(1)) {
    piece.end = piece.to = html.length;
  }
  return whole;
}

function gaps(html: string, whole: Piece): Gap[] {
  const found: Gap[] = [];
  const free = (at: number): boolean => {
    let before = at;
    while (before > 0 && /\s/.test(html[before - 1])) {
      --before;
    }
    let after = at;
    while (after < html.length && /\s/.test(html[after])) {
      ++after;
    }
    return !html.slice(before, after).includes('\n') && (before === 0 || html[before - 1] === '>') &&
        (after === html.length || html[after] === '<');
  };
  const walk = (piece: Piece, depth: number): void => {
    const spread = piece === whole ? piece.children.length > 1 :
                                     piece.children.some(child => BLOCKS.has(child.name)) ||
            piece.children.length > 1 && piece.to - piece.from > LONG;
    const lead = '\n' + STEP.repeat(depth);
    let broken = false;
    for (const child of piece.children) {
      if (spread && (piece !== whole || child !== piece.children[0]) && free(child.from)) {
        found.push({at: child.from, text: lead});
        broken = true;
      }
      walk(child, depth + 1);
    }
    if (broken && piece !== whole && free(piece.end)) {
      found.push({at: piece.end, text: '\n' + STEP.repeat(depth - 1)});
    }
  };
  walk(whole, 0);
  if (!found.length) {
    const last = /\n([ \t]+)<\/[^>]*>\s*$/.exec(html);
    if (last && html.startsWith('<')) {
      found.push({at: 0, text: last[1]});
    }
  }
  return found;
}

export function startTagEnd(html: string): number {
  TAGS.lastIndex = 0;
  const found = TAGS.exec(html);
  return found && found.index === 0 && found[2] ? TAGS.lastIndex : -1;
}

export function innerRange(html: string): [number, number]|null {
  const from = startTagEnd(html);
  const to = html.lastIndexOf('</');
  return from > 0 && to >= from ? [from, to] : null;
}

interface Shown {
  text: string;
  html: string;
  packed: boolean;
}

const added = CodeMirror.Decoration.mark({});
const again = CodeMirror.StateEffect.define<{ranges: CodeMirror.DecorationSet, shown: Shown}>();
const say = CodeMirror.StateEffect.define<Message|null>();

const addedField = CodeMirror.StateField.define<{ranges: CodeMirror.DecorationSet, shown: Shown}>({
  create: () => ({ranges: CodeMirror.Decoration.none, shown: {text: '', html: '', packed: false}}),
  update(value, transaction) {
    for (const effect of transaction.effects) {
      if (effect.is(again)) {
        return effect.value;
      }
    }
    return transaction.docChanged ? {ranges: value.ranges.map(transaction.changes), shown: value.shown} : value;
  },
});

export interface Message {
  text: string;
  choices: Array<{name: string, run: () => void}>;
}

const messageField = CodeMirror.StateField.define<Message|null>({
  create: () => null,
  update(value, transaction) {
    for (const effect of transaction.effects) {
      if (effect.is(say)) {
        return effect.value;
      }
    }
    return value;
  },
});

export function neat(html: string): {text: string, ranges: CodeMirror.DecorationSet, shown: Shown} {
  const places = gaps(html, read(html));
  const builder = new CodeMirror.RangeSetBuilder<CodeMirror.Decoration>();
  const parts: string[] = [];
  let at = 0;
  let length = 0;
  for (const {at: place, text} of places) {
    parts.push(html.slice(at, place), text);
    length += place - at;
    builder.add(length, length + text.length, added);
    length += text.length;
    at = place;
  }
  parts.push(html.slice(at));
  const text = parts.join('');
  return {text, ranges: builder.finish(), shown: {text, html, packed: places.some(place => place.text.startsWith('\n'))}};
}

export function htmlOf(state: CodeMirror.EditorState): string {
  const {ranges, shown} = state.field(addedField);
  const text = state.doc.toString();
  if (text === shown.text) {
    return shown.html;
  }
  const parts: string[] = [];
  let at = 0;
  ranges.between(0, text.length, (from, to) => {
    parts.push(text.slice(at, from), text.slice(from, to).trim());
    at = to;
  });
  parts.push(text.slice(at));
  const html = parts.join('');
  if (!shown.packed) {
    return html;
  }
  const kept: Array<[number, number]> = [];
  const keep = (piece: Piece): void => {
    if (AS_IT_IS.has(piece.name) || (!piece.name && piece.from !== piece.to && piece.children.length === 0)) {
      kept.push([piece.from, piece.to]);
    }
    piece.children.forEach(keep);
  };
  read(html).children.forEach(keep);
  let next = 0;
  return html.replace(/(>)[ \t]*\n\s*(?=<)/g, (whole, bracket: string, place: number) => {
    while (next < kept.length && kept[next][1] <= place) {
      ++next;
    }
    return next < kept.length && kept[next][0] < place ? whole : bracket;
  });
}

function renamePairs(transaction: CodeMirror.Transaction): CodeMirror.TransactionSpec|
    readonly CodeMirror.TransactionSpec[] {
  if (!transaction.docChanged || !(transaction.isUserEvent('input') || transaction.isUserEvent('delete')) ||
      transaction.isUserEvent('input.complete')) {
    return transaction;
  }
  let only: {from: number, to: number, text: string}|null = null;
  let count = 0;
  transaction.changes.iterChanges((from, to, _from, _to, inserted) => {
    ++count;
    only = {from, to, text: inserted.toString()};
  });
  const change = only as {from: number, to: number, text: string}|null;
  if (count !== 1 || !change || /[^\w:.-]/.test(change.text)) {
    return transaction;
  }
  const state = transaction.startState;
  const tree = CodeMirror.syntaxTree(state);
  const name = [tree.resolveInner(change.from, -1), tree.resolveInner(change.from, 1)].find(
      node => node.name === 'TagName' && node.from <= change.from && change.to <= node.to);
  const tag = name?.parent;
  const element = tag?.parent;
  if (!name || !tag || !element || !['OpenTag', 'CloseTag'].includes(tag.name)) {
    return transaction;
  }
  const other = (tag.name === 'OpenTag' ? element.lastChild : element.firstChild);
  if (!other || other.name !== (tag.name === 'OpenTag' ? 'CloseTag' : 'OpenTag')) {
    return transaction;
  }
  const twin = other.getChild('TagName');
  if (!twin || state.sliceDoc(twin.from, twin.to) !== state.sliceDoc(name.from, name.to)) {
    return transaction;
  }
  return [
    transaction,
    {
      changes: {
        from: twin.from + change.from - name.from,
        to: twin.from + change.to - name.from,
        insert: change.text,
      },
    },
  ];
}

class Wrong {
  marks: CodeMirror.DecorationSet = CodeMirror.Decoration.none;
  #timer?: ReturnType<typeof setTimeout>;

  constructor(readonly view: CodeMirror.EditorView) {
    this.#soon();
  }

  update(update: CodeMirror.ViewUpdate): void {
    if (update.docChanged) {
      this.marks = this.marks.map(update.changes);
      this.#soon();
    }
  }

  destroy(): void {
    clearTimeout(this.#timer);
  }

  #soon(): void {
    clearTimeout(this.#timer);
    this.#timer = setTimeout(() => {
      this.marks = this.#look();
      this.view.dispatch({});
    }, 400);
  }

  #look(): CodeMirror.DecorationSet {
    const {state} = this.view;
    const tree = CodeMirror.ensureSyntaxTree(state, state.doc.length, 40);
    if (!tree) {
      return CodeMirror.Decoration.none;
    }
    const found: Array<[number, number, string]> = [];
    tree.iterate({
      enter: node => {
        if (node.name === 'MismatchedCloseTag') {
          found.push([node.from, node.to, 'Nothing is open that this would close']);
        } else if (node.name === 'IncompleteCloseTag' || node.name === 'IncompleteTag') {
          found.push([node.from, node.to, 'This tag is not complete']);
        } else if (node.name === 'Element') {
          const first = node.node.firstChild;
          const name = first?.name === 'OpenTag' ? first.getChild('TagName') : null;
          const tag = name ? state.sliceDoc(name.from, name.to).toLowerCase() : '';
          if (first && name && node.node.lastChild?.name !== 'CloseTag' && !MAY_STAY_OPEN.has(tag)) {
            found.push([first.from, first.to, `${tag} is never closed`]);
          }
        }
      },
    });
    return CodeMirror.Decoration.set(
        found.filter(([from, to]) => to > from)
            .map(([from, to, title]) =>
                     CodeMirror.Decoration.mark({class: 'own-wrong', attributes: {title}}).range(from, to)),
        true);
  }
}

export interface Acts {
  save: (close: boolean) => void;
  drop: () => void;
  onFocusOut: (event: FocusEvent) => void;
  onContextMenu: (event: MouseEvent, view: CodeMirror.EditorView) => boolean;
}

function bar(view: CodeMirror.EditorView, acts: Acts): CodeMirror.Panel {
  const dom = document.createElement('div');
  dom.className = 'own-editor-bar';
  const words = dom.appendChild(document.createElement('span'));
  const choices = dom.appendChild(document.createElement('span'));
  choices.className = 'own-editor-choices';
  let shown: Message|null|undefined;
  const button = (name: string, run: () => void): HTMLButtonElement => {
    const made = document.createElement('button');
    made.textContent = name;
    made.addEventListener('mousedown', event => event.preventDefault());
    made.addEventListener('click', run);
    return made;
  };
  const draw = (): void => {
    const message = view.state.field(messageField);
    if (message === shown) {
      return;
    }
    shown = message;
    words.textContent = message?.text ?? '';
    dom.classList.toggle('own-editor-says', Boolean(message));
    choices.replaceChildren(
        ...(message ? message.choices.map(({name, run}) => button(name, run)) :
                      [button('Cancel', acts.drop), button('Save', () => acts.save(true))]));
  };
  draw();
  return {dom, update: draw};
}

export function tell(view: CodeMirror.EditorView, message: Message|null): void {
  view.dispatch({effects: say.of(message)});
}

export function show(view: CodeMirror.EditorView, html: string): void {
  const {text, ranges, shown} = neat(html);
  view.dispatch({
    changes: {from: 0, to: view.state.doc.length, insert: text},
    effects: [again.of({ranges, shown}), say.of(null)],
  });
}

export function htmlEditor(html: string, acts: Acts): CodeMirror.EditorState {
  const {text, ranges, shown} = neat(html);
  return CodeMirror.EditorState.create({
    doc: text,
    extensions: [
      CodeMirror.Prec.high(CodeMirror.keymap.of([
        {key: 'Mod-s', preventDefault: true, stopPropagation: true, run: () => (acts.save(false), true)},
        {key: 'Mod-Enter', run: () => (acts.save(true), true)},
      ])),
      TextEditor.Config.baseConfiguration(text),
      TextEditor.Config.closeBrackets.instance(),
      TextEditor.Config.autocompletion.instance(),
      CodeMirror.keymap.of([{key: 'Escape', run: () => (acts.drop(), true)}, ...CodeMirror.foldKeymap]),
      CodeMirror.html.html({autoCloseTags: false, selfClosingTags: true}),
      CodeMirror.codeFolding(),
      CodeMirror.foldGutter({openText: '\u2304', closedText: '\u203a'}),
      TextEditor.Config.domWordWrap.instance(),
      addedField.init(() => ({ranges, shown})),
      messageField,
      CodeMirror.EditorState.transactionFilter.of(renamePairs),
      CodeMirror.ViewPlugin.fromClass(Wrong, {decorations: plugin => plugin.marks}),
      CodeMirror.showPanel.of(view => bar(view, acts)),
      CodeMirror.EditorView.theme({
        '&.cm-editor': {maxHeight: 'min(70vh, 720px)', backgroundColor: 'transparent'},
        '.cm-gutters': {backgroundColor: 'transparent !important'},
        '.cm-panels': {backgroundColor: 'transparent !important'},
        '.cm-panels-bottom': {borderTop: 'none !important'},
        '.cm-scroller': {overflowY: 'auto'},
        '.own-wrong': {textDecoration: 'underline wavy var(--sys-color-error)', textUnderlineOffset: '3px'},
      }),
      CodeMirror.EditorView.domEventHandlers({
        focusout: acts.onFocusOut,
        contextmenu: acts.onContextMenu,
      }),
    ],
  });
}
