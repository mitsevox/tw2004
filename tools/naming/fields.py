"""Find and rename struct fields by type, across src/ and include/.
    python tools/naming/fields.py list [Type ...] [--all]   fields without a name (--all: every field) of
                                                            these types (default: all), with their uses
    python tools/naming/fields.py uses Type.field [...]     every place that reads or writes a field
    python tools/naming/fields.py rename <batch.tsv>        rename them everywhere, or nothing at all
batch.tsv, tab-separated, one field per line (# lines skipped): Type.field  new_name

Two structs can both have an `n14`; clang (18 or later) says which one each `p->n14` is, so only the right
ones are found and changed. An unnamed struct inside another is `Outer/member`, where member is the
field it declares: `SwingData/prevClub.vHandPos`.

A use marked `=` stores to the field or to a part of it, `&` takes its address or hands an array on, and the
rest read it (`+=` and `++` do both and show as `=`). The list shows uses as reads/writes/addresses: 0/0/0 is
a field nothing reaches by name, but look for raw offsets and whole-struct copies before calling it padding.

rename changes the declaration, every use, and the // comments that mention the old name where it is clear
which struct they mean; the unclear ones are printed for you to fix. It refuses a name already taken in that struct.
The build proves the rest: run ninja (main.dol: OK).
What clang can't parse (CodeWarrior asm) is left out; a field used there fails the build."""
import collections, concurrent.futures, hashlib, os, pathlib, pickle, re, shutil, subprocess, sys, tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from unnamed import OFFSET                                # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
CACHE = ROOT / 'build/fields.cache'
FLAGS = ['-target', 'powerpc-eabi', '-fsyntax-only', '-std=gnu89', '-w', '-ferror-limit=0',
         '-Wno-int-conversion', '-Wno-implicit-function-declaration', '-Wno-implicit-int',
         '-Wno-incompatible-function-pointer-types', '-fms-extensions', '-fsigned-char',
         '-D__MWERKS__', '-DNDEBUG=1', '-DVERSION=0', '-Xclang', '-ast-dump', '-fno-color-diagnostics']
PLACE = r'(?:<invalid sloc>|line:\d+:\d+|col:\d+|<[^<>]+>:\d+:\d+|[^<>,\s]+:\d+:\d+)'
NODE = re.compile(r'^([ |`-]*)(\w+) (0x[0-9a-f]+) (?:parent 0x[0-9a-f]+ )?(?:prev 0x[0-9a-f]+ )?'
                  r'<(%s)(?:, (%s))?>(?: (%s))?(.*)$' % (PLACE, PLACE, PLACE))
TYPE_LINE = re.compile(r'^([ |`-]*)Record (0x[0-9a-f]+) ')
MEMBER = re.compile(r'(?:->|\.)(\w+) (0x[0-9a-f]+)(?: non_odr_use_\w+)?$')
ASM_FN = re.compile(r'\basm\b(?=[^;{}()]*\()')
ASM_BLOCK = re.compile(r'\basm\b\s*(?:volatile\s*)?\{')


def blank(s):
    return re.sub(r'[^\n]', ' ', s)


def without_asm(text):
    """The text with the same lines and columns, its asm blanked, and any #line with it."""
    text = re.sub(r'^#\s*line\b.*', lambda m: ' ' * len(m[0]), text, flags=re.M)
    if 'asm' not in text:
        return text
    out, i = text, 0
    for pattern, whole in ((ASM_BLOCK, True), (ASM_FN, False)):
        i = 0
        while True:
            m = pattern.search(out, i)
            if not m:
                break
            a = out.find('{', m.start())
            semi = out.find(';', m.start())
            if a < 0 or (not whole and 0 <= semi < a):          # a prototype
                out = out[:m.start()] + '   ' + out[m.start() + 3:]
                i = m.start() + 3
                continue
            b = out.find('}', a)
            if whole:
                out = out[:m.start()] + blank(out[m.start():a]) + '{' + blank(out[a + 1:b]) + out[b:]
            else:
                out = out[:m.start()] + '   ' + out[m.start() + 3:a + 1] + blank(out[a + 1:b]) + out[b:]
            i = b
    return out


