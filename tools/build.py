"""Build MM.EXE / MM3.EXE from the decomp sources and check them against the originals.

  python3 tools/build.py [mm1] [mm3] [--dir GAMEFILES]       (both by default)

The assembly is not in the repo: it is the games' own code. When decomp/<game> has none, it is
made first from your copy of the game (gamefiles/<game>, or GAMEFILES/<game>) with
tools/gen_asm.py, gen_stub.py and (MM1) gen_overlay.py, which need the capstone module
(pip install capstone).

Needs Python 3 and NASM (2.15 or newer) on the PATH. Output goes to build/<game>/:
  <EXE>           the packed executable, as shipped
  unpacked.exe    the same program without EXEPACK (handy for debuggers)
  <NAME>.BIN      (mm1) the stage overlays, from decomp/mm1/overlays/<NAME>.ASM
The SHA-1 of the packed file (and of each overlay) is compared with the original's.
"""
import hashlib, os, struct, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mz, games

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def nasm(src, out):
    r = subprocess.run(['nasm', '-f', 'bin', '-O0', '-o', out, os.path.basename(src)],
                       cwd=os.path.dirname(src), capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr)
        raise SystemExit('nasm failed on %s' % src)
    return open(out, 'rb').read()


def unpacked_exe(image, relocs, h):
    n = len(relocs)
    hsize = (28 + 4 * n + 511) // 512 * 512
    total = hsize + len(image)
    hdr = bytearray(hsize)
    struct.pack_into('<2s13H', hdr, 0, b'MZ', total % 512, (total + 511) // 512, n, hsize // 16,
                     h['minalloc'], h['maxalloc'], h['ss'], h['sp'], 0, h['ip'], h['cs'], 28, 0)
    for i, (o, s) in enumerate(relocs):
        struct.pack_into('<HH', hdr, 28 + 4 * i, o, s)
    return bytes(hdr) + image


def find_file(folder, name):
    """name in folder, in any letter case"""
    if os.path.isdir(folder):
        for f in os.listdir(folder):
            if f.lower() == name.lower():
                return os.path.join(folder, f)
    return None


def make_sources(game, gamefiles):
    """generate decomp/<game>'s assembly from the game files if it is missing: 1 if it is there"""
    g = games.GAMES[game]
    src = os.path.join(ROOT, 'decomp', game)
    want = [g['asm'], 'EXEPACK.ASM'] + ['overlays/%s.ASM' % n for n in g.get('overlays', {})]
    if all(os.path.exists(os.path.join(src, w)) for w in want):
        return 1
    folder = os.path.join(gamefiles, game)
    exe = find_file(folder, g['exe'])
    bins = {n: find_file(folder, n + '.BIN') for n in g.get('overlays', {})}
    if not exe or None in bins.values():
        print('%-4s no assembly yet, and no game files in %s to make it from' % (game, folder))
        return 0
    os.makedirs(src, exist_ok=True)
    tools = os.path.dirname(os.path.abspath(__file__))
    run = lambda *a: subprocess.run([sys.executable, os.path.join(tools, a[0])] + list(a[1:]), check=True)
    run('gen_asm.py', game, exe)
    run('gen_stub.py', game, exe)
    if bins:
        run('gen_overlay.py', '--dir', os.path.dirname(next(iter(bins.values()))))
    return 1


def build(game):
    g = games.GAMES[game]
    h = g['exe_hdr']
    src = os.path.join(ROOT, 'decomp', game)
    out = os.path.join(ROOT, 'build', game)
    os.makedirs(out, exist_ok=True)
    blob = nasm(os.path.join(src, g['asm']), os.path.join(out, 'image.bin'))
    k = blob.rfind(b'RELOCS')
    n = struct.unpack('<H', blob[k + 6:k + 8])[0]
    assert k + 8 + 4 * n == len(blob), 'relocation table not at the end'
    image = blob[:k]
    relocs = [struct.unpack('<HH', blob[k + 8 + 4 * i:k + 12 + 4 * i]) for i in range(n)]
    stub = nasm(os.path.join(src, 'EXEPACK.ASM'), os.path.join(out, 'stub.bin'))
    os.remove(os.path.join(out, 'image.bin')); os.remove(os.path.join(out, 'stub.bin'))
    u = mz.Unpacked(image, relocs, h['cs'], h['ip'], h['ss'], h['sp'], h['hdr_len'], stub,
                    h['minalloc'], h['maxalloc'], h['true_len'])
    exe = mz.pack(u)
    open(os.path.join(out, g['exe']), 'wb').write(exe)
    open(os.path.join(out, 'unpacked.exe'), 'wb').write(unpacked_exe(image, relocs, h))
    sha = hashlib.sha1(exe).hexdigest()
    ok = sha == g['sha1']
    print('%-4s %-9s %6d bytes  sha1 %s  %s' % (game, g['exe'], len(exe), sha, 'MATCH' if ok else 'DIFFERS'))
    for name, want in g.get('overlays', {}).items():
        ok = build_overlay(game, name, want) and ok
    return ok


def build_overlay(game, name, want):
    """A stage overlay: flat code, assembled as is."""
    out = os.path.join(ROOT, 'build', game)
    data = nasm(os.path.join(ROOT, 'decomp', game, 'overlays', name + '.ASM'), os.path.join(out, name + '.BIN'))
    sha = hashlib.sha1(data).hexdigest()
    ok = sha == want
    print('%-4s %-9s %6d bytes  sha1 %s  %s' % (game, name + '.BIN', len(data), sha, 'MATCH' if ok else 'DIFFERS'))
    return ok


def main():
    args = sys.argv[1:]
    gamefiles = os.path.join(ROOT, 'gamefiles')
    if '--dir' in args:
        k = args.index('--dir')
        gamefiles = args[k + 1]
        del args[k:k + 2]
    names = args or list(games.GAMES)
    ok = all([make_sources(n, gamefiles) and build(n) for n in names])
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
