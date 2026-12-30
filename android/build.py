#!/usr/bin/env python3
import json
import os
import struct
import subprocess
import sys
import tarfile
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.abspath(sys.argv[1]), 'src')
OUT = os.path.join(SRC, 'out', 'engine')
NINJA = os.path.join(SRC, 'third_party/ninja/ninja')
GOALS = ['libengine.so', 'apks/Holder.apk']
LATER = 12 * 3600


def ninja(*args, **more):
    env = {**os.environ, 'NINJA_STATUS': '[%f/%t] ', 'PATH': ':'.join([
        os.path.join(SRC, 'third_party/jdk/current/bin'),
        os.path.join(os.path.dirname(SRC), 'depot_tools'),
        os.environ['PATH']])}
    return subprocess.run([NINJA, '-C', OUT, *args], env=env, **more)


def prepare():
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(HERE, 'args.gn')) as f:
        args = f.read()
    with open(os.path.join(OUT, 'args.gn'), 'w') as f:
        f.write(args)
    subprocess.run([os.path.join(SRC, 'buildtools/linux64/gn'), 'gen', '-q',
                    OUT, '--root-target=//engine'], cwd=SRC, check=True)


def objects():
    text = ninja('-t', 'inputs', *GOALS, check=True, text=True,
                 stdout=subprocess.PIPE).stdout
    return sorted({n for n in text.split('\n')
                   if n.endswith('.o') and not n.startswith('..')})


def read_log():
    lines = {}
    with open(os.path.join(OUT, '.ninja_log')) as f:
        head = f.readline()
        for line in f:
            start, end, when, name, mark = line.rstrip('\n').split('\t')
            lines[name] = (start, end, mark)
    return head, lines


def read_deps():
    names, deps = [], {}
    with open(os.path.join(OUT, '.ninja_deps'), 'rb') as f:
        head = f.readline()
        version = f.read(4)
        while size := f.read(4):
            size, = struct.unpack('<I', size)
            data = f.read(size & 0x7fffffff)
            if size >> 31:
                ids = struct.unpack(f'<{len(data) // 4}i', data)
                deps[ids[0]] = ids[3:]
            else:
                names.append(data[:-4].rstrip(b'\0').decode())
    return head + version, {names[k]: [names[i] for i in v]
                            for k, v in deps.items()}


def write_deps(head, deps, when):
    ids = {}
    out = [head]

    def number(name):
        if name not in ids:
            data = name.encode()
            data += b'\0' * (-len(data) % 4)
            data += struct.pack('<I', ~len(ids) & 0xffffffff)
            out.append(struct.pack('<I', len(data)) + data)
            ids[name] = len(ids)
        return ids[name]

    for name, needs in deps.items():
        row = [number(name), *struct.unpack('<ii', struct.pack('<q', when)),
               *map(number, needs)]
        data = struct.pack(f'<{len(row)}i', *row)
        out.append(struct.pack('<I', len(data) | 1 << 31) + data)
    with open(os.path.join(OUT, '.ninja_deps'), 'wb') as f:
        f.write(b''.join(out))


def share(number, of, to):
    mine = [n for n in objects() if zlib.crc32(n.encode()) % of == number]
    print(len(mine), 'objects', flush=True)
    ninja('-k', '20', *mine, check=True)
    head, log = read_log()
    mark, deps = read_deps()
    chosen = set(mine)
    made = sorted(n for n in log if (n in chosen or not n.endswith('.o')) and
                  os.path.isfile(os.path.join(OUT, n)))
    about = {'head': head, 'mark': mark.hex(),
             'log': {n: log[n] for n in made},
             'deps': {n: deps[n] for n in made if n in deps}}
    note = os.path.join(OUT, 'about.json')
    with open(note, 'w') as f:
        json.dump(about, f)
    with subprocess.Popen(['zstd', '-q', '-T0', '-10', '-f', '-o', to],
                          stdin=subprocess.PIPE) as pack:
        with tarfile.open(fileobj=pack.stdin, mode='w|') as t:
            for name in ['about.json', *made]:
                t.add(os.path.join(OUT, name), name)
                t.inodes.clear()
    if pack.returncode:
        raise SystemExit(pack.returncode)


def join(folder, to):
    log, deps = {}, {}
    head = mark = None
    when = (int(time.time()) + LATER) * 10**9
    for root, _, names in os.walk(folder):
        for file in sorted(n for n in names if n.endswith('.tar.zst')):
            with subprocess.Popen(['zstd', '-dqc', os.path.join(root, file)],
                                  stdout=subprocess.PIPE) as pack:
                with tarfile.open(fileobj=pack.stdout, mode='r|') as t:
                    for item in t:
                        there = os.path.join(OUT, item.name)
                        if os.path.lexists(there):
                            os.remove(there)
                        t.extract(item, OUT, filter='tar')
                        if item.name != 'about.json':
                            os.utime(os.path.join(OUT, item.name),
                                     ns=(when, when),
                                     follow_symlinks=False)
            if pack.returncode:
                raise SystemExit(pack.returncode)
            os.remove(os.path.join(root, file))
            with open(os.path.join(OUT, 'about.json')) as f:
                about = json.load(f)
            head, mark = about['head'], bytes.fromhex(about['mark'])
            log.update(about['log'])
            deps.update(about['deps'])
    if missing := set(objects()) - log.keys():
        raise SystemExit(f'{len(missing)} objects missing')
    with open(os.path.join(OUT, '.ninja_log'), 'w') as f:
        f.write(head)
        for name, (start, end, code) in log.items():
            f.write(f'{start}\t{end}\t{when}\t{name}\t{code}\n')
    write_deps(mark, deps, when)
    ninja(*GOALS, check=True)
    subprocess.run([sys.executable, os.path.join(HERE, 'pack.py'), SRC, OUT,
                    to], check=True)


if __name__ == '__main__':
    prepare()
    if sys.argv[2] == 'share':
        share(int(sys.argv[3]), int(sys.argv[4]), os.path.abspath(sys.argv[5]))
    else:
        join(os.path.abspath(sys.argv[3]), os.path.abspath(sys.argv[4]))
