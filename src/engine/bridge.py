import re
import sys
import zlib

source, link, words, release = sys.argv[1:5]
shared = sys.argv[5:-5]
names, opened, front, back, version = sys.argv[-5:]
text = re.sub(r'^#.*$', '', open(source).read(), flags=re.M)
text = re.sub(r'\b_N(onnull|ullable)\b', '', text)
text = re.sub(r'\s+', ' ', text)

ENUMS = set(re.findall(r'typedef enum : uint32_t \{[^}]*\} (Engine\w+);', text))
STRUCTS = {name: [f.strip() for f in body.split(';') if f.strip()]
           for body, name in re.findall(
               r'typedef struct \{([^}]*)\} (Engine\w+);', text)}
DONES = dict(re.findall(r'typedef void \(\*(Engine\w+)\)\(([^)]*)\);', text))
WAITS = {'want'}
FACTS = {'changed': 'tab, changes', 'opened': 'tab, 0'}
OWN = {'EngineRun', 'EngineWarm', 'EngineRenew', 'EngineRenewed'}
HAND = OWN | {'EngineQuit', 'EngineView', 'EngineShot'}
KEEPS = {'EngineSet': 1, 'EngineAllowCookies': 1, 'EngineCarefulWith': 1,
         'EngineAllowPopups': 1, 'EngineScreens': 0, 'EngineOwn': 1,
         'EngineStyle': 1, 'EngineFree': 0, 'EngineFonts': 0, 'EngineAway': 0,
         'EngineReserve': 0, 'EngineKnown': 0, 'EngineTold': 1, 'EngineKin': 0,
         'EngineRoute': 0, 'EnginePrivately': 0, 'EngineRouteSite': 1,
         'EngineAskOthers': 0, 'EnginePaper': 0, 'EngineResolver': 0, 'EngineServe': 1}
LOCAL = {'EngineSite', 'EngineIsSite', 'EngineTidy'}
SURE = {'EngineClear', 'EngineForgetVisits', 'EngineForgetPasskey',
        'EngineRevoked', 'EngineAskAgain'}
WHOLE = {'bool', 'int32_t', 'uint32_t', 'int64_t', 'uint64_t', 'size_t',
         'EngineTab', 'EngineRequest'} | ENUMS


def split(args):
    parts, depth, one = [], 0, ''
    for sign in args:
        depth += (sign == '(') - (sign == ')')
        if sign == ',' and not depth:
            parts.append(one.strip())
            one = ''
        else:
            one += sign
    return [p for p in parts + [one.strip()] if p and p != 'void']


def pair(arg):
    if found := re.match(r'void \(\* ?(\w+)\)\((.*)\)$', arg):
        return 'done:' + found[2], found[1]
    kind, name = re.match(r'(.*?)\s*(\w+)$', arg).groups()
    kind = kind.replace(' *', '*').strip()
    if kind in DONES:
        return 'done:' + DONES[kind], name
    return kind, name


def put(kind, name, to):
    if kind in WHOLE:
        return f'{to}.Int(static_cast<int64_t>({name}));'
    if kind == 'double':
        return f'{to}.Real({name});'
    if kind == 'EngineText':
        return f'{to}.Text({name});'
    if kind == 'void*':
        return f'{to}.Image({name});'
    struct = kind.removeprefix('const ').removesuffix('*').strip()
    if struct == 'EngineWindow':
        return ' '.join(
            [put(*pair(f), to).replace(pair(f)[1] + ')', f'{name}->{pair(f)[1]})')
             for f in STRUCTS[struct] if pair(f)[1] not in ('tabs', 'count')]
            + [f'{to}.Tabs({name}->tabs, {name}->count);'])
    return ' '.join(
        put(pair(f)[0], f'{name}->{pair(f)[1]}', to) for f in STRUCTS[struct])


