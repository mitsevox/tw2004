"""What still has no name, per file (docs/style.md, "Names").
    python tools/naming/unnamed.py                 counts for every file, most first
    python tools/naming/unnamed.py <files>         the names themselves, with their lines
Fields: struct fields in the file named by their offset (`n14`, `fF08`), plus how many are `unkXXX`
(right only for bytes no code touches, so those are listed apart).
Globals and functions: `lbl_` and `fn_` names a file defines or a header declares, so one declared in
a header and defined in a .c file is in both rows; the total counts each name once.
Not found: names whose offset ends a word (`uFlagsEF0`), parameters and locals."""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
COMMENT = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', re.S)
AGGREGATE = re.compile(r'\b(?:struct|union)\b[^;{}()]*\{')
OFFSET = re.compile(r'(?:[a-z]|a[a-z]|pp|pfn|sz|pad|field_?|_)_?[0-9A-F]{1,4}')
# the declared names of a member line: before an array size, a `,`, a `:` width, a `;`
# or the `)(` of a function pointer
FIELD = re.compile(r'(\w+)\s*(?:\[[^\]]*\]\s*)*(?=[;,:]|\)\s*\()')
LABEL = re.compile(r'\b(?:lbl|fn)_[0-9A-Fa-f]{8}\w*')


def blank(m):
    return re.sub(r'[^\n]', ' ', m.group(0))


def bodies(text):
    """(start, end) of every outermost struct or union body."""
    end = 0
    for m in AGGREGATE.finditer(text):
        if m.start() < end:
            continue
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {'{': 1, '}': -1}.get(text[i], 0)
            i += 1
        end = i
        yield m.end(), i


def scan(path):
    """{'field': [(line, name)], 'unk': ..., 'global': ..., 'function': ...}"""
    text = COMMENT.sub(blank, path.read_text(encoding='utf-8', errors='replace'))
    out = {'field': [], 'unk': [], 'global': [], 'function': []}
    for a, b in bodies(text):
        for m in FIELD.finditer(text, a, b):
            kind = 'unk' if m[1].startswith('unk') else 'field' if OFFSET.fullmatch(m[1]) else None
            if kind:
                out[kind].append((text.count('\n', 0, m.start()) + 1, m[1]))
    depth, seen = 0, set()
    for n, line in enumerate(text.split('\n'), 1):
        if depth == 0 and not line.startswith((' ', '\t', '#', '}')):
            # the declared name is the first label outside an initializer
            m = LABEL.search(line.split('=')[0])
            # a .c file's prototype of a function defined elsewhere isn't its own
            prototype = path.suffix == '.c' and m and m[0][0] == 'f' and line.rstrip().endswith(';')
            if m and not prototype and m[0] not in seen:
                seen.add(m[0])
                out['function' if m[0].startswith('fn') else 'global'].append((n, m[0]))
        depth += line.count('{') - line.count('}')
    return out


def main():
    args = sys.argv[1:]
    if any(a.startswith('-') for a in args):
        sys.exit(__doc__)
    if args:
        for a in args:
            for kind, rows in scan(pathlib.Path(a)).items():
                for line, name in rows:
                    print(f'{a}:{line}: {kind} {name}')
        return
    rows, names = [], {'global': set(), 'function': set()}
    for top in ('include', 'src'):
        for p in sorted((ROOT / top).rglob('*.[ch]')):
            found = scan(p)
            c = {k: len(v) for k, v in found.items()}
            for k in names:
                names[k] |= {name for _, name in found[k]}
            if c['field'] + c['global'] + c['function']:
                rows.append((c, p.relative_to(ROOT).as_posix()))
    rows.sort(key=lambda r: -(r[0]['field'] + r[0]['global'] + r[0]['function']))
    print('fields globals functions (unk)  file')
    for c, p in rows:
        print(f"{c['field']:6} {c['global']:7} {c['function']:9} {c['unk']:5}  {p}")
    print(f"{sum(c['field'] for c, _ in rows):6} {len(names['global']):7} {len(names['function']):9} "
          f"{sum(c['unk'] for c, _ in rows):5}  total")


if __name__ == '__main__':
    main()
