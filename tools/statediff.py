"""Compare two state traces (rig -S), and name the first differing fields from their raw dumps (-Sraw).

  rig/rig gamefiles/mm3 gamefiles/mm3/MM3.EXE -f 3100 -i tests/mm3_stage1.txt -g mm3 -c -S a.txt -Sraw a.raw
  ... (the engine, or another build) ... -S b.txt -Sraw b.raw
  python3 tools/statediff.py a.txt b.txt [--raw a.raw b.raw] [--digest-only] [--max N]

A trace has a line per game frame: the display frame it ended on, the game frame's number and the
digest of the state then (game/digest.h). The traces match when every line does. --digest-only
compares the digests alone, in game frame order (when the pacing may differ, e.g. -c against -v).
With the raw dumps, the state at the first differing game frame is rebuilt from both, and the bytes
that differ are named: the struct field (Mm1Obj, Mm3Screen, ... read from game/*/*.h) or the
variable (V8/V16 #defines), else the region and offset. Exits 1 when the traces differ.

  python3 tools/statediff.py --dump a.raw FRAME [--game mm1|mm3]   prints the state's named fields
"""
import glob, os, re, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---- the game's data as the headers declare it ----

SCALAR = {'uint8_t': 1, 'int8_t': 1, 'uint16_t': 2, 'int16_t': 2, 'uint32_t': 4, 'int32_t': 4}


def header_text(game):
    t = ''
    for p in sorted(glob.glob(os.path.join(ROOT, 'game', game, '*.h'))):
        t += open(p).read() + '\n'
    return t


def strip_comments(t):
    t = re.sub(r'/\*.*?\*/', '', t, flags=re.S)
    return re.sub(r'//[^\n]*', '', t)


def parse_structs(text):
    """name -> list of (offset, size, field name); and the defines (name -> int)"""
    text = strip_comments(text)
    defines = {}
    for m in re.finditer(r'#define\s+(\w+)\s+\(?(0x[0-9A-Fa-f]+|\d+)\)?\s*$', text, re.M):
        defines[m.group(1)] = int(m.group(2), 0)
    bodies = {}
    for m in re.finditer(r'typedef\s+struct\s+GAME_VIEW\s+(\w+)\s*\{', text):
        i = m.end(); depth = 1
        while depth:
            c = text[i]
            depth += c == '{'
            depth -= c == '}'
            i += 1
        bodies[m.group(1)] = text[m.end():i - 1]
    structs = {}

    def size_of(t):
        if t in SCALAR:
            return SCALAR[t]
        if t not in structs:
            if t not in bodies:
                return None
            structs[t] = layout(bodies[t])
        f = structs[t]
        return max((o + s for o, s, _ in f), default=0)

    def decls(body):
        """the members of a body: ('field', type, name, count) or ('union'|'struct', inner body)"""
        out = []
        i = 0
        while i < len(body):
            m = re.compile(r'\s*(union|struct)\s*\{').match(body, i)
            if m:
                j = m.end(); depth = 1
                while depth:
                    depth += body[j] == '{'
                    depth -= body[j] == '}'
                    j += 1
                out.append((m.group(1), body[m.end():j - 1]))
                k = body.index(';', j)
                i = k + 1
                continue
            k = body.find(';', i)
            if k < 0:
                break
            stmt = body[i:k].strip()
            i = k + 1
            if not stmt:
                continue
            m = re.match(r'(\w+)\s+(.*)$', stmt, re.S)
            if not m:
                continue
            for part in m.group(2).split(','):
                part = part.strip()
                a = re.match(r'(\w+)\s*(?:\[\s*(\w*)\s*\])?$', part)
                if not a:
                    continue
                n = a.group(2)
                if n is None:
                    cnt = 1
                elif n == '':
                    cnt = 0
                elif n in defines:
                    cnt = defines[n]
                else:
                    cnt = int(n, 0)
                out.append(('field', m.group(1), a.group(1), cnt))
        return out

    def layout(body, base=0):
        fields = []
        off = base
        for d in decls(body):
            if d[0] == 'field':
                _, t, name, cnt = d
                s = size_of(t)
                if s is None:
                    s = 1
                if t in SCALAR or t not in bodies:
                    for k in range(cnt):
                        fields.append((off + k * s, s, name if cnt == 1 else '%s[%d]' % (name, k)))
                else:
                    for k in range(cnt):
                        pre = name if cnt == 1 else '%s[%d]' % (name, k)
                        for o, sz, fn in structs[t]:
                            fields.append((off + k * s + o, sz, pre + '.' + fn))
                off += s * cnt
            elif d[0] == 'struct':
                inner = layout(d[1], off)
                fields += inner
                off = max((o + s for o, s, _ in inner), default=off)
            else:   # union: every member at off, the size the largest
                end = off
                for m in decls(d[1]):
                    if m[0] == 'struct':
                        inner = layout(m[1], off)
                    else:
                        inner = layout('%s %s%s;' % (m[1], m[2], '' if m[3] == 1 else '[%d]' % m[3]), off)
                    fields += inner
                    end = max([end] + [o + s for o, s, _ in inner])
                off = end
        return fields

    for name in bodies:
        size_of(name)
    return structs, defines