def take(kind, name, of):
    if kind == 'bool':
        return f'const bool {name} = {of}.Int() != 0;'
    if kind in WHOLE:
        return f'const {kind} {name} = static_cast<{kind}>({of}.Int());'
    if kind == 'double':
        return f'const double {name} = {of}.Real();'
    if kind == 'EngineText':
        return (f'const std::string {name}_ = {of}.Text(); '
                f'const EngineText {name} = Text({name}_);')
    if kind == 'void*':
        return f'const Picture {name}_({of}); void* const {name} = {name}_.get();'
    struct = kind.removeprefix('const ').removesuffix('*').strip()
    lines = [f'{struct} {name}_ = {{}};']
    keep = []
    for field in STRUCTS[struct]:
        k, n = pair(field)
        if struct == 'EngineWindow' and n in ('tabs', 'count'):
            continue
        if k == 'EngineText':
            keep.append(n)
            lines.append(f'const std::string {name}_{n} = {of}.Text(); '
                         f'{name}_.{n} = Text({name}_{n});')
        elif k == 'bool':
            lines.append(f'{name}_.{n} = {of}.Int() != 0;')
        else:
            lines.append(f'{name}_.{n} = static_cast<{k}>({of}.Int());')
    if struct == 'EngineWindow':
        lines.append(f'const std::vector<EngineTab> {name}_tabs = {of}.Tabs(); '
                     f'{name}_.tabs = {name}_tabs.data(); '
                     f'{name}_.count = {name}_tabs.size();')
    lines.append(f'const {struct}* const {name} = &{name}_;')
    return ' '.join(lines)


calls = []
for ret, name, args in re.findall(
        r'ENGINE_EXPORT ([\w ]+?\*?) ?(Engine\w+)\(((?:[^()]|\([^()]*\))*)\);', text):
    calls.append((ret.strip(), name, [pair(a) for a in split(args)]))
hooks = []
for field in STRUCTS['EngineHost'] if 'EngineHost' in STRUCTS else []:
    pass
body = re.search(r'typedef struct \{((?:(?!typedef struct).)*)\} EngineHost;',
                 text)[1]
for ret, name, args in re.findall(
        r'(\w+) \(\* ?(\w+)\)\(((?:[^()]|\([^()]*\))*)\);', body):
    hooks.append((ret, name, [pair(a) for a in split(args)]))

with open(names, 'w') as out:
    for _, name, _ in calls:
        if name not in OWN and name != 'EngineQuit':
            out.write(f'#define {name} Near{name}\n')
    out.write('#define EngineQuit NearEngineQuit\n')


def spelled(args):
    out = []
    for kind, name in args:
        if kind.startswith('done:'):
            out.append(f'void (*{name})({kind[5:]})')
        else:
            out.append(f'{kind} {name}')
    return ', '.join(out) or 'void'


with open(opened, 'w') as out:
    for _, name, _ in calls:
        if name not in OWN:
            out.write(f'#undef {name}\n')
    out.write('extern "C" {\n')
    for ret, name, args in calls:
        if name not in OWN:
            out.write(f'ENGINE_EXPORT {ret} {name}({spelled(args)});\n')
    out.write('}\n')

