#!/usr/bin/env python3
import collections
import concurrent.futures
import gzip
import hashlib
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tarfile
import time
import urllib.request

import cuts

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'work')
SRC = os.path.join(WORK, 'src')
DEPOT = os.path.join(WORK, 'depot_tools')
STATE = os.path.join(SRC, 'out', 'fetched.json')
MARKS = os.path.join(SRC, 'fetched.json')
GOOGLE = 'https://chromium.googlesource.com/'
OLD = 1577836800

HOST = {f'checkout_{x}': False for x in (
    'android', 'arm', 'chromeos', 'fuchsia', 'ios', 'linux', 'mips', 'mips64',
    'ppc', 'riscv64', 's390', 'win', 'x64', 'x86')}
HOST.update(checkout_mac=True, checkout_arm64=True, host_os='mac',
            host_cpu='arm64')
CHOICES = dict(checkout_configuration='small', checkout_openxr=False,
               checkout_js_coverage_modules=False, checkout_pgo_profiles=False)
STAMPS = [
    ['-o', 'build/util/LASTCHANGE'],
    ['-m', 'GPU_LISTS_VERSION', '--revision-id-only', '--header',
     'gpu/config/gpu_lists_version.h'],
    ['-m', 'SKIA_COMMIT_HASH', '-s', 'third_party/skia', '--header',
     'skia/ext/skia_commit_hash.h'],
    ['-m', 'DAWN_COMMIT_HASH', '-s', 'third_party/dawn', '--revision',
     'gpu/webgpu/DAWN_VERSION', '--header', 'gpu/webgpu/dawn_commit_hash.h'],
]
GENERATED = [
    'build/config/gclient_args.gni', 'build/util/LASTCHANGE',
    'build/util/LASTCHANGE.committime', 'gpu/config/gpu_lists_version.h',
    'gpu/webgpu/DAWN_VERSION', 'gpu/webgpu/dawn_commit_hash.h',
    'skia/ext/skia_commit_hash.h', 'tools/clang/dsymutil/bin/dsymutil',
]


def git(path, *args, data=None):
    return subprocess.run(['git', '-C', path, *args], input=data, check=True,
                          stdout=subprocess.PIPE).stdout


def ask(path, *args, data=None):
    for wait in (5, 15, 30, 60, 120, 240, 0):
        try:
            return git(path, *args, data=data)
        except subprocess.CalledProcessError:
            if not wait:
                raise
            time.sleep(wait + random.random() * wait)


def open_repo(path, url, revision, only_names=True):
    os.makedirs(path, exist_ok=True)
    if not os.path.isdir(os.path.join(path, '.git')):
        git(path, 'init', '-q')
        git(path, 'remote', 'add', 'origin', url)
    ask(path, 'fetch', '-q', '--depth', '1', '--no-tags',
        *(['--filter=blob:none'] if only_names else []), 'origin', revision)
    git(path, 'update-ref', '--no-deref', 'HEAD', 'FETCH_HEAD')


def take_files(path, wanted, here=False):
    entries = []
    for entry in git(path, 'ls-tree', '-r', '-z', 'HEAD').split(b'\0'):
        if not entry:
            continue
        info, name = entry.split(b'\t', 1)
        mode, kind, blob = info.split(b' ')
        if kind == b'blob' and name.decode() in wanted:
            entries.append((mode, blob, name))
    if entries and not here:
        blobs = b'\n'.join(sorted({e[1] for e in entries})) + b'\n'
        ask(path, '-c', 'fetch.negotiationAlgorithm=noop', 'fetch', '-q',
            'origin', '--no-tags', '--no-write-fetch-head',
            '--recurse-submodules=no', '--filter=blob:none', '--stdin',
            data=blobs)
    git(path, 'read-tree', '--empty')
    git(path, 'update-index', '-z', '--index-info',
        data=b''.join(b'%s %s\t%s\0' % e for e in entries))
    git(path, 'checkout-index', '-a', '-f', '-q')
    return {e[2].decode(): e[1].decode() for e in entries}


def plain(value):
    return getattr(value, 'value', value)


def read_deps(text, name):
    sys.path.insert(0, DEPOT)
    import gclient_eval
    deps = gclient_eval.Parse(text, name, vars_override=CHOICES,
                              builtin_vars=HOST)
    names = {k: plain(v) for k, v in {**deps.get('vars', {}), **HOST,
                                      **CHOICES}.items()}

    def on(item):
        rule = item.get('condition')
        return not rule or gclient_eval.EvaluateCondition(rule, names)

    found = {}
    for path, item in deps.get('deps', {}).items():
        item = {'url': item} if isinstance(item, str) else item
        if on(item):
            if 'objects' in item:
                item = {**item, 'objects': [o for o in item['objects']
                                            if on(o)]}
            found[path] = item
    return found, deps


