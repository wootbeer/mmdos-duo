"""Help with replacement packs (docs/PACKS.md). Python 3 alone, nothing to install.

  python3 tools/packs.py status <pack folder>          what is dumped, replaced, left to do
  python3 tools/packs.py start  <pack folder> [N]      starting images: the dumped ones not yet
                                                       replaced, N times bigger (default 4), into
                                                       <pack folder>/start/
  python3 tools/packs.py sheet  <pack folder> [N]      one picture of every dumped image with its
                                                       hash under it, N times bigger (default 3):
                                                       <pack folder>/sheet.png

<pack folder> is a game's: packs/mm1 or packs/mm3 (the one holding dump/). The images all come
from your own game files: keep them to yourself.
"""
import os, re, struct, sys, zlib

HASH = re.compile(r'^([0-9a-f]{16})\.png$')


# ---- PNG: what the dump writes (8-bit RGBA, any filter) and plain RGBA out ----
def png_read(path):
    data = open(path, 'rb').read()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('not a PNG')
    pos, idat, w = 8, b'', None
    while pos < len(data):
        n, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b'IHDR':
            w, h, depth, ctype, _, _, inter = struct.unpack('>IIBBBBB', body)
            if depth != 8 or ctype not in (2, 6) or inter:
                return png_size(w, h)
        elif kind == b'IDAT':
            idat += body
        elif kind == b'IEND':
            break
    bpp = 4 if ctype == 6 else 3
    raw, stride, rows, prev = zlib.decompress(idat), w * bpp, [], bytearray(w * bpp)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * bpp:x * bpp + bpp]) + ((255,) if bpp == 3 else ()) for x in range(w)])
        prev = line
    return w, h, rows


def png_size(w, h):
    return w, h, None                   # read the size only (a kind this reader does not decode)


def png_write(path, w, h, rows):
    raw = b''.join(b'\0' + bytes(v for px in row for v in px) for row in rows)
    def chunk(kind, body):
        return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def png_dims(path):
    with open(path, 'rb') as f:
        head = f.read(24)
    if head[:8] != b'\x89PNG\r\n\x1a\n':
        return None
    return struct.unpack('>II', head[16:24])


# ---- the pack folder ----
def dumped(folder):
    """hash -> (kind, w, h) from dump/index.txt"""
    out = {}
    path = os.path.join(folder, 'dump', 'index.txt')
    if os.path.exists(path):
        for line in open(path):
            p = line.split()
            if len(p) == 3 and 'x' in p[2]:
                w, h = p[2].split('x')
                out[p[0]] = (p[1], int(w), int(h))
    return out


def replaced(folder):
    return {m.group(1) for f in os.listdir(folder) if (m := HASH.match(f))} if os.path.isdir(folder) else set()


def status(folder):
    d, r = dumped(folder), replaced(folder)
    todo = [h for h in d if h not in r]
    print(f'{len(d)} dumped ({sum(1 for v in d.values() if v[0] == "tile")} tiles, '
          f'{sum(1 for v in d.values() if v[0] != "tile")} sprites), {len(r)} replaced, {len(todo)} left to do')
    for h in sorted(r):
        dims = png_dims(os.path.join(folder, h + '.png'))
        if not dims:
            print(f'  {h}.png: not a PNG')
        elif h in d:
            _, w, ht = d[h]
            if dims[0] % w or dims[1] % ht or dims[0] // w != dims[1] // ht:
                print(f'  {h}.png: {dims[0]}x{dims[1]}, not a whole multiple of {w}x{ht} (it is stretched to fit)')
            elif dims[0] > 4096 or dims[1] > 4096:
                print(f'  {h}.png: over 4096 pixels, not used')
    stale = sorted(h for h in r if h not in d)
    if stale and d:
        print(f'  {len(stale)} replaced but not dumped yet (not seen while dumping, or another card\'s): '
              + ' '.join(stale[:8]) + (' ...' if len(stale) > 8 else ''))


def start(folder, n):
    d, r = dumped(folder), replaced(folder)
    out = os.path.join(folder, 'start')
    os.makedirs(out, exist_ok=True)
    k = 0
    for h in d:
        if h in r or os.path.exists(os.path.join(out, h + '.png')):
            continue
        src = os.path.join(folder, 'dump', h + '.png')
        if not os.path.exists(src):
            continue
        w, ht, rows = png_read(src)
        if rows is None:
            continue
        big = [[px for px in row for _ in range(n)] for row in rows for _ in range(n)]
        png_write(os.path.join(out, h + '.png'), w * n, ht * n, big)
        k += 1
    print(f'{k} starting images at {n}x in {out}: paint them, then move the finished ones up into {folder}')


# 3x5 digits for the hashes on the sheet
FONT = {c: v for c, v in zip('0123456789abcdef', [
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
    0x2BED, 0x6BAE, 0x7927, 0x6B6E, 0x79E7, 0x79E4])}


def sheet(folder, n):
    d = dumped(folder)
    items = []
    for h, (kind, w, ht) in sorted(d.items(), key=lambda e: (e[1][0], e[0])):
        src = os.path.join(folder, 'dump', h + '.png')
        if os.path.exists(src):
            _, _, rows = png_read(src)
            if rows:
                items.append((h, w, ht, rows))
    if not items:
        print('nothing dumped yet: play with Dump images on first')
        return
    cell_w = max(max(w * n for _, w, _, _ in items), 16 * 8) + 12
    cell_h = max(ht * n for _, _, ht, _ in items) + 18
    cols = max(1, 1200 // cell_w)
    lines = (len(items) + cols - 1) // cols
    W, H = cols * cell_w, lines * cell_h
    bg, fg = (40, 40, 48, 255), (230, 230, 230, 255)
    pic = [[bg] * W for _ in range(H)]
    for i, (h, w, ht, rows) in enumerate(items):
        x0, y0 = (i % cols) * cell_w + 4, (i // cols) * cell_h + 2
        for y in range(ht * n):
            for x in range(w * n):
                px = rows[y // n][x // n]
                if px[3] >= 128:
                    pic[y0 + y][x0 + x] = px
        ty = y0 + ht * n + 3
        for j, c in enumerate(h):
            bits = FONT[c]
            for r in range(5):
                for q in range(3):
                    if bits >> (14 - r * 3 - q) & 1:       # at 2x
                        for yy in range(2):
                            for xx in range(2):
                                if x0 + j * 8 + q * 2 + xx < W:
                                    pic[ty + r * 2 + yy][x0 + j * 8 + q * 2 + xx] = fg
    out = os.path.join(folder, 'sheet.png')
    png_write(out, W, H, pic)
    print(f'{len(items)} images in {out}')


def main():
    a = sys.argv[1:]
    if len(a) < 2 or a[0] not in ('status', 'start', 'sheet'):
        print(__doc__)
        sys.exit(1)
    folder, n = a[1], int(a[2]) if len(a) > 2 else (4 if a[0] == 'start' else 3)
    if not os.path.isdir(folder):
        sys.exit(f'{folder}: no such folder')
    if n < 1 or n > 8:
        sys.exit('N: 1 to 8')
    {'status': lambda: status(folder), 'start': lambda: start(folder, n), 'sheet': lambda: sheet(folder, n)}[a[0]]()


if __name__ == '__main__':
    main()
