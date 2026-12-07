"""Widescreen "Wide" (docs/ENGINE.md, Phase 5): the client's own references for the wide test scripts.

  python3 tools/wide.py record [-j 3] [--dir ref/wide] [--client platform/mmdos-duo] [script ...]
  python3 tools/wide.py check  [-j 3] [--dir ref/wide] [--client platform/mmdos-duo] [script ...]
  python3 tools/wide.py gate   [-j 3] [--client platform/mmdos-duo] [script ...]
  python3 tools/wide.py crash  [-j 3] [--client platform/mmdos-duo] [script ...]

Wide changes play, so the rig (which plays as the original) has no reference for it: the client
is its own. Each script of tests/wide/ (copies of stage scripts) runs to 300 frames past its last
line with renderer = enhanced, widescreen = 2, --pokes (as the rig does the scripts' pokes) and
--fast, under SDL's dummy video and audio drivers:
    mmdos-duo GAME --frames N --script S --ini wide.ini --pokes --fast --state state.txt
              --shot shot.bmp --wav sound.wav
record keeps DIR/<script>/state.txt (the state trace) and hashes.txt (SHA-256 of the last
picture and of the sound); check runs them again and compares (exit 1 if any differs). DIR is
local (ref/ is in .gitignore): the traces come from your game files.
gate: the save-state check of Phase 4 with Wide on: a state saved at 35%, 70% and 93% of the run
and loaded gives the same state trace from there, the same last picture and the same sound's
tail as the run not interrupted, and saving changes nothing.
crash: every test script (tests/mm1_*, tests/mm3_*, the pokes too) with Wide on: each must run
to its last frame (they desync from their inputs: that is expected), with nothing on stderr but
SDL's notes (and the DOS layer's note of a file not there, which mm3_loop_fatal asks for).
"""
import argparse, concurrent.futures, glob, hashlib, os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INI = '[video]\nrenderer = enhanced\nwidescreen = 2\n'


def scripts(names, where='wide'):
    if names:
        base = os.path.join(ROOT, 'tests', 'wide') if where == 'wide' else os.path.join(ROOT, 'tests')
        return [n if os.sep in n else os.path.join(base, n if n.endswith('.txt') else n + '.txt') for n in names]
    if where == 'wide':
        return sorted(glob.glob(os.path.join(ROOT, 'tests', 'wide', '*.txt')))
    return sorted(glob.glob(os.path.join(ROOT, 'tests', 'mm1_*.txt')) + glob.glob(os.path.join(ROOT, 'tests', 'mm3_*.txt')))


def frames_for(path):
    m = 0
    for l in open(path):
        if l.startswith('#') or not l.split():
            continue
        m = max(m, int(l.split()[0]))
    return m + 300


