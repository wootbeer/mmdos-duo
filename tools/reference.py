"""Reference results of the C build (rig -c) for every test script, and checks against them.

  python3 tools/reference.py record [-j 3] [--dir ref] [--rig rig/rig] [script ...]
  python3 tools/reference.py check  [-j 3] [--dir ref] [--rig rig/rig] [script ...]
  python3 tools/reference.py pacing [--dir ref] [--markdown]

record runs each script (tests/mm1_*.txt, tests/mm3_*.txt; to 300 frames past its last line, as
tools/verify.sh) with
    rig -c -g GAME -H -S state.txt -A speaker.txt
and keeps, in DIR/<script>/:
    state.txt    the state trace: display frame, game frame, digest at each game frame end (-S)
    screen.txt   the screen hash at each display frame end (-H: 320x200 RGB, or the text screen)
    speaker.txt  the speaker's events: time in us, on (gate and data), PIT 2 divisor (-A)
    run.txt      the command line and the rig's last line (frames, instructions, video mode)
These come from your game files: DIR is local (ref/ is in .gitignore). DIR/MANIFEST lists a
SHA-256 of each file, the commit and whether the tree had changes.
check runs the same again (into a temporary directory) and compares each file, naming the first
difference: exit 1 if any script differs. Use it on another build (--rig) or after a change.
pacing reads the state traces: how many display frames (retraces) each game frame took, by
script, card and game (docs/ENGINE.md, "Measurements"): 0 means the next game frame ended
before the next retrace; 4-8 are the games' deliberate waits (READY, boss intros, deaths); a gap
over 8 display frames is a menu, pause or load, counted as a break and left out.
Runs at most -j rig processes at once (default 3).
"""
import argparse, concurrent.futures, glob, hashlib, os, re, shutil, subprocess, sys, tempfile
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = {'mm1': 'MM.EXE', 'mm3': 'MM3.EXE'}
FILES = ('state.txt', 'screen.txt', 'speaker.txt', 'run.txt')


def scripts(names):
    if names:
        return [os.path.join(ROOT, 'tests', n if n.endswith('.txt') else n + '.txt') for n in names]
    return sorted(glob.glob(os.path.join(ROOT, 'tests', 'mm1_*.txt')) + glob.glob(os.path.join(ROOT, 'tests', 'mm3_*.txt')))


def frames_for(path):
    m = 0
    for l in open(path):
        if l.startswith('#') or not l.split():
            continue
        m = max(m, int(l.split()[0]))
    return m + 300


def run(rig, script, out):
    name = os.path.basename(script)[:-4]
    game = name.split('_')[0]
    gf = os.path.join(ROOT, 'gamefiles', game)
    os.makedirs(out, exist_ok=True)
    cmd = [rig, gf, os.path.join(gf, EXE[game]), '-f', str(frames_for(script)), '-i', script, '-g', game, '-c', '-H',
           '-S', os.path.join(out, 'state.txt'), '-A', os.path.join(out, 'speaker.txt')]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    lines = p.stdout.split('\n')
    with open(os.path.join(out, 'screen.txt'), 'w') as f:
        for l in lines:
            if l.startswith('H '):
                f.write(l + '\n')
    last = [l for l in lines if l.startswith('frames ') or l.startswith('exited ')]
    with open(os.path.join(out, 'run.txt'), 'w') as f:
        rel = [os.path.relpath(c, ROOT) if os.path.isabs(c) else c for c in cmd]
        rel[0] = 'rig'
        f.write(' '.join(rel).replace(out + os.sep, '') + '\n')
        f.write('exit %d\n' % p.returncode)
        for l in last:
            f.write(l + '\n')
    return name, p.returncode


def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()


def first_diff(a, b):
    la, lb = open(a).read().split('\n'), open(b).read().split('\n')
    for i in range(max(len(la), len(lb))):
        x = la[i] if i < len(la) else '<end>'
        y = lb[i] if i < len(lb) else '<end>'
        if x != y:
            return i + 1, x, y
    return None


def git_state():
    try:
        c = subprocess.run(['git', 'rev-parse', 'HEAD'], cwd=ROOT, capture_output=True, text=True).stdout.strip()
        d = subprocess.run(['git', 'status', '--porcelain', '--untracked-files=no'], cwd=ROOT, capture_output=True, text=True).stdout.strip()
        return c + (' (with changes)' if d else '')
    except OSError:
        return '?'


def record(a):
    todo = scripts(a.scripts)
    with concurrent.futures.ThreadPoolExecutor(a.j) as ex:
        for name, rc in ex.map(lambda s: run(a.rig, s, os.path.join(a.dir, os.path.basename(s)[:-4])), todo):
            print('%-32s %s' % (name, 'ok' if rc == 0 else 'rig exit %d' % rc), flush=True)
    names = sorted(d for d in os.listdir(a.dir) if os.path.isdir(os.path.join(a.dir, d)))
    with open(os.path.join(a.dir, 'MANIFEST'), 'w') as f:
        f.write('# reference results (rig -c), from %s\n' % git_state())
        for n in names:
            for fn in FILES:
                p = os.path.join(a.dir, n, fn)
                if os.path.exists(p):
                    f.write('%s  %s/%s\n' % (sha(p), n, fn))
    print('%d scripts in %s' % (len(names), a.dir))
    return 0


