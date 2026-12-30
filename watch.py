import json
import re
import sys
import urllib.request

OURS = open('CHROMIUM_VERSION').read().strip()
LIVE = ('https://versionhistory.googleapis.com/v1/chrome/platforms/%s/channels/'
        'stable/versions/all/releases?filter=endtime=none')
TAGS = 'https://chromium.googlesource.com/chromium/src/+refs/tags?format=TEXT'


def number(version):
    return tuple(int(part) for part in version.split('.'))


def get(address):
    with urllib.request.urlopen(address, timeout=60) as answer:
        return answer.read().decode()


branch = re.escape(OURS.rsplit('.', 1)[0])
tags = {number(tag) for tag in re.findall(r'refs/tags/(%s\.\d+)\b' % branch, get(TAGS))}
live = []
for platform in ('mac_arm64', 'android'):
    for one in json.loads(get(LIVE % platform)).get('releases', []):
        if one.get('fraction', 0) > 0:
            live.append((number(one['version']), one['fraction']))
newest = max((v for v, _ in live if v[:3] == number(OURS)[:3]), default=number(OURS))
most = max((v for v, share in live if share >= 0.5), default=(0,))
late = newest > number(OURS) or most[0] > number(OURS)[0]
print(OURS, '.'.join(map(str, max(tags, default=(0,)))), '.'.join(map(str, newest)), most[0])
sys.exit(1 if late else 0)
