"""Sum up RIG_WRITERS reports: who writes which part of a game's memory.

  RIG_WRITERS=w1.txt rig/rig gamefiles/mm1 gamefiles/mm1/MM.EXE -f N -i tests/mm1_ega.txt -g mm1
  python3 tools/writers.py mm1 w1.txt w2.txt ...     [--bytes] [--min N]

The rig puts each byte's last write down to the innermost converted routine running (the original
running; see rig/verify.c). This merges several runs (several cards and stages) and prints the
regions of the game's memory, relative to the load segment, with the kinds of code that wrote them:
  game     the game's logic (objects, player, weapons, the stage, the main loop, ...)
  driver   the video drivers (MM1 vdrv_*.c; MM3 video_*.c, cga_setup.c)
  load     the file loaders (MM1 stage_files.c, asset_load.c; MM3 level_files.c)
  dos      a BIOS/DOS call (a file read into a buffer, a vector set)
  isr      the timer and keyboard interrupts
  none     outside any converted routine (start-up)
and the routines that wrote most of it. Each byte gets one label: game (and game+driver when
both wrote it), driver, isr, loaded (only loaders or DOS), image (only the EXE's own start-up);
--raw keeps the sets of kinds instead. With --min N, regions under N bytes merge into their
neighbours' lines (default 16). The table in docs/ENGINE.md ("State digest") was made from this.
"""
import glob, os, re, sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

DRIVER = {'mm1': ('vdrv_',), 'mm3': ('video_', 'cga_setup.c')}
LOADER = {'mm1': ('stage_files.c', 'asset_load.c'), 'mm3': ('level_files.c',)}
ISR = {'pit_isr', 'keyboard_isr', 'timer_isr', 'kb_isr'}


def routine_files(game):
    """the source file of each @lift routine, by its name"""
    out = {}
    for path in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        if os.path.basename(path) == 'lifted.c':
            continue
        lines = open(path).read().split('\n')
        for i, l in enumerate(lines):
            if '@lift' not in l:
                continue
            for k in range(i + 1, min(i + 10, len(lines))):
                m = re.match(r'\s*void\s+(\w+)\s*\(\s*void\s*\)', lines[k])
                if m:
                    out[m.group(1)] = os.path.basename(path)
                    break
    return out


def kind(game, files, name):
    dos = name.startswith('dos:')
    base = name[4:] if dos else name
    base = base.split('@')[0]
    if dos:
        return 'dos'
    if base == '-':
        return 'none'
    if base in ISR:
        return 'isr'
    f = files.get(base, '?')
    if f.startswith(DRIVER[game]) or f in DRIVER[game]:
        return 'driver'
    if f in LOADER[game]:
        return 'load'
    return 'game'


def label(ks):
    """one label for a byte from the kinds of code that wrote it"""
    if 'game' in ks and 'driver' in ks:
        return 'game+driver'
    for k in ('game', 'driver', 'isr', 'load', 'dos', 'none'):
        if k in ks:
            return {'none': 'image', 'dos': 'loaded', 'load': 'loaded'}.get(k, k)


def main():
    args = sys.argv[1:]
    minlen = 16
    raw = '--raw' in args
    if raw:
        args.remove('--raw')
    if '--min' in args:
        i = args.index('--min'); minlen = int(args[i + 1]); del args[i:i + 2]
    game, reports = args[0], args[1:]
    files = routine_files(game)
    kinds = defaultdict(set)          # rel offset -> kinds
    who = defaultdict(Counter)        # rel offset -> writer names (bytes)
    for r in reports:
        for l in open(r):
            if not l.startswith('W '):
                continue
            _, lin, rel, n, multi, name = l.split()
            rel = int(rel.replace('+', ''), 16) if rel[0] == '+' else -int(rel[1:], 16)
            k = kind(game, files, name)
            for a in range(rel, rel + int(n)):
                kinds[a].add(k)
                who[a][name] += 1
    if not raw:
        for a, ks in kinds.items():
            kinds[a] = {label(ks)}
    addrs = sorted(kinds)
    # runs of the same set of kinds
    runs = []
    for a in addrs:
        ks = frozenset(kinds[a])
        if runs and runs[-1][1] == a and runs[-1][2] == ks:
            runs[-1][1] = a + 1
            runs[-1][3].update(who[a])
        else:
            runs.append([a, a + 1, ks, Counter(who[a])])
    # small runs merge into the one before when adjacent
    merged = []
    for r in runs:
        if merged and r[1] - r[0] < minlen and merged[-1][1] == r[0]:
            m = merged[-1]
            m[1] = r[1]; m[2] = m[2] | r[2]; m[3].update(r[3])
        else:
            merged.append(r)
    for a, b, ks, c in merged:
        top = ', '.join('%s' % n for n, _ in c.most_common(4))
        sa = ('-%05X' % -a) if a < 0 else '%05X' % a
        print('%s-%05X %6d  %-22s %s' % (sa, b - 1 if b > 0 else 0, b - a, '+'.join(sorted(ks)), top))


if __name__ == '__main__':
    main()