def download(url, path, checksum=None, kind=hashlib.sha256):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for wait in (5, 15, 45, 0):
        digest = kind()
        try:
            with urllib.request.urlopen(url, timeout=60) as r:
                with open(path, 'wb') as f:
                    while chunk := r.read(1 << 20):
                        digest.update(chunk)
                        f.write(chunk)
            break
        except OSError:
            if not wait:
                raise
            time.sleep(wait)
    if checksum and digest.hexdigest() != checksum:
        raise SystemExit(f'Wrong checksum: {url}')


def take_objects(path, item):
    for thing in item['objects']:
        name = thing.get('output_file') or os.path.basename(
            thing['object_name'])
        target = os.path.join(path, name)
        download(f"https://storage.googleapis.com/{item['bucket']}/"
                 f"{thing['object_name']}", target, thing['sha256sum'])
        if tarfile.is_tarfile(target):
            with tarfile.open(target) as t:
                t.extractall(path, filter='tar')
            os.remove(target)


def take_packages(items):
    lines = []
    for path, item in items:
        lines.append(f'@Subdir {path}')
        for package in item['packages']:
            name = package['package'].replace('${platform}', 'mac-arm64')
            name = name.replace('${{platform}}', 'mac-arm64')
            name = name.replace('${arch}', 'arm64').replace('${{arch}}',
                                                            'arm64')
            lines.append(f"{name} {package['version']}")
    listing = os.path.join(WORK, 'packages.txt')
    with open(listing, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    subprocess.run([os.path.join(DEPOT, 'cipd'), 'ensure', '-log-level',
                    'error', '-root', SRC, '-ensure-file', listing],
                   check=True)


def settle(path, when):
    os.utime(path, (when, when), follow_symlinks=False)
    for root, folders, files in os.walk(path):
        for name in files:
            os.utime(os.path.join(root, name), (when, when),
                     follow_symlinks=False)


def drop_history(path):
    head = git(path, 'cat-file', 'commit', 'HEAD')
    packs = os.path.join(path, '.git', 'objects')
    shutil.rmtree(packs)
    os.makedirs(os.path.join(packs, 'pack'))
    git(path, 'hash-object', '-t', 'commit', '-w', '--stdin', data=head)
    os.remove(os.path.join(path, '.git', 'index'))


def gn_choices(deps):
    lines = []
    for name in deps['gclient_gn_args']:
        value = {**deps['vars'], **HOST, **CHOICES}[name]
        lines.append(f'{name} = {json.dumps(plain(value))}')
    return '\n'.join(lines) + '\n'


def take_dsymutil():
    folder = os.path.join(SRC, 'tools/clang/dsymutil/bin')
    name = open(os.path.join(folder, 'dsymutil.arm64.sha1')).read().strip()
    target = os.path.join(folder, 'dsymutil')
    download(f'https://storage.googleapis.com/chromium-browser-clang/{name}',
             target, name, hashlib.sha1)
    os.chmod(target, 0o755)


def take_profile():
    folder = os.path.join(SRC, 'chrome/build')
    with open(os.path.join(folder, 'mac-arm.pgo.txt')) as f:
        name = f.read().strip()
    download('https://storage.googleapis.com/chromium-optimization-profiles/'
             f'pgo_profiles/{name}',
             os.path.join(folder, 'pgo_profiles', name), name.split('-')[5],
             hashlib.sha1)
    return f'chrome/build/pgo_profiles/{name}'


def take_builtins(revision):
    with open(os.path.join(SRC, 'v8/include/v8-version.h')) as f:
        version = '.'.join(re.findall(
            r'^#define V8_(?:M\w+_VERSION|BUILD_NUMBER|PATCH_LEVEL) (\d+)',
            f.read(), re.M))
    folder = 'v8/tools/builtins-pgo/profiles'
    for name in ('meta.json', 'x64.profile'):
        download('https://storage.googleapis.com/chromium-v8-builtins-pgo/'
                 f'by-version/{version}/{name}',
                 os.path.join(SRC, folder, name))
    with open(os.path.join(SRC, folder, 'meta.json')) as f:
        if json.load(f)['revision'] != revision:
            raise SystemExit(f'Wrong V8 profile: {version}')
    return f'{folder}/x64.profile'


def write(path, text):
    path = os.path.join(SRC, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(text)


def save(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + '.new', 'w') as f:
        json.dump(data, f)
    os.replace(path + '.new', path)


def compare(marks):
    try:
        before = json.load(open(STATE))
    except (FileNotFoundError, ValueError):
        before = {}
    start = int(time.time())
    now = {}
    for name, mark in marks.items():
        old = before.get(name)
        old, when = old if isinstance(old, list) else (old, OLD)
        if before and old != mark:
            when = start
        settle(os.path.join(SRC, name), when)
        now[name] = [mark, when]
    save(STATE, now)


def main():
    version = open(os.path.join(HERE, 'CHROMIUM_VERSION')).read().strip()
    wanted = set(gzip.open(os.path.join(HERE, 'files.txt.gz'), 'rt').read()
                 .splitlines())
    tools = set(open(os.path.join(HERE, 'tools.txt')).read().split())
    os.makedirs(WORK, exist_ok=True)
    if not os.path.isdir(DEPOT):
        subprocess.run(['git', 'clone', '-q', '--depth', '1',
                        GOOGLE + 'chromium/tools/depot_tools.git', DEPOT],
                       check=True)
    os.environ.update(DEPOT_TOOLS_UPDATE='0', DEPOT_TOOLS_METRICS='0')

    shutil.rmtree(os.path.join(SRC, '.git'), ignore_errors=True)
    open_repo(SRC, GOOGLE + 'chromium/src.git', f'refs/tags/{version}',
              only_names=False)
    found, deps = read_deps(git(SRC, 'show', 'HEAD:DEPS').decode(), 'DEPS')
    items = {p.removeprefix('src/'): i for p, i in found.items()
             if p.startswith('src/')}
    nested = [p.removeprefix('src/') for p in deps.get('recursedeps', [])]
    repos = {p: i['url'] for p, i in items.items() if 'url' in i}
    for path in nested:
        if path not in repos or not any(w.startswith(path + '/')
                                        for w in wanted):
            continue
        url, revision = repos[path].rsplit('@', 1)
        open_repo(os.path.join(SRC, path), url, revision)
        inner, _ = read_deps(
            git(os.path.join(SRC, path), 'show', 'HEAD:DEPS').decode(), path)
        for name, item in inner.items():
            items.setdefault(f'{path}/{name}', item)
            if 'url' in item:
                repos.setdefault(f'{path}/{name}', item['url'])

    share = collections.defaultdict(set)
    for name in wanted:
        parts = name.split('/')
        owner = next(('/'.join(parts[:n]) for n in range(len(parts) - 1, 0, -1)
                      if '/'.join(parts[:n]) in repos), '')
        share[owner].add(name[len(owner) + 1:] if owner else name)

    def take_repo(owner):
        if not owner:
            return take_files(SRC, share[owner], here=True)
        path = os.path.join(SRC, owner)
        open_repo(path, *repos[owner].rsplit('@', 1))
        return {f'{owner}/{n}': b
                for n, b in take_files(path, share[owner]).items()}

    now = {}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for part in pool.map(take_repo, sorted(share)):
            now.update(part)
        chosen = {p: i for p, i in items.items() if p in tools}
        objects = [(p, i) for p, i in chosen.items() if 'objects' in i]
        for path, item in objects:
            shutil.rmtree(os.path.join(SRC, path), ignore_errors=True)
        list(pool.map(lambda x: take_objects(os.path.join(SRC, x[0]), x[1]),
                      objects))
    take_packages([(p, i) for p, i in chosen.items() if 'packages' in i])

    write('build/config/gclient_args.gni', gn_choices(deps))
    for args in STAMPS:
        subprocess.run([sys.executable, 'build/util/lastchange.py', *args],
                       cwd=SRC, check=True)
    take_dsymutil()
    profiles = [take_profile(), take_builtins(repos['v8'].rsplit('@', 1)[1])]
    drop_history(SRC)

    for path, item in chosen.items():
        now[path] = json.dumps(item.get('packages') or item.get('objects'),
                               sort_keys=True, default=dict)
    for name in [*GENERATED, *profiles, *cuts.apply(SRC)]:
        with open(os.path.join(SRC, name), 'rb') as f:
            now[name] = hashlib.sha256(f.read()).hexdigest()
    save(MARKS, now)
    compare(now)
    if lost := (wanted - now.keys()) | (tools - chosen.keys()):
        raise SystemExit('\n'.join(sorted(lost)))


if __name__ == '__main__':
    if sys.argv[2:] == ['again']:
        compare(json.load(open(MARKS)))
    else:
        main()