def run(client, script, tmp, tag, n=None, more=()):
    """one run: its state trace (lines), the last picture's and the sound's bytes, stderr, return code"""
    name = os.path.basename(script)[:-4]
    ini = os.path.join(tmp, 'wide.ini')
    if not os.path.exists(ini):
        open(ini, 'w').write(INI)
    out = {k: os.path.join(tmp, '%s.%s.%s' % (name, tag, k)) for k in ('state', 'bmp', 'wav')}
    cmd = [client, name.split('_')[0], '--frames', str(n or frames_for(script)), '--script', script, '--ini', ini,
           '--pokes', '--fast', '--state', out['state'], '--shot', out['bmp'], '--wav', out['wav']] + list(more)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    p = subprocess.run(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    r = {'rc': p.returncode, 'err': p.stderr, 'out': p.stdout}
    for k, f in out.items():
        r[k] = open(f, 'rb').read() if os.path.exists(f) else None
        if os.path.exists(f):
            os.remove(f)
    return r


def sha(b):
    return hashlib.sha256(b).hexdigest() if b is not None else 'missing'


def trace(r, frm=-1):
    return [l for l in (r['state'] or b'').decode().splitlines() if not l.startswith('#') and int(l.split()[0]) >= frm]


def noise(err):
    """stderr but SDL's notes and the DOS layer's note of a file the game could not open (the game
    handles it: mm3_loop_fatal pokes a stage's name to one that is not there)"""
    return [l for l in err.splitlines() if l.strip() and not l.startswith(('INFO:', 'dos: cannot open'))]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('what', choices=('record', 'check', 'gate', 'crash'))
    ap.add_argument('-j', type=int, default=3)
    ap.add_argument('--dir', default=os.path.join(ROOT, 'ref', 'wide'))
    ap.add_argument('--client', default=os.path.join(ROOT, 'platform', 'mmdos-duo'))
    ap.add_argument('names', nargs='*')
    a = ap.parse_args()
    client = os.path.abspath(a.client)
    tmp = tempfile.mkdtemp(prefix='wide')
    bad = []

    def one(script):
        name = os.path.basename(script)[:-4]
        if a.what in ('record', 'check'):
            r = run(client, script, tmp, a.what)
            st = '\n'.join(trace(r)) + '\n'
            hashes = 'shot %s\nsound %s\n' % (sha(r['bmp']), sha(r['wav']))
            d = os.path.join(a.dir, name)
            if a.what == 'record':
                os.makedirs(d, exist_ok=True)
                open(os.path.join(d, 'state.txt'), 'w').write(st)
                open(os.path.join(d, 'hashes.txt'), 'w').write(hashes)
                return '%s: recorded, %d game frames' % (name, len(st.splitlines()))
            try:
                ref_st, ref_h = open(os.path.join(d, 'state.txt')).read(), open(os.path.join(d, 'hashes.txt')).read()
            except OSError:
                bad.append(name)
                return '%s: no reference (record first)' % name
            if ref_st == st and ref_h == hashes:
                return '%s: same, %d game frames' % (name, len(st.splitlines()))
            bad.append(name)
            a_, b_ = ref_st.splitlines(), st.splitlines()
            k = next((i for i in range(min(len(a_), len(b_))) if a_[i] != b_[i]), min(len(a_), len(b_)))
            return '%s: DIFFERS (state from line %d%s)' % (name, k + 1, '' if ref_h == hashes else '; shot or sound')
        if a.what == 'crash':
            r = run(client, script, tmp, 'crash', more=())
            n = frames_for(script)
            ok = r['rc'] == 0 and ('frames %d' % n) in r['out'] and not noise(r['err'])
            if not ok:
                bad.append(name)
            return '%s: %s rc=%d %s %s' % (name, 'ok' if ok else 'FAILED', r['rc'], r['out'].strip()[-60:], ' | '.join(noise(r['err']))[:200])
        # gate
        n = frames_for(script)
        full = run(client, script, tmp, 'full', n)
        out = []
        for fr in (0.35, 0.7, 0.93):
            F = int(n * fr)
            sav = os.path.join(tmp, '%s.%d.sav' % (name, F))
            s = run(client, script, tmp, 'save%d' % F, n, ['--save-at', str(F), sav])
            same = all(s[k] == full[k] for k in ('bmp', 'wav', 'state'))
            ld = run(client, script, tmp, 'load%d' % F, n, ['--load', sav])
            if os.path.exists(sav):
                os.remove(sav)
            ok_st = ld['state'] is not None and trace(ld) == trace(full, F)
            ok_shot = ld['bmp'] == full['bmp']
            ok_wav = ld['wav'] is not None and full['wav'] is not None and full['wav'][44:].endswith(ld['wav'][44:])
            good = same and ok_st and ok_shot and ok_wav
            if not good:
                bad.append('%s@%d' % (name, F))
            out.append('%s F=%d save_same=%d state=%d (%d lines) shot=%d sound=%d %s' %
                       (name, F, same, ok_st, len(trace(full, F)), ok_shot, ok_wav, '' if good else ' | '.join(noise(ld['err']))[:200]))
        return '\n'.join(out)

    todo = scripts(a.names, 'tests' if a.what == 'crash' else 'wide')
    with concurrent.futures.ThreadPoolExecutor(a.j) as ex:
        for line in ex.map(one, todo):
            print(line, flush=True)
    shutil.rmtree(tmp, ignore_errors=True)
    print('%d of %d %s' % (len(bad), len(todo), 'differ' if a.what in ('check', 'gate') else 'failed' if a.what == 'crash' else 'not recorded'))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
