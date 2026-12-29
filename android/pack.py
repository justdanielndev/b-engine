#!/usr/bin/env python3
import collections
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile

SRC, OUT, TO = map(os.path.abspath, sys.argv[1:4])
MINE = 'b.engine'
OTHERS = re.compile(r'^(obj|\.\./\.\.)/third_party/'
                    r'(androidx|android_deps|kotlin\w*)/')
OTHER_PACKAGES = re.compile(r'^(androidx|com\.google|kotlin)')
DATE = (1980, 1, 1, 0, 0, 0)
EMPTY = ('<?xml version="1.0" encoding="utf-8"?>\n<manifest xmlns:android='
         '"http://schemas.android.com/apk/res/android" package="%s"/>\n')


def load(name):
    with open(os.path.join(OUT, 'gen/engine', name)) as f:
        return json.load(f)


def write(archive, name, data, plain=False):
    info = zipfile.ZipInfo(name, DATE)
    info.compress_type = zipfile.ZIP_STORED if plain else zipfile.ZIP_DEFLATED
    info.external_attr = 0o644 << 16
    archive.writestr(info, data)


def ids():
    found = collections.defaultdict(dict)
    path = os.path.join(OUT, 'gen/engine/holder__compile_resources_R.txt')
    with open(path) as f:
        for line in f:
            kind, group, name, _ = line.split(' ', 3)
            found[group][name] = kind
    return found


def forward(found, packages, root, folder):
    made = []
    base = os.path.join(folder, *root.split('.'), 'Resources.java')
    os.makedirs(os.path.dirname(base), exist_ok=True)
    text = [f'package {root};', '', 'public class Resources {']
    for group, names in sorted(found.items()):
        text.append(f'    public static class {group} {{')
        text += [f'        public static {k} {n} = {root}.R.{group}.{n};'
                 for n, k in sorted(names.items())]
        text.append('    }')
    text.append('}')
    with open(base, 'w') as f:
        f.write('\n'.join(text) + '\n')
    made.append(base)
    stub = os.path.join(folder, 'stub', *root.split('.'), 'R.java')
    os.makedirs(os.path.dirname(stub), exist_ok=True)
    with open(stub, 'w') as f:
        f.write(f'package {root};\npublic class R {{\n')
        for group, names in sorted(found.items()):
            f.write(f'public static class {group} {{\n')
            f.writelines(f'public static {k} {n};\n'
                         for n, k in sorted(names.items()))
            f.write('}\n')
        f.write('}\n')
    made.append(stub)
    for package in packages:
        if package == root:
            continue
        path = os.path.join(folder, *package.split('.'), 'R.java')
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w') as f:
            f.write(f'package {package};\npublic class R {{\n')
            f.writelines(f'public static class {g} extends '
                         f'{root}.Resources.{g} {{}}\n' for g in sorted(found))
            f.write('}\n')
        made.append(path)
    return made


def compiled(files, folder, root):
    classes = os.path.join(folder, 'classes')
    os.makedirs(classes)
    java = os.path.join(SRC, 'third_party/jdk/current/bin/javac')
    listing = os.path.join(folder, 'files')
    with open(listing, 'w') as f:
        f.write('\n'.join(files))
    subprocess.run([java, '--release', '17', '-nowarn', '-d', classes,
                    f'@{listing}'], check=True)
    for top, _, names in os.walk(classes):
        for name in names:
            path = os.path.join(top, name)
            inside = os.path.relpath(path, classes)
            if not re.match(re.escape(root.replace('.', '/')) +
                            r'/R(\$\w+)?\.class$', inside):
                with open(path, 'rb') as f:
                    yield inside, f.read()


def jar(paths, extra, skip):
    seen = {}
    for path in paths:
        with zipfile.ZipFile(os.path.join(OUT, path)) as z:
            for name in z.namelist():
                if (name.endswith('/') or name in seen or skip.search(name) or
                        name.startswith('META-INF/') and
                        not name.startswith('META-INF/services/')):
                    continue
                seen[name] = z.read(name)
    seen.update(extra)
    return seen


def folder_of(path):
    return os.path.normpath(os.path.join(OUT, path)).replace(SRC + '/', '')


