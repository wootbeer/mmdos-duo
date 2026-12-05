"""List the routines of a game's decomp: where each starts, its size, whether the test scripts
reach it and whether it has been converted to C.

  python3 tools/inventory.py mm1|mm3 [coverage.bin] [--split N]

coverage.bin is what the rig writes with RIG_COV=file (one byte per code-segment offset).
With --split N the routines are also cut into N runs of about the same size, for sharing out work.
"""
import glob, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASM = {'mm1': 'decomp/mm1/MM.ASM', 'mm3': 'decomp/mm3/MM3.ASM'}
ENTRY = {'mm1': 0x5254, 'mm3': 0xD5B3}      # where `start` is


def routines(game):
    """(segment name, offset, label, lines of source) for every routine in the code segment."""
    lines = open(os.path.join(ROOT, ASM[game])).read().split('\n')
    out, sect = [], None
    for i, l in enumerate(lines):
        m = re.match(r'section (\w+)', l)
        if m:
            sect = m.group(1)
            if out and out[-1][4] is None:
                out[-1][4] = i
            continue
        m = re.match(r'^(sub_(?:code_|data_)?([0-9A-F]{4})|start):', l)
        if m:
            if out and out[-1][4] is None:
                out[-1][4] = i
            off = int(m.group(2), 16) if m.group(2) else ENTRY[game]
            out.append([sect, off, m.group(1), i, None])
    if out[-1][4] is None:
        out[-1][4] = len(lines)
    return out


def lifted(game):
    done = set()
    for p in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        for m in re.finditer(r'//\s*@lift\s+(?:([0-9A-Fa-f]{1,4}):)?([0-9A-Fa-f]{1,4})', open(p).read()):
            done.add(int(m.group(2), 16))
    return done


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    game = args[0]
    cov = open(args[1], 'rb').read() if len(args) > 1 else None
    split = int(sys.argv[sys.argv.index('--split') + 1]) if '--split' in sys.argv else 0
    rs = routines(game)
    done = lifted(game)
    rows = []
    for sect, off, label, a, b in rs:
        rows.append((sect, off, label, b - a, cov[off] if cov and off is not None and sect != 'data' else None, off in done))
    print('| routine | section | lines | reached by tests | in C |')
    print('|---|---|---|---|---|')
    for sect, off, label, n, hit, c in rows:
        print('| %s | %s | %d | %s | %s |' % (label, sect, n, '' if hit is None else ('yes' if hit else 'no'), 'yes' if c else ''))
    tot = sum(r[3] for r in rows)
    print('\n%d routines, %d lines; %d reached by the tests; %d in C' % (
        len(rows), tot, sum(1 for r in rows if r[4]), sum(1 for r in rows if r[5])))
    if split:
        print()
        per = tot / split
        cuts, acc, k = [], 0, 1
        for i, r in enumerate(rows):
            acc += r[3]
            if acc >= per * k and k < split:
                cuts.append(i + 1)
                k += 1
        bounds = [0] + cuts + [len(rows)]
        for j in range(len(bounds) - 1):
            part = rows[bounds[j]:bounds[j + 1]]
            print('part %d: %s .. %s, %d routines, %d lines' % (
                j + 1, part[0][2], part[-1][2], len(part), sum(r[3] for r in part)))


if __name__ == '__main__':
    main()