def access(chain):
    """How the field at the end of a chain of AST nodes, outermost first, is used: '=', '&' or ' '.
    Each node is [depth, kind, text, children so far]."""
    for i in range(len(chain) - 2, -1, -1):
        _, kind, rest, children = chain[i]
        if kind in ('ParenExpr', 'ArraySubscriptExpr', 'MemberExpr'):
            continue                             # a part of the field: what happens to it counts
        if kind == 'ImplicitCastExpr' and 'ArrayToPointerDecay' in rest:
            j = i - 1
            while j >= 0 and chain[j][1] == 'ParenExpr':
                j -= 1
            if j >= 0 and (chain[j][1] == 'ArraySubscriptExpr' or
                           chain[j][1] == 'UnaryOperator' and "'*'" in chain[j][2]):
                continue
            return '&'
        if kind == 'UnaryOperator':
            op = re.search(r"prefix '(.*?)'|postfix '(.*?)'", rest)
            op = op and (op[1] or op[2])
            if op == '*':
                continue
            return '&' if op == '&' else '=' if op in ('++', '--') else ' '
        if kind == 'CompoundAssignOperator' or kind == 'BinaryOperator' and rest.endswith(" '='"):
            return '=' if children == 1 else ' '
        return ' '
    return ' '


def parse(args):
    """One .c file -> (decls, uses, errors). decls: {(file, line, col): (type, field, C type)};
    uses: {(file, line, col): (that key of the field it names, its access)}."""
    unit, tree = args
    cmd = ['clang', *FLAGS, '-I', 'include', '-I', str(ROOT / 'build/GW4E69-rev0/include'),
           '-I', str(ROOT / 'build/GW4E69-rev0/gen'), unit]
    p = subprocess.run(cmd, cwd=tree, capture_output=True, text=True, errors='replace')
    path, line = '', 0
    stack = []                                   # (depth, address) of the records we are inside
    fields, members, typedefs, tags, parent, at = {}, [], {}, {}, {}, {}
    typedef, chain = None, []
    for l in p.stdout.split('\n'):
        m = NODE.match(l)
        if not m:
            t = TYPE_LINE.match(l)
            if t and typedef and len(t[1]) > typedef[0]:
                typedefs.setdefault(t[2], typedef[1])
            continue
        places = []
        for s in (m[4], m[5], m[6]):
            if s is None:
                places.append(None)
            elif s == '<invalid sloc>':
                places.append(None)
            else:
                *f, a = s.rsplit(':', 2) if s.count(':') > 1 else s.split(':')
                if s.startswith('col:'):
                    places.append((path, line, int(a)))
                else:
                    if f[0] != 'line':
                        path = os.path.normpath(f[0])
                    line = int(f[1])
                    places.append((path, line, int(a)))
        depth, kind, addr, rest = len(m[1]), m[2], m[3], m[7]
        if kind.endswith('Decl'):
            typedef = None
            while stack and stack[-1][0] >= depth:
                stack.pop()
        while chain and chain[-1][0] >= depth:
            chain.pop()
        if chain:
            chain[-1][3] += 1
        chain.append([depth, kind, rest, 0])
        if kind == 'RecordDecl':
            n = re.match(r' (?:struct|union) (?:(\w+) )?definition', rest)
            if n:
                if n[1]:
                    tags[addr] = n[1]
                at['%s:%d:%d' % places[2 if places[2] else 0]] = addr
                if stack:
                    parent[addr] = stack[-1][1]
                stack.append((depth, addr))
        elif kind == 'FieldDecl' and stack:
            n = re.match(r" (?:referenced )?(\w+) '(.*)'", rest)
            if n:
                fields[addr] = (places[2], stack[-1][1], n[1], n[2])
        elif kind == 'TypedefDecl':
            n = re.match(r" (?:referenced )?(\w+) '", rest)
            # only a typedef of the record itself names it, not one of a pointer or an array to it
            if n and re.search(r"'(?:struct |union )?[^'*\[(]*'(?::'[^'*\[(]*')?$", rest):
                typedef = (depth, n[1])
        elif kind == 'MemberExpr':
            n = MEMBER.search(rest)
            if n:
                members.append((places[1] or places[0], access(chain), n[2]))
    holder = {}                                  # unnamed record -> (outer record, the field it declares)
    for place, rec, name, ctype in fields.values():
        n = re.search(r'\((?:unnamed|anonymous) (?:struct|union)? ?at ([^)]*)\)', ctype)
        if n:
            f, a, b = n[1].rsplit(':', 2)
            inner = at.get('%s:%s:%s' % (os.path.normpath(f), a, b))
            if inner:
                holder.setdefault(inner, (rec, name))

    def label(rec, n=0):
        if rec in tags or rec in typedefs:
            return typedefs.get(rec) or tags[rec]
        if rec in holder and n < 8:
            return label(holder[rec][0], n + 1) + '/' + holder[rec][1]
        if rec in parent and n < 8:
            return label(parent[rec], n + 1) + '/'
        return '?'
    decls = {place: (label(rec), name, ctype) for place, rec, name, ctype in fields.values() if place}
    uses = {place: (fields[a][0], how) for place, how, a in members if place and a in fields}
    errors = [l for l in p.stderr.split('\n') if ' error: ' in l]
    return decls, uses, errors