def check(a):
    todo = scripts(a.scripts)
    tmp = tempfile.mkdtemp(prefix='refcheck')
    bad = 0
    try:
        def one(s):
            name = os.path.basename(s)[:-4]
            run(a.rig, s, os.path.join(tmp, name))
            out = []
            for fn in FILES:
                ref, new = os.path.join(a.dir, name, fn), os.path.join(tmp, name, fn)
                if not os.path.exists(ref):
                    out.append('%s: no reference' % fn)
                    continue
                if fn == 'run.txt':
                    continue        # the command line names the temporary directory
                d = first_diff(ref, new)
                if d:
                    out.append('%s line %d: reference %r, now %r' % (fn, d[0], d[1][:60], d[2][:60]))
            return name, out
        with concurrent.futures.ThreadPoolExecutor(a.j) as ex:
            for name, out in ex.map(one, todo):
                print('%-32s %s' % (name, 'same' if not out else 'DIFFERS'), flush=True)
                for o in out:
                    print('    ' + o)
                bad += bool(out)
    finally:
        shutil.rmtree(tmp)
    print('%d of %d scripts differ' % (bad, len(todo)))
    return 1 if bad else 0


# the card each script plays on. The setup screens' TANDY choice gives the CGA driver in both
# games; the Tandy drivers run only where a script patches them in (and VGA is the EGA driver)
CARDS = {'mm1_p1_tandy': 'Tandy', 'mm1_p1_menu_tandy': 'Tandy', 'mm3_p1_tandy': 'CGA+Tandy',
         'mm3_p1_cga_options': 'CGA+Tandy'}


def card_of(name):
    if name in CARDS:
        return CARDS[name]
    for k, c in (('tandy', 'CGA'), ('cga', 'CGA'), ('vga', 'VGA')):
        if k in name:
            return c
    return 'EGA'


def pacing(a):
    rows = []
    total = defaultdict(Counter)
    for n in sorted(os.listdir(a.dir)):
        st = os.path.join(a.dir, n, 'state.txt')
        if not os.path.exists(st):
            continue
        disp = [int(l.split()[0]) for l in open(st) if l[0] != '#' and l.strip()]
        c = Counter()
        breaks = 0
        for x, y in zip(disp, disp[1:]):
            d = y - x
            if d > 8:           # a pause, menu or load between game frames, not pacing
                breaks += 1
                continue
            c[d] += 1
        game = n.split('_')[0]
        card = card_of(n)
        rows.append((n, game, card, len(disp), c, breaks))
        total[(game, card)].update(c)

    def fmt(c):
        n = sum(c.values()) or 1
        mean = sum(k * v for k, v in c.items()) / n
        b = Counter()
        for k, v in c.items():
            b[k if k < 4 else 4] += v
        cols = ' '.join('%s:%.1f%%' % ('4-8' if k == 4 else k, 100.0 * b[k] / n) for k in sorted(b))
        return mean, cols
    if a.markdown:
        print('| Game | Card | Game frames | Retraces per game frame (share) | Mean |')
        print('|---|---|---|---|---|')
        for (g, cd), c in sorted(total.items()):
            m, cols = fmt(c)
            print('| %s | %s | %d | %s | %.3f |' % (g.upper(), cd, sum(c.values()), cols, m))
        print()
        print('| Script | Card | Game frames | Retraces per game frame (share) | Mean | Breaks |')
        print('|---|---|---|---|---|---|')
        for n, g, cd, nf, c, br in rows:
            m, cols = fmt(c)
            print('| %s | %s | %d | %s | %.3f | %d |' % (n, cd, nf, cols, m, br))
        return 0
    for n, g, cd, nf, c, br in rows:
        m, cols = fmt(c)
        print('%-30s %-5s %6d frames  mean %.3f  %s  (%d breaks)' % (n, cd, nf, m, cols, br))
    print()
    for (g, cd), c in sorted(total.items()):
        m, cols = fmt(c)
        print('%s %-5s %6d frames  mean %.3f  %s' % (g, cd, sum(c.values()), m, cols))
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('mode', choices=('record', 'check', 'pacing'))
    p.add_argument('scripts', nargs='*')
    p.add_argument('-j', type=int, default=3)
    p.add_argument('--dir', default=os.path.join(ROOT, 'ref'))
    p.add_argument('--rig', default=os.path.join(ROOT, 'rig', 'rig'))
    p.add_argument('--markdown', action='store_true')
    a = p.parse_args()
    a.dir = os.path.abspath(a.dir)
    a.rig = os.path.abspath(a.rig)
    if a.mode != 'pacing':
        if a.rig == os.path.join(ROOT, 'rig', 'rig'):
            subprocess.run(['make', '-s', '-C', os.path.join(ROOT, 'rig')], stdout=subprocess.DEVNULL, check=True)
        os.makedirs(a.dir, exist_ok=True)
    return {'record': record, 'check': check, 'pacing': pacing}[a.mode](a)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except BrokenPipeError:
        pass