def originals(path):
    base = re.sub(r'^obj/|\.resources\.zip$', '', path)
    listing = os.path.join(OUT, 'gen', base + '.res.sources')
    texts = os.path.join(OUT, 'obj', re.sub(r'\.compiled$', '', base) +
                         '.resources.zip')
    if base.endswith('.compiled') and os.path.exists(texts):
        with zipfile.ZipFile(texts) as z:
            for name in z.namelist():
                if not name.endswith('/'):
                    yield name, z.read(name)
        return
    with open(listing) as f:
        for name in f.read().split():
            with open(os.path.join(OUT, name), 'rb') as g:
                yield name, g.read()


def resources(zips):
    files = {}
    for index, path in enumerate(zips):
        for name, data in originals(path):
            folder, file = name.split('/')[-2:]
            if folder.startswith('values'):
                file = f'p{index:02d}_{file}'
            elif files.get(f'res/{folder}/{file}', data) != data:
                raise SystemExit(f'Two different {folder}/{file}')
            files[f'res/{folder}/{file}'] = data
    return files


def aar(path, manifest, classes, res, more=()):
    with tempfile.TemporaryFile() as t:
        with zipfile.ZipFile(t, 'w') as z:
            for name in sorted(classes):
                write(z, name, classes[name])
        t.seek(0)
        inner = t.read()
    with zipfile.ZipFile(path, 'w') as z:
        write(z, 'AndroidManifest.xml', manifest)
        write(z, 'classes.jar', inner)
        write(z, 'R.txt', '')
        for name in sorted(res):
            write(z, name, res[name])
        for name, data in more:
            write(z, name, data)
    print(os.path.basename(path), os.path.getsize(path) >> 20, 'MB,',
          len(classes), 'classes,', len(res), 'resources')


def rules():
    kept = []
    for name in ('third_party/jni_zero/proguard.flags',
                 'base/android/proguard/chromium_code.flags',
                 'base/android/proguard/shared_with_cronet.flags',
                 'content/public/android/proguard.flags'):
        path = os.path.join(SRC, name)
        if os.path.exists(path):
            with open(path) as f:
                kept.append(re.sub(r'(?m)^\s*#.*\n', '', f.read()))
    kept.append(f'-keep class {MINE}.** {{ *; }}\n')
    return '\n'.join(kept)


def main():
    app = load('holder.build_config.json')
    res = load('holder.res.build_config.json')
    params = load('holder.params.json')
    jars = [p for p in app['javac_full_classpath']
            if p not in app['sdk_jars']]
    foreign = [p for p in jars if OTHERS.match(p)]
    own = [params['unprocessed_jar_path']]
    own += [p for p in jars if p not in foreign and p not in own]
    packages = sorted(set(res['extra_package_names']))
    theirs = [p for p in packages if OTHER_PACKAGES.match(p)]
    zips = res['dependency_zips'] + res['dependency_zip_overlays']
    their_zips = [z for z in zips
                  if re.search(r'third_party/(androidx|android_deps)', z)]
    found = ids()
    numbers = re.compile(r'(^|/)R(\$\w+)?\.class$')
    os.makedirs(TO, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        extra = dict(compiled(forward(found, [p for p in packages
                                              if p not in theirs], MINE, t),
                              t, MINE))
    with open(os.path.join(SRC, 'engine/holder/AndroidManifest.xml')) as f:
        manifest = f.read()
    data = [('proguard.txt', rules())]
    library = os.path.join(OUT, 'libengine.so')
    with open(library, 'rb') as f:
        data.append(('jni/arm64-v8a/libengine.so', f.read()))
    for item in app['assets'] + app['uncompressed_assets']:
        path, name = (item.split(':') + [os.path.basename(item)])[:2]
        with open(os.path.join(OUT, path), 'rb') as f:
            data.append((f'assets/{name}', f.read()))
    aar(os.path.join(TO, 'engine.aar'), manifest,
        jar(own, extra, numbers),
        resources([z for z in zips if z not in their_zips]), data)
    root = MINE + '.support'
    with tempfile.TemporaryDirectory() as t:
        extra = dict(compiled(forward(found, theirs, root, t), t, root))
    aar(os.path.join(TO, 'support.aar'), EMPTY % root,
        jar(foreign, extra, numbers), resources(their_zips))
    with open(os.path.join(TO, 'libraries.txt'), 'w') as f:
        f.write('\n'.join(sorted({folder_of(p) for p in foreign})) + '\n')


if __name__ == '__main__':
    main()
