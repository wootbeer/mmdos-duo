"""Compare the timing of rig -c (the C) with the original's: the screens at every frame.

  python3 tools/timing.py mm1|mm3 [script ...] [-j N] [-t seconds]

Runs each script (default: every tests/<game>_*.txt) to 300 frames past its last line, with the
original and with -c, hashing the screen at every frame (rig -H). For each script prints:
  same   the frames whose screen is the same as the original's at that frame
  lag    for the frames whose screen the original showed within 2 seconds either way, how far off
         (in frames) the nearest such frame is: the mean of the absolute values, and the worst
  first  the first frame that differs
TIMING_RIG=path runs the C with another build of the rig (to compare with an earlier version).
"""
import glob, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = {'mm1': 'MM.EXE', 'mm3': 'MM3.EXE'}


def frames_of(script):
    last = 0
    for l in open(script):
        f = l.split()
        if f and not l.startswith('#') and f[0].isdigit():
            last = max(last, int(f[0]))
    return last + 300


def hashes(game, script, c, timeout):
    gf = os.path.join(ROOT, 'gamefiles', game)
    rig = os.environ.get('TIMING_RIG', os.path.join(ROOT, 'rig', 'rig')) if c else os.path.join(ROOT, 'rig', 'rig')
    cmd = [rig, gf, os.path.join(gf, EXE[game]), '-f', str(frames_of(script)),
           '-i', script, '-g', game, '-H'] + (['-c'] if c else [])
    try:
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout).stdout
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode() if isinstance(e.stdout, bytes) else (e.stdout or '')
    h = {}
    for l in out.split('\n'):
        f = l.split()
        if len(f) == 3 and f[0] == 'H':
            h[int(f[1])] = f[2]
    return h


def compare(a, b, n):
    same = sum(1 for f in range(n) if f in b and a.get(f) == b[f])
    lags, first = [], None
    for f in range(n):
        if f not in b:
            continue
        if a.get(f) != b[f] and first is None:
            first = f
        for d in range(0, 121):
            if a.get(f - d) == b[f]:
                lags.append(-d); break
            if a.get(f + d) == b[f]:
                lags.append(d); break
    done = len(b)
    mean = sum(abs(x) for x in lags) / len(lags) if lags else 0
    worst = max(lags, key=abs) if lags else 0
    return same, done, mean, worst, first, len(lags)


def main():
    args = sys.argv[1:]
    jobs, timeout = 4, 900
    if '-j' in args:
        k = args.index('-j'); jobs = int(args[k + 1]); del args[k:k + 2]
    if '-t' in args:
        k = args.index('-t'); timeout = int(args[k + 1]); del args[k:k + 2]
    game = args[0]
    scripts = args[1:] or sorted(glob.glob(os.path.join(ROOT, 'tests', game + '_*.txt')))
    subprocess.run(['make', '-s', '-C', os.path.join(ROOT, 'rig')], check=True, stdout=subprocess.DEVNULL)
    work = [(s, c) for s in scripts for c in (0, 1)]
    with ThreadPoolExecutor(jobs) as ex:
        res = list(ex.map(lambda w: hashes(game, w[0], w[1], timeout), work))
    tot_same = tot = 0
    for i, s in enumerate(scripts):
        a, b = res[2 * i], res[2 * i + 1]
        n = min(frames_of(s), max(len(a), len(b)))       # both may stop early: the game exited
        same, done, mean, worst, first, nl = compare(a, b, n)
        tot_same += same; tot += n
        print('%-32s same %5d/%5d (%5.1f%%)%s  lag mean %5.2f worst %+4d (%d frames)  first %s' %
              (os.path.basename(s), same, n, 100.0 * same / n, '' if done >= n else ' [C stopped at %d]' % done,
               mean, worst, nl, first))
    print('all: same %d/%d (%.1f%%)' % (tot_same, tot, 100.0 * tot_same / tot))


if __name__ == '__main__':
    main()