def sources():
    return [p for top in ('src', 'include') for p in sorted((ROOT / top).rglob('*')) if p.is_file()]


def load():
    """(decls, uses, errors) of the whole repo, parsed again only for files that changed."""
    if not shutil.which('clang'):
        sys.exit('fields.py needs clang on the PATH')
    data = {p.relative_to(ROOT).as_posix(): p.read_bytes() for p in sources()}
    tool = pathlib.Path(__file__).read_bytes()
    shared = hashlib.sha1(tool + b''.join(k.encode() + v for k, v in data.items() if not k.endswith('.c'))).digest()
    included = {m for v in data.values() for m in re.findall(rb'#include "([^"]+\.c)"', v)}
    shared += hashlib.sha1(b''.join(v for k, v in data.items() if k.rsplit('/')[-1].encode() in included)).digest()
    key = {k: hashlib.sha1(shared + v).digest() for k, v in data.items()
           if k.endswith('.c') and not k.startswith('src/dolphin/')}
    try:
        old = pickle.loads(CACHE.read_bytes())
    except (OSError, pickle.PickleError, EOFError):
        old = {}
    result = {k: old[k] for k in key if k in old and old[k][0] == key[k]}
    todo = [k for k in key if k not in result]
    if todo:
        with tempfile.TemporaryDirectory() as tree:
            for k, v in data.items():
                q = pathlib.Path(tree) / k
                q.parent.mkdir(parents=True, exist_ok=True)
                if k.endswith(('.c', '.h', '.inc')):
                    v = without_asm(v.decode('latin-1')).encode('latin-1')
                q.write_bytes(v)
            with concurrent.futures.ProcessPoolExecutor() as pool:
                for k, r in zip(todo, pool.map(parse, [(k, tree) for k in todo])):
                    result[k] = (key[k], r)
        CACHE.parent.mkdir(exist_ok=True)
        CACHE.write_bytes(pickle.dumps(result))
    decls, uses, errors = {}, {}, {}
    for k, (_, (d, u, e)) in result.items():
        for place, row in d.items():
            if place[0] in data and ('?' not in row[0] or place not in decls):
                decls[place] = row
        uses.update({p: f for p, f in u.items() if p[0] in data})
        if e:
            errors[k] = e
    return decls, uses, errors


class Text:
    """The files' lines, as bytes read as latin-1, so columns are clang's."""
    def __init__(self):
        self.files = {}

    def lines(self, path):
        if path not in self.files:
            self.files[path] = (ROOT / path).read_bytes().decode('latin-1').split('\n')
        return self.files[path]

    def at(self, place):
        return self.lines(place[0])[place[1] - 1][place[2] - 1:]


