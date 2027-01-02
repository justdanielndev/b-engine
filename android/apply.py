#!/usr/bin/env python3
import json
import os
import re
import runpy
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENGINE = os.environ.get('ENGINE') or os.path.dirname(HERE)
MAC = re.compile(r'(_mac\b|_mac\.|_apple|_cocoa|/mac/|/apple/|/cocoa/'
                 r'|remote_cocoa|ns_view|\.mm$|seatbelt)')
SKIP = {'content/shell/BUILD.gn', 'chrome/BUILD.gn', '.gn'}
LEFT = {'chip.cc', 'chip.h', 'passkey.cc', 'passkey.h', 'phone.cc', 'phone.h',
        'pane_view.h', 'box.cc', 'helper.cc', 'exports.txt', 'BUILD.gn',
        'module.modulemap'}
NONE = ('keychain', 'remote_cocoa', 'accelerated_widget_mac')


def read(path):
    with open(path) as f:
        return f.read()


def put(path, text):
    if os.path.exists(path) and read(path) == text:
        return False
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(text)
    return True


def once(text, old, new, name):
    if text.count(old) != 1:
        raise SystemExit(f'{name}: {text.count(old)} times: {old[:90]}')
    return text.replace(old, new)


def changed():
    cuts = runpy.run_path(os.path.join(ENGINE, 'cuts.py'))
    edits = runpy.run_path(os.path.join(HERE, 'edits.py'))
    return {n for n in cuts['CUTS'] if not MAC.search(n) and
            n not in SKIP} | {n for n, _, _ in edits['PATCHES']}


def google(source, pristine):
    cuts = runpy.run_path(os.path.join(ENGINE, 'cuts.py'))
    edits = runpy.run_path(os.path.join(HERE, 'edits.py'))
    texts = {}
    for name, all_edits in cuts['CUTS'].items():
        if MAC.search(name) or name in SKIP:
            continue
        text = pristine(name)
        for edit in all_edits:
            done = cuts['cut'](text, edit)
            if done is None:
                raise SystemExit(f'{name}: {edit[0].strip()[:80]}')
            text = done
        texts[name] = text
    version = read(os.path.join(ENGINE, 'CHROMIUM_VERSION')).strip()
    for name, old, new in edits['PATCHES']:
        new = new.replace('@VERSION@', version)
        texts[name] = once(texts.get(name) or pristine(name), old, new, name)
    texts[cuts['SHARED']] = cuts['shared_files']()
    for name, text in texts.items():
        put(os.path.join(source, name), text)
    return list(texts), edits


def build_file(text):
    library = re.search(r'source_set\("library"\) \{\n  sources = \[\n(.*?)\n'
                        r'  \].*?  deps = \[\n(.*?)\n  \]', text, re.S)
    sources = [s for s in library[1].split('\n')
               if '.mm"' not in s and s.strip(' ",') not in LEFT]
    deps = [d for d in library[2].split('\n')
            if not any(n in d for n in NONE)]
    pak = re.search(r'repack\("pak"\) \{.*?\n\}\n', text, re.S)[0]
    pak = once(pak, '  sources = [\n', '  sources = [\n    "$root_gen_dir/components/strings/components_strings_en-US.pak",\n', 'pak')
    pak = once(pak, '  deps = [\n', '  deps = [\n    "//components/strings:components_strings",\n', 'pak')
    head = text[text.index('mojom("mojom")'):
                text.index('source_set("library")')]
    head = head.replace('    "//components/remote_cocoa/common:mojo",\n', '')
    made = read(os.path.join(HERE, 'BUILD.gn.in'))
    for mark, value in (('HEAD', head), ('SOURCES', '\n'.join(sources)),
                        ('DEPS', '\n'.join(deps)), ('PAK', pak)):
        made = made.replace(f'@{mark}@', value)
    return made


def ours(source, edits):
    texts = {}
    folder = os.path.join(ENGINE, 'src', 'engine')
    for name in sorted(os.listdir(folder)):
        if name in LEFT or name.endswith(('.mm', '.plist', '.tbd', '.orig')):
            continue
        texts[name] = read(os.path.join(folder, name))
    for name, changes in edits['CHANGES'].items():
        for change in changes:
            old, *end, new = change
            text = texts[name]
            if end:
                i = text.index(old)
                j = text.index(end[0], i) + len(end[0])
                texts[name] = text[:i] + new + text[j:]
            elif old not in text:
                raise SystemExit(f'{name}: {old[:90]}')
            else:
                texts[name] = text.replace(old, new)
    off = re.search(r'constexpr char kOff\[\] =\n(.*?);',
                    read(os.path.join(folder, 'main.mm')), re.S)
    listed = off[1]
    for name in ('WebOTP', 'HardwareMediaKeyHandling'):
        listed, times = re.subn(rf'\b{name}\b,?', '', listed)
        if times != 1:
            raise SystemExit(f'{name}: {times} times')
    texts['droid_off.inc'] = re.sub(r',(")(\s*)$', r'\1\2', listed) + '\n'
    texts['BUILD.gn'] = build_file(read(os.path.join(folder, 'BUILD.gn')))
    extra = os.path.join(HERE, 'src')
    for root, _, names in os.walk(extra):
        for name in names:
            path = os.path.join(root, name)
            texts[os.path.relpath(path, extra)] = read(path)
    target = os.path.join(source, 'engine')
    for root, _, names in os.walk(target):
        for name in names:
            path = os.path.join(root, name)
            if os.path.relpath(path, target) not in texts:
                os.remove(path)
    for name, text in texts.items():
        put(os.path.join(target, name), text)
    more = os.path.join(ENGINE, 'src')
    names = [f'engine/{name}' for name in texts]
    for root, _, files in os.walk(more):
        if os.path.relpath(root, more).split(os.sep)[0] == 'engine':
            continue
        for name in files:
            path = os.path.join(root, name)
            place = os.path.relpath(path, more)
            put(os.path.join(source, place), read(path))
            names.append(place)
    return names


def apply(source, pristine):
    names, edits = google(source, pristine)
    names += ours(source, edits)
    sys.path.insert(0, ENGINE)
    import shape
    shape.main(source)
    return names


def kept(source, store):
    def pristine(name):
        copy = os.path.join(store, name)
        if not os.path.exists(copy):
            os.makedirs(os.path.dirname(copy), exist_ok=True)
            shutil.copy2(os.path.join(source, name), copy)
        return read(copy)
    return pristine


if __name__ == '__main__':
    apply(sys.argv[1], kept(sys.argv[1], sys.argv[2]))
