"""Both games link into one program. Give MM1's functions whose names MM3 also defines an mm1_ prefix.

  python3 tools/fix_clashes.py
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEF = re.compile(r'^(?!static)[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;{]*\)\s*$\n?\s*\{', re.M)


def defined(game):
    names = set()
    for p in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        if p.endswith('lifted.c'):
            continue
        names.update(DEF.findall(open(p).read()))
    return names


clash = sorted(n for n in defined('mm1') & defined('mm3') if n not in ('if', 'while', 'for', 'switch'))
for p in glob.glob(os.path.join(ROOT, 'game', 'mm1', '*.[ch]')):
    if p.endswith('lifted.c'):
        continue
    s = open(p).read()
    t = s
    for n in clash:
        t = re.sub(r'\b%s\b' % n, 'mm1_' + n, t)
    if t != s:
        open(p, 'w').write(t)
print('renamed in mm1:', ', '.join(clash) or 'nothing')