class Names:
    """names for the bytes of a game's state regions"""

    def __init__(self, game):
        text = header_text(game)
        self.structs, self.defines = parse_structs(text)
        self.vars = {}          # (seg, off) -> (name, size)
        vseg = 'code' if game == 'mm1' else 'ds'
        for p in glob.glob(os.path.join(ROOT, 'game', game, '*.[ch]')):
            for m in re.finditer(r'#define\s+(\w+)\s+V(S?)(8|16)\((0x[0-9A-Fa-f]+)\)', open(p).read()):
                off = int(m.group(4), 16)
                self.vars.setdefault((vseg, off), (m.group(1), int(m.group(3)) // 8))
        self.inst = []          # (seg, off, struct, name, count)
        if game == 'mm1':
            self.inst = [('code', 0x0A17, 'Mm1Obj', 'player', 1), ('code', 0x0A33, 'Mm1Obj', 'shot', 3),
                         ('code', 0x0A87, 'Mm1Obj', 'blast', 5), ('code', 0x0264, 'Mm1SpriteQueue', 'sprq', 1),
                         ('data', 0x87F0, 'Mm1Screen', 'screen', 1), ('data', 0x89F4, 'Mm1Tiles', 'tiles', 1)]
            self.arrays = [('data', 0x0000, 0x190, 2, 'map_rows'), ('data', 0x8DF4, 0x4B00, 1, 'map')]
        else:
            nobj = (0x4D65 - 0x2805) // 0x2E
            self.inst = [('ds', 0x0EFF, 'Mm3Obj', 'player', 1), ('ds', 0x0F2D, 'Mm3Obj', 'shot', 3),
                         ('ds', 0x0FB7, 'Mm3Obj', 'debris', 5), ('ds', 0x2805, 'Mm3Obj', 'obj', nobj),
                         ('ds', 0x0276, 'Mm3SpriteLists', 'sprites', 1), ('ds', 0x593C, 'Mm3Screen', 'screen', 1),
                         ('ds', 0x4D67, 'Mm3Breakable', 'breakable', 50), ('map', 0x0000, 'Mm3Map', 'map', 1)]
            self.arrays = [('ds', 0x5B49, 0x1C0, 2, 'map_row_start'), ('map', 0x0400, 0x7800, 1, 'map.cell')]

    def name(self, seg, off):
        for s, base, st, nm, cnt in self.inst:
            if s != seg or st not in self.structs:
                continue
            fields = self.structs[st]
            size = max(o + z for o, z, _ in fields)
            if base <= off < base + size * cnt:
                k, r = divmod(off - base, size)
                pre = nm if cnt == 1 else '%s[%d]' % (nm, k)
                for o, z, fn in fields:
                    if o <= r < o + z:
                        return '%s.%s%s' % (pre, fn, '' if r == o else '+%d' % (r - o))
                return '%s+%X' % (pre, r)
        for s, base, n, w, nm in self.arrays:
            if s == seg and base <= off < base + n:
                k, r = divmod(off - base, w)
                return '%s[%d]%s' % (nm, k, '' if not r else '+%d' % r)
        for back in range(0, 2):
            v = self.vars.get((seg, off - back))
            if v and back < v[1]:
                return v[0] + ('' if not back else '+%d' % back)
        return None


# ---- traces and raw dumps ----

def read_trace(path):
    out = []
    for l in open(path):
        if l.startswith('#') or not l.strip():
            continue
        d, g, h = l.split()[:3]
        out.append((int(d), int(g), h))
    return out


class Raw:
    def __init__(self, path):
        self.f = open(path, 'rb')
        head = self.f.readline().decode().split()
        if head[:2] != ['MMSTATE', '1']:
            raise SystemExit('%s: not a raw state dump' % path)
        self.game = head[2]
        self.regions = []   # (seg, off, len, at)
        at = 0
        while True:
            l = self.f.readline().decode().split()
            if l == ['END']:
                break
            seg, off, n = l[1], int(l[2], 16), int(l[3], 16)
            self.regions.append((seg, off, n, at))
            at += n
        self.state = bytearray(at)
        self.frame = -1
        self.display = None

    def advance(self):
        """to the next game frame; False at the end"""
        b = self.f.read(13)
        if len(b) < 13:
            return False
        tag, d, g, n = struct.unpack('<cIII', b)
        for _ in range(n):
            pos, ln = struct.unpack('<II', self.f.read(8))
            self.state[pos:pos + ln] = self.f.read(ln)
        self.frame, self.display = g, d
        return True

    def seek(self, game_frame):
        while self.frame < game_frame:
            if not self.advance():
                raise SystemExit('raw dump ends before game frame %d' % game_frame)

    def where(self, pos):
        for seg, off, n, at in self.regions:
            if at <= pos < at + n:
                return seg, off + pos - at
        return '?', pos


def describe(names, raw, pos):
    seg, off = raw.where(pos)
    n = names.name(seg, off)
    return '%s:%04X%s' % (seg, off, ' ' + n if n else '')


def main():
    a = sys.argv[1:]
    if a and a[0] == '--dump':
        raw = Raw(a[1]); fr = int(a[2])
        raw.seek(fr)
        names = Names(raw.game)
        for seg, off, n, at in raw.regions:
            i = 0
            while i < n:
                nm = names.name(seg, off + i)
                if not nm:
                    i += 1
                    continue
                k = 1
                while i + k < n and (names.name(seg, off + i + k) or '').startswith(nm + '+'):
                    k += 1
                v = int.from_bytes(raw.state[at + i:at + i + min(k, 4)], 'little')
                print('%s:%04X %-40s %0*X' % (seg, off + i, nm, 2 * min(k, 4), v))
                i += k
        return 0
    maxn = 40
    if '--max' in a:
        i = a.index('--max'); maxn = int(a[i + 1]); del a[i:i + 2]
    only_digest = '--digest-only' in a
    if only_digest:
        a.remove('--digest-only')
    raws = None
    if '--raw' in a:
        i = a.index('--raw'); raws = a[i + 1:i + 3]; del a[i:i + 3]
    ta, tb = read_trace(a[0]), read_trace(a[1])
    first = None
    ndiff = 0
    for i in range(min(len(ta), len(tb))):
        x, y = ta[i], tb[i]
        same = x[2] == y[2] if only_digest else x == y
        if not same:
            ndiff += 1
            if first is None:
                first = i
    if len(ta) != len(tb):
        print('game frames: %d and %d' % (len(ta), len(tb)))
    if first is None:
        if len(ta) == len(tb):
            print('same: %d game frames' % len(ta))
            return 0
        return 1
    x, y = ta[first], tb[first]
    print('%d of %d game frames differ; the first: game frame %d' % (ndiff, min(len(ta), len(tb)), x[1]))
    print('  A: display frame %d, digest %s' % (x[0], x[2]))
    print('  B: display frame %d, digest %s' % (y[0], y[2]))
    if x[2] == y[2]:
        print('  (the same state, on another display frame: the pacing differs)')
        return 1
    if raws:
        ra, rb = Raw(raws[0]), Raw(raws[1])
        if ra.regions != rb.regions:
            print('the raw dumps have other regions')
            return 1
        ra.seek(x[1]); rb.seek(y[1])
        names = Names(ra.game)
        diffs = [p for p in range(len(ra.state)) if ra.state[p] != rb.state[p]]
        print('%d bytes differ:' % len(diffs))
        for p in diffs[:maxn]:
            print('  %-50s A %02X  B %02X' % (describe(names, ra, p), ra.state[p], rb.state[p]))
        if len(diffs) > maxn:
            print('  ...')
    return 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except BrokenPipeError:
        pass
