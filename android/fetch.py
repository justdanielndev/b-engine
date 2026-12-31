#!/usr/bin/env python3
import collections
import concurrent.futures
import gzip
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(HERE), HERE]
import apply
import fetch as mac

SRC = mac.SRC
mac.HOST.update(checkout_android=True, checkout_linux=True,
                checkout_mac=False, checkout_arm64=True, checkout_x64=True,
                host_os='linux', host_cpu='x64')

NEWER = {'160.0.8195.88': {
    'third_party/angle': '16726d10624a49687bca823e2b353ab3e344af45',
    'third_party/dawn': '5c58a85e0f1582f85c6ef2d6ee34c809cab4d577',
}}


def version_of(package):
    if 'version' in package:
        return package['version']
    return mac.git(SRC, 'show', 'HEAD:' +
                   package['version_file']).decode().strip()


def packages(items):
    lines = []
    for path, item in items:
        lines.append(f'@Subdir {path}')
        for package in item['packages']:
            name = package['package']
            for mark, value in (('platform', 'linux-amd64'), ('os', 'linux'),
                                ('arch', 'amd64')):
                name = name.replace('${{%s}}' % mark, value)
                name = name.replace('${%s}' % mark, value)
            lines.append(f'{name} {version_of(package)}')
    listing = os.path.join(mac.WORK, 'packages.txt')
    with open(listing, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    subprocess.run([os.path.join(mac.DEPOT, 'cipd'), 'ensure', '-log-level',
                    'error', '-root', SRC, '-ensure-file', listing],
                   check=True)


def main():
    top = os.path.dirname(HERE)
    with open(os.path.join(top, 'CHROMIUM_VERSION')) as f:
        version = f.read().strip()
    with gzip.open(os.path.join(HERE, 'files.txt.gz'), 'rt') as f:
        wanted = set(f.read().splitlines()) | apply.changed()
    with open(os.path.join(HERE, 'tools.txt')) as f:
        tools = set(f.read().split())
    os.makedirs(mac.WORK, exist_ok=True)
    if not os.path.isdir(mac.DEPOT):
        subprocess.run(['git', 'clone', '-q', '--depth', '1', mac.GOOGLE +
                        'chromium/tools/depot_tools.git', mac.DEPOT],
                       check=True)
    os.environ.update(DEPOT_TOOLS_UPDATE='0', DEPOT_TOOLS_METRICS='0')
    shutil.rmtree(os.path.join(SRC, '.git'), ignore_errors=True)
    mac.open_repo(SRC, mac.GOOGLE + 'chromium/src.git', f'refs/tags/{version}',
                  only_names=False)
    found, deps = mac.read_deps(
        mac.git(SRC, 'show', 'HEAD:DEPS').decode(), 'DEPS')
    items = {p.removeprefix('src/'): i for p, i in found.items()
             if p.startswith('src/')}
    repos = {p: i['url'] for p, i in items.items() if 'url' in i}
    for path, revision in NEWER.get(version, {}).items():
        repos[path] = repos[path].rsplit('@', 1)[0] + '@' + revision
    for path in (p.removeprefix('src/') for p in deps.get('recursedeps', [])):
        if path not in repos or not any(w.startswith(path + '/')
                                        for w in wanted):
            continue
        url, revision = repos[path].rsplit('@', 1)
        mac.open_repo(os.path.join(SRC, path), url, revision)
        inner, _ = mac.read_deps(mac.git(
            os.path.join(SRC, path), 'show', 'HEAD:DEPS').decode(), path)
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

    def take(owner):
        if not owner:
            return mac.take_files(SRC, share[owner], here=True)
        path = os.path.join(SRC, owner)
        mac.open_repo(path, *repos[owner].rsplit('@', 1))
        return {f'{owner}/{n}': b
                for n, b in mac.take_files(path, share[owner]).items()}

    got = {}
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for part in pool.map(take, sorted(share)):
            got.update(part)
        chosen = {p: i for p, i in items.items() if p in tools}
        objects = [(p, i) for p, i in chosen.items() if 'objects' in i]
        for path, _ in objects:
            shutil.rmtree(os.path.join(SRC, path), ignore_errors=True)
        list(pool.map(lambda x: mac.take_objects(os.path.join(SRC, x[0]),
                                                 x[1]), objects))
    for path, _ in objects:
        for entry in os.scandir(os.path.join(SRC, path)):
            if entry.is_file():
                with open(entry.path, 'rb') as f:
                    if f.read(4) == b'\x7fELF':
                        os.chmod(entry.path, 0o755)
    packages([(p, i) for p, i in chosen.items() if 'packages' in i])
    if lost := (wanted - got.keys()) | (tools - chosen.keys()):
        raise SystemExit('\n'.join(sorted(lost)[:200]))

    mac.write('build/config/gclient_args.gni', mac.gn_choices(deps))
    for args in mac.STAMPS:
        subprocess.run([sys.executable, 'build/util/lastchange.py', *args],
                       cwd=SRC, check=True)
    mac.take_builtins(repos['v8'].rsplit('@', 1)[1])
    apply.apply(SRC, lambda name: apply.read(os.path.join(SRC, name)))
    for root, folders, _ in os.walk(SRC):
        if '.git' in folders:
            folders.remove('.git')
            shutil.rmtree(os.path.join(root, '.git'))


if __name__ == '__main__':
    main()