def find(decls, spec):
    t, _, f = spec.rpartition('.')
    hits = [p for p, (a, b, _) in decls.items() if (a, b) == (t, f)]
    if len(hits) != 1:
        others = sorted({a for a, b, _ in decls.values() if b == f})
        sys.exit('%s: %d fields of that name; `%s` is in: %s' % (spec, len(hits), f, ', '.join(others) or 'nothing'))
    return hits[0]


def main():
    args = sys.argv[1:]
    if not args or args[0] not in ('list', 'uses', 'rename'):
        sys.exit(__doc__)
    decls, uses, errors = load()
    how = {p: k for p, (_, k) in uses.items()}
    uses = {p: f for p, (f, _) in uses.items()}
    text, by_field = Text(), collections.defaultdict(list)
    for place, f in uses.items():
        by_field[f].append(place)
    if errors:
        print('clang reported %d errors in %d files; uses on those lines may be missing:' %
              (sum(map(len, errors.values())), len(errors)), file=sys.stderr)
        for k, e in sorted(errors.items())[:10]:
            print('  ' + e[0], file=sys.stderr)

    if args[0] == 'list':
        want, full = [a for a in args[1:] if a != '--all'], '--all' in args
        for place, (t, f, ctype) in sorted(decls.items()):
            if (want and t.split('/')[0] not in want) or not (full or OFFSET.fullmatch(f) or f.startswith('unk')):
                continue
            kinds = collections.Counter(how[p] for p in by_field[place])
            print(f"{place[0]}:{place[1]}\t{t}.{f}\t{ctype.split(chr(39))[0]}\t{kinds[' ']}/{kinds['=']}/{kinds['&']}")
        return
    if args[0] == 'uses':
        for spec in args[1:]:
            place = find(decls, spec)
            print('%s:%d: %s' % (place[0], place[1], text.lines(place[0])[place[1] - 1].strip()))
            for p in sorted(by_field[place]):
                print('  %s:%d: %s %s' % (p[0], p[1], how[p],
                                          text.lines(p[0])[p[1] - 1].strip()))
        return

    taken = collections.defaultdict(set)
    for t, f, _ in decls.values():
        taken[t].add(f)
    edits, batch, seen, problems = [], [], set(), []
    for n, l in enumerate(pathlib.Path(args[1]).read_text(encoding='utf-8').splitlines(), 1):
        if not l.strip() or l.startswith('#'):
            continue
        spec, new = [x.strip() for x in l.split('\t')[:2]]
        place = find(decls, spec)
        t, _, old = spec.rpartition('.')
        if not re.fullmatch(r'[A-Za-z_]\w*', new):
            problems.append(f'line {n}: {new!r} is not a C identifier')
        if spec in seen or new in taken[t]:
            problems.append(f'line {n}: {spec} twice, or {t} already has {new}')
        seen.add(spec)
        taken[t].add(new)
        batch.append((t, old, new))
        for p in [place] + by_field[place]:
            if not re.match(re.escape(old) + r'\b', text.at(p)):
                problems.append(f'line {n}: {p[0]}:{p[1]} does not spell {old} there (a macro builds the name?)')
            edits.append((p, old, new, p == place))
    if problems:
        sys.exit('\n'.join(problems))
    # clang drops a `sizeof(p->x)` in an array's size: a member it doesn't show is taken by its name alone
    owners = collections.defaultdict(set)
    for p, (t, f, _) in decls.items():
        owners[f].add((t, p))
    unseen = re.compile(r'(?:->|\.)(%s)\b' % '|'.join(sorted({re.escape(o) for _, o, _ in batch})))
    wanted = {(t, old): new for t, old, new in batch}
    for path in sorted({p[0] for p in decls} | {p[0] for p in uses}):
        for i, s in enumerate(text.lines(path)):
            for m in unseen.finditer(s.split('//')[0]):
                place = (path, i + 1, m.start(1) + 1)
                if place in uses or s[:m.start()].count('"') % 2:
                    continue
                own = {(t, m[1]) for t, _ in owners[m[1]]}
                if len(own) == 1:
                    edits.append((place, m[1], wanted[own.pop()], False))
                else:
                    print('%s:%d: clang does not say whose %s this is' % (path, i + 1, m[1]))
    for (path, line, col), old, new, is_decl in sorted(set(edits), key=lambda e: e[0], reverse=True):
        lines = text.lines(path)
        s = lines[line - 1]
        tail = s[col - 1 + len(old):]
        grow = len(new) - len(old)
        m = re.match(r'([^/]*?)( +)(//.*)', tail) if is_decl else None
        if m and grow:                           # keep the trailing comment in its column
            tail = m[1] + ' ' * max(1, len(m[2]) - grow) + m[3]
        lines[line - 1] = s[:col - 1] + new + tail
    # Comments: a name in one is taken for the field its own line uses or declares, else a field of the
    # struct the comment sits in, else the one struct with a field of that name the file uses.
    renamed = {(t, old): new for t, old, new in batch}
    on_line, in_file = collections.defaultdict(set), collections.defaultdict(set)
    for p, f in list(uses.items()) + [(p, p) for p in decls]:
        t, old, _ = decls[f]
        on_line[p[0], p[1], old].add((t, old))
        in_file[p[0], old].add((t, old))
    inside = collections.defaultdict(list)       # file -> (line, type) of each declaration, in order
    for p, (t, _, _) in sorted(decls.items()):
        inside[p[0]].append((p[1], t))
    old_names = re.compile(r'(?<![\w>])(?<![^.]\.)((?:(\w+)(?:\.|->))?)(%s)(?!\w)' %
                           '|'.join(sorted({re.escape(o) for _, o, _ in batch}, key=len, reverse=True)))
    left, bases = 0, {'u8', 's8', 'f32', 'f64', 'u16', 's16', 'u32', 's32', 'u64', 's64'}
    for path in sorted({p.relative_to(ROOT).as_posix() for p in sources() if p.suffix in ('.c', '.h', '.inc')}):
        lines, near = text.lines(path), inside.get(path, [])
        loose = {m[0] for i, s in enumerate(lines)          # parameters, locals and types named like a field
                 for m in re.finditer(r'(?<![\w.>])[a-z]+[0-9A-F]+\b', s.split('//')[0])
                 if (path, i + 1, m.start() + 1) not in decls}
        last = None                              # the type of the declaration above, while comments follow it
        here = dict(near)
        for i, s in enumerate(lines):
            last = here.get(i + 1) or (last if s.lstrip().startswith('//') else None)
            a = s.find('//')
            if a < 0 or not old_names.search(s, a):
                continue

            def swap(m):
                nonlocal left
                old = m[3]
                if old.isalpha() and old.islower() and not m[1]:          # a plain word, not the field
                    return m[0]
                if m[2] in taken:                # Type.field: that struct's or nothing
                    return m[1] + renamed.get((m[2], old), old)
                if old in bases:
                    return m[0]
                picks = on_line.get((path, i + 1, old)) or \
                    ({(last, old)} if last and old in taken[last] else None) or in_file.get((path, old)) or set()
                if old not in loose and len(picks) == 1 and next(iter(picks)) in renamed:
                    return m[1] + renamed[next(iter(picks))]
                if any(k in renamed for k in picks) or not picks and OFFSET.fullmatch(old):
                    left += 1
                    print('%s:%d: comment says %s: %s?' % (path, i + 1, old, ' or '.join(
                        sorted('%s.%s' % (t, renamed.get((t, o), o)) for t, o in picks)) or 'whose'))
                return m[0]
            lines[i] = s[:a] + old_names.sub(swap, s[a:])
    if left:
        print('%d mentions in comments left for you' % left)
    for path, lines in text.files.items():
        new = '\n'.join(lines).encode('latin-1')
        if new != (ROOT / path).read_bytes():
            (ROOT / path).write_bytes(new)
    print('%d fields renamed, %d places' % (len(batch), len(set(edits))))


if __name__ == '__main__':
    main()