with open(front, 'w') as out, open(back, 'w') as far:
    out.write('extern "C" {\n')
    far.write('void Dispatch(uint32_t what, Reader& in, Words& out, '
              'Later later) {\n  switch (what) {\n')
    for number, (ret, name, args) in enumerate(calls, 1):
        if name in HAND:
            continue
        done = next((a for a in args if a[0].startswith('done:')), None)
        room = any(n == 'room' for _, n in args)
        plain = [a for a in args if a is not done
                 and a[1] not in ('context', 'out', 'room')]
        given = ', '.join(n for _, n in args)
        if name in LOCAL:
            out.write(f'ENGINE_EXPORT {ret} {name}({spelled(args)}) {{\n'
                      f'  return Near{name}({given});\n}}\n')
            continue
        out.write(f'ENGINE_EXPORT {ret} {name}({spelled(args)}) {{\n'
                  f'  if (!engine::InFront()) {{\n    return Near{name}({given});\n'
                  f'  }}\n  engine::Words in;\n')
        for kind, n in plain:
            out.write(f'  {put(kind, n, "in")}\n')
        if name in KEEPS:
            key = ' '.join(put(kind, n, 'key')
                           for kind, n in plain[:KEEPS[name]])
            out.write(f'  engine::Words key;\n  {key}\n'
                      f'  engine::Keep({number}, key, in, '
                      f'{str(name == "EngineRoute").lower()}'
                      f'{", seconds" if name == "EngineRouteSite" else ""}'
                      ');\n')
        near = lambda more: ', '.join(
            more.get(n, n) for _, n in args)
        far.write(f'    case {number}: {{\n')
        for kind, n in plain:
            far.write(f'      {take(kind, n, "in")}\n')
        far.write('      if (!in.good()) {\n        break;\n      }\n')
        if done:
            kinds = [pair(a) for a in split(done[0][5:])][1:]
            took = ' '.join(take(k, n, 'read') for k, n in kinds)
            pass_ = ', '.join(['context'] + [n for _, n in kinds])
            out.write(f'  engine::SendLater({number}, std::move(in), '
                      f'base::BindOnce([](void* context, void (*done)({done[0][5:]}), '
                      f'engine::Reader read) {{ using namespace engine; {took} '
                      f'done({pass_}); }}, base::Unretained(context), '
                      f'base::Unretained(done)));\n}}\n')
            puts = ' '.join(put(k, n, 'words') for k, n in kinds)
            sign = ', '.join(['void* ticket'] + [f'{k} {n}' for k, n in kinds])
            far.write(f'      Near{name}({near({"context": "Ticket(std::move(later))", done[1]: "[](" + sign + ") { Words words; " + puts + " Finish(ticket, std::move(words)); }"})});\n')
        elif room:
            known = ('  std::string text;\n  if (!engine::KnownText(tab, what, '
                     f'text)) {{\n    text = engine::AskText({number}, '
                     'std::move(in), !out);\n  }\n'
                     if name == 'EngineRead' else
                     f'  const std::string text = engine::AskText({number}, '
                     'std::move(in), !out);\n')
            out.write(f'{known}  if (out) {{\n'
                      f'    text.copy(out, std::min(room, text.size()));\n  }}\n'
                      f'  return text.size();\n}}\n')
            far.write(f'      std::string text(Near{name}({near({"out": "nullptr", "room": "0"})}), 0);\n'
                      f'      text.resize(std::min(text.size(), Near{name}({near({"out": "text.data()", "room": "text.size()"})})));\n'
                      f'      out.Text(Text(text));\n')
        elif ret == 'void':
            if name == 'EngineClose':
                out.write('  engine::Closed(tab);\n')
            if name == 'EngineReserve':
                out.write('  NearEngineReserve(keys);\n')
            if name == 'EngineDo':
                out.write('  if (action == EngineFocus && '
                          'engine::FocusHere(tab)) {\n    return;\n  }\n')
            sure = 'Surely' if name in SURE else ''
            out.write(f'  engine::Send{sure}({number}, std::move(in));\n}}\n')
            far.write(f'      Near{name}({near({})});\n')
        else:
            if name == 'EngineGet':
                out.write('  if (uint32_t state; engine::KnownState(tab, state)) '
                          '{\n    return state;\n  }\n')
            out.write(f'  return static_cast<{ret}>(engine::AskBack({number}, '
                      f'std::move(in)).Int());\n}}\n')
            far.write(f'      out.Int(static_cast<int64_t>(Near{name}({near({})})));\n')
        far.write('      break;\n    }\n')
    out.write('}\n\nnamespace engine {\n\nbool Deliver(uint32_t what, Reader& in) {\n'
              '  bool yes = false;\n  switch (what) {\n')
    far.write('  }\n}\n\nEngineHost MakeBackHost() {\n  EngineHost host = {};\n'
              '  host.version = ENGINE_VERSION;\n')
    for number, (ret, name, args) in enumerate(hooks, 1):
        given = ', '.join(n for _, n in args)
        puts = ' '.join(put(k, n, 'words') if k != 'void*'
                        else f'words.Int({n} != nullptr);' for k, n in args)
        far.write(f'  host.{name} = []({", ".join(f"{k} {n}" for k, n in args)}) '
                  f'{{ {f"TellFacts({FACTS[name]}); " if name in FACTS else ""}'
                  f'Words words; {puts} '
                  + (f'return Hook({number}, std::move(words)); }};\n'
                     if name in WAITS else
                     f'Tell({number}, std::move(words)); '
                     f'{"return true; " if ret == "bool" else ""}}};\n'))
        took = ' '.join(take(k, n, 'in') if k != 'void*'
                        else f'void* const {n} = in.Int() ? Floating(tab) : nullptr;'
                        for k, n in args)
        out.write(f'    case {number}: {{\n      {took}\n      if (in.good()) {{\n'
                  f'        {"yes = " if name in WAITS else ""}Host().{name}({given});\n'
                  f'{"        Closed(tab);" + chr(10) if name == "closed" else ""}'
                  f'      }}\n      break;\n    }}\n')
    out.write('  }\n  return yes;\n}\n\n}\n')
    far.write('  return host;\n}\n')

with open(version, 'w') as out:
    spoken = text + open(link).read() + open(words).read()
    spoken += open(release).read().split('PATCH')[0]
    spoken += ''.join(open(one).read() for one in sorted(shared))
    out.write(f'return {zlib.crc32(spoken.encode())}u;\n')
