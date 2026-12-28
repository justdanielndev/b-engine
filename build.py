#!/usr/bin/env python3
import json
import os
import re
import resource
import shutil
import signal
import subprocess
import sys
import threading
import time
import urllib.request

import shape

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.abspath(sys.argv[1]), 'src')
MINUTES = int(sys.argv[2])
OUT = os.path.join(SRC, 'out', 'engine')
STATUS = re.compile(r'@@(\d+)/(\d+) ')


class Progress:
    def __init__(self):
        self.done = self.total = 0
        self.failed = []
        self.errors = []
        self.token = os.environ.pop('PROGRESS_TOKEN', '')
        self.url = '{}/repos/{}/check-runs'.format(
            os.environ.get('GITHUB_API_URL'),
            os.environ.get('GITHUB_REPOSITORY'))
        self.id = None
        self.start = time.time()

    def read(self, lines):
        for line in lines:
            if found := STATUS.match(line):
                self.done, self.total = int(found[1]), int(found[2])
                continue
            print(line, end='', flush=True)
            if line.startswith('FAILED: '):
                self.failed.append(line.split()[-1])
            elif 'error: ' in line:
                self.errors.append(line.strip()[:300])

    def send(self, state='in_progress', result=None):
        free = shutil.disk_usage(SRC).free // 10**9
        title = f'{self.done} of {self.total}'
        print(f'{title}, {len(self.failed)} failed, {free} GB free', flush=True)
        if not self.token:
            return
        body = {
            'name': 'progress', 'status': state,
            'head_sha': os.environ['GITHUB_SHA'],
            'output': {'title': title, 'summary': json.dumps({
                'run': os.environ['GITHUB_RUN_ID'], 'done': self.done,
                'total': self.total, 'free': free, 'start': int(self.start),
                'now': int(time.time()), 'failed': len(self.failed),
                'names': self.failed[:30], 'errors': self.errors[:30]})}}
        if result:
            body['conclusion'] = result
        request = urllib.request.Request(
            f'{self.url}/{self.id}' if self.id else self.url,
            json.dumps(body).encode(),
            {'Authorization': f'Bearer {self.token}',
             'Accept': 'application/vnd.github+json'},
            method='PATCH' if self.id else 'POST')
        try:
            with urllib.request.urlopen(request, timeout=30) as answer:
                self.id = json.load(answer)['id']
        except (OSError, ValueError) as error:
            print('progress:', error, flush=True)


def main():
    progress = Progress()
    soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
    if soft < 10240:
        resource.setrlimit(resource.RLIMIT_NOFILE, (10240, hard))
    os.makedirs(OUT, exist_ok=True)
    wanted = open(os.path.join(HERE, 'args.gn')).read()
    args = os.path.join(OUT, 'args.gn')
    if not os.path.exists(args) or open(args).read() != wanted:
        with open(args, 'w') as f:
            f.write(wanted)
    shape.main(SRC)
    subprocess.run(['buildtools/mac/gn', 'gen', '-q', OUT], cwd=SRC,
                   check=True)
    ninja = subprocess.Popen(
        ['third_party/ninja/ninja', '-C', OUT, '-k', '0', '-j',
         str((os.cpu_count() or 3) + 1), 'engine'],
        cwd=SRC, start_new_session=True, text=True, errors='replace',
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        env={**os.environ, 'NINJA_STATUS': '@@%f/%t '})
    reader = threading.Thread(target=progress.read, args=(ninja.stdout,))
    reader.start()
    end = time.time() + MINUTES * 60
    code = None
    while code is None and time.time() < end:
        try:
            code = ninja.wait(max(1, min(120, end - time.time())))
        except subprocess.TimeoutExpired:
            progress.send()
    if code is None:
        os.killpg(ninja.pid, signal.SIGINT)
        ninja.wait()
    reader.join()
    progress.send('completed', 'neutral' if code is None else
                  'failure' if code else 'success')
    if path := os.environ.get('GITHUB_OUTPUT'):
        with open(path, 'a') as f:
            f.write(f'done={str(code == 0).lower()}\n')
    if code:
        raise SystemExit(code)


if __name__ == '__main__':
    main()
