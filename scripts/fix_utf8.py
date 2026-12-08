# Acrescenta _t aos textos com acento em Source/ (uso: python scripts/fix_utf8.py Source)
import pathlib, sys

BS = chr(92)
root = pathlib.Path(sys.argv[1])
total = 0
for f in list(root.rglob('*.cpp')) + list(root.rglob('*.h')):
    s = f.read_text(encoding='utf-8')
    out = []
    i = 0
    n = len(s)
    changed = 0
    while i < n:
        c = s[i]
        if s.startswith('//', i):
            j = s.find('\n', i)
            j = n if j < 0 else j
            out.append(s[i:j]); i = j; continue
        if s.startswith('/*', i):
            j = s.find('*/', i + 2) + 2
            out.append(s[i:j]); i = j; continue
        if c == "'" or c == '"':
            j = i + 1
            while s[j] != c:
                j += 2 if s[j] == BS else 1
            lit = s[i:j + 1]
            i = j + 1
            if c == '"' and any(ord(ch) > 127 for ch in lit) and not s.startswith('_t', i):
                lit += '_t'
                changed += 1
            out.append(lit); continue
        out.append(c); i += 1
    if changed:
        f.write_text(''.join(out), encoding='utf-8')
        print(f, changed)
        total += changed
print('total', total)
