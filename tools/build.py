"""Build MM.EXE / MM3.EXE from the decomp sources and check them against the originals.

  python3 tools/build.py [mm1] [mm3]        (both by default)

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
    names = sys.argv[1:] or list(games.GAMES)
    ok = all([build(n) for n in names])
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
