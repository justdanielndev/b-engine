#!/usr/bin/env python3
import gzip
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WHOLE = re.compile(
    r'(?!.*(?:/tests?/|/test_\w+\.|_test(?:_api)?\.|ns_view|remote_cocoa))'
    r'.*\.mojom$'
    r'|third_party/dawn/src/dawn/dawn(?:_wire)?\.json$')
BOX = re.compile(r'sandbox/policy/mac/\w+\.sb$')
SHAPED = re.compile(
    r'(?!.*(?:_unittest|_fuzz|/test|_test|_perftest|_mojom_traits))(?:'
    r'cc/paint/(?:paint_op|paint_shader|paint_filter|paint_flags|color_filter'
    r'|path_effect|draw_looper|\w*transfer_cache)\w*\.(?:h|cc)'
    r'|gpu/command_buffer/common/\w+\.h'
    r'|mojo/core/ipcz_driver/\w+\.(?:h|cc)'
    r'|mojo/public/cpp/bindings/lib/\w+\.h'
    r'|third_party/ipcz/src/ipcz/\w+\.h'
    r'|\S*param_traits\w*\.(?:h|cc)'
    r'|third_party/skia/src/text/gpu/\w+\.(?:h|cpp)'
    r'|third_party/skia/src/core/Sk(?:ReadBuffer|WriteBuffer|Descriptor'
    r'|ScalerContext|Glyph|PicturePriv|StrikeSpec|TextBlob|TextBlobPriv)'
    r'\.(?:h|cpp)'
    r'|third_party/skia/src/effects/\S+\.cpp'
    r'|third_party/dawn/src/dawn/wire/\w+\.(?:h|cpp)'
    r'|base/apple/mach_port_rendezvous\w*\.(?:h|cc)'
    r'|base/memory/(?:shared_memory_switch|platform_shared_memory_region)'
    r'\.(?:h|cc)'
    r'|base/metrics/(?:field_trial|persistent_memory_allocator)\.(?:h|cc)'
    r'|base/pickle\.(?:h|cc)'
    r'|device/gamepad/public/cpp/\w+\.h'
    r'|device/base/synchronization/\w+\.h'
    r'|components/visitedlink/\w+/\w+\.h'
    r'|media/base/audio_parameters\.h'
    r'|sandbox/mac/(?:seatbelt_exec|sandbox_serializer)\.(?:h|cc))$')
WRITER = re.compile(
    r'[;}\n][^;{}()]*\b(?:[Ww]rite|[Ss]erialize|[Ff]latten|[Pp]ut|[Pp]ack)\w*'
    r'\((?:[^;{}]|\{\})*\{')
STRUCT = re.compile(r'\bstruct\b[^;{}()]*(?:\([^()]*\)[^;{}()]*)?\{')
ENUM = re.compile(r'\benum\b[^;{}()]*\{[^{}]*\}')
CONSTANT = re.compile(r'\bconstexpr\b[^;{}()]*(?:=[^;]*|\{[^;]*\});')
SWITCH = re.compile(r'Switch\w*\(\s*"([\w-]+)"')
COMMENT = re.compile(r'("(?:\\.|[^"\\\n])*")|//[^\n]*|/\*.*?\*/', re.S)
SPACE = re.compile(r'\s+')


def bare(text):
    return COMMENT.sub(lambda found: found[1] or ' ', text)


def body(text, start):
    depth = 1
    at = start
    while depth and at < len(text):
        depth += {'{': 1, '}': -1}.get(text[at], 0)
        at += 1
    return text[start:at]


def fields(text):
    parts, one, depth = [], '', 0
    for sign in text:
        depth += {'{': 1, '}': -1}.get(sign, 0)
        if not depth and sign in ';}':
            parts.append(one)
            one = ''
        elif not depth:
            one += sign
    return ';'.join(p for p in parts if '(' not in p)


def shape(text):
    text = bare(text)
    out = ENUM.findall(text) + CONSTANT.findall(text)
    out += [found[0] + fields(body(text, found.end()))
            for found in STRUCT.finditer(text)]
    out += [found[0] + body(text, found.end())
            for found in WRITER.finditer(text)]
    return '\n'.join(out)


def allowed(text):
    text = re.sub(r';[^\n]*', '', text)
    out = []
    for found in re.finditer(r'\(allow\b', text):
        depth = 1
        at = found.end()
        while depth and at < len(text):
            depth += {'(': 1, ')': -1}.get(text[at], 0)
            at += 1
        out.append(text[found.start():at])
    return '\n'.join(out)


def look(name, text):
    if WHOLE.match(name):
        return bare(text)
    if BOX.match(name):
        return allowed(text)
    return shape(text) if SHAPED.match(name) else None


def near(src):
    names = gzip.open(os.path.join(HERE, 'files.txt.gz'), 'rt').read().split()
    names += [f'engine/{name}' for name in os.listdir(f'{src}/engine')
              if name.endswith('.mojom')]
    names_of = lambda name: SWITCH.findall(open(name).read())
    own = [name for one in sorted(os.listdir(f'{src}/engine'))
           if one.endswith('.cc') for name in names_of(f'{src}/engine/{one}')]
    total = zlib.crc32(' '.join(own).encode())
    total = zlib.crc32(open(os.path.join(HERE, 'args.gn')).read().encode(),
                       total)
    for line in open(f'{src}/chrome/VERSION'):
        if not line.startswith('PATCH'):
            total = zlib.crc32(line.encode(), total)
    for name in sorted(set(names)):
        if not any(kind.match(name) for kind in (WHOLE, BOX, SHAPED)):
            continue
        path = os.path.join(src, name)
        if os.path.isfile(path):
            text = look(name, open(path, errors='replace').read())
            total = zlib.crc32(
                f'{name} {SPACE.sub(" ", text)}'.encode(), total)
    return total


def main(src):
    text = f'return {near(src)}u;\n'
    path = f'{src}/engine/near.inc'
    if not os.path.exists(path) or open(path).read() != text:
        with open(path, 'w') as out:
            out.write(text)


if __name__ == '__main__':
    main(sys.argv[1])
