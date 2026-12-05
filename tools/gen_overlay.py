"""Generate the first, mechanical NASM source of an MM1 stage overlay (.BIN) from the original.

  python3 tools/gen_overlay.py [NAME ...] [--dir path/to/gamefiles/mm1]

The overlays (SECUR, SONIC, VOLT, DYNA, WILEY) are flat 8086 code and data that MM.EXE loads
at paragraph 2FB0 and calls far (see game/mm1/stage_files.c, load_stage). Their layout:

  0000  five words: offsets of the entry points (start position, can a weapon break a block,
        doors and items, screen transitions, enemies and boss); the game calls them far
  000A  far pointers the game writes in when it loads the overlay (zero in the file): the
        player object, the stage map, the data segment, and its routines queue_sprite,
        draw_bar, draw_tile, move_object_x, move_object_y, collide_with_player, play_sound
  0032  frames (hit box and sprite fields; the .FRM loader fills in the sprite parts),
        objects, variables and tables
  ....  code to the end of the file

Like tools/gen_asm.py (whose Gen class does the tracing and the text), the output is
assembled and compared with the original, and anything NASM would encode differently is
written as bytes. Code reached only through routine pointers kept in variables (the
overlays run their stage events as little state machines: call word [cs:var] and
mov word [cs:var], routine) or through tables (mov bx, [cs:si+table] ... jmp bx) is found
by looking at how those variables and tables are used.
"""
import hashlib, os, re, struct, sys, tempfile
from types import SimpleNamespace
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games
from gen_asm import Gen, PREFIX, decode, assemble

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

ENTRY_NAMES = ['ovl_start_position', 'ovl_can_break', 'ovl_touch', 'ovl_scroll', 'ovl_enemies']
# the far pointers the game writes into the header (load_stage in game/mm1/stage_files.c)
GAME_PTRS = [(0x0A, 'game_player'), (0x0E, 'game_map'), (0x12, 'game_data'),
             (0x16, 'game_queue_sprite'), (0x1A, 'game_draw_bar'), (0x1E, 'game_draw_tile'),
             (0x22, 'game_move_x'), (0x26, 'game_move_y'), (0x2A, 'game_collide'),
             (0x2E, 'game_play_sound')]
HEADER_END = 0x32


def modrm_disp(b, i):
    """(mod, reg, rm, disp or None) of the ModRM byte at b[i]."""
    m = b[i]
    mod, reg, rm = m >> 6, (m >> 3) & 7, m & 7
    disp = None
    if mod == 0 and rm == 6:
        disp = struct.unpack('<H', b[i + 1:i + 3])[0]
    elif mod == 2:
        disp = struct.unpack('<H', b[i + 1:i + 3])[0]
    elif mod == 1:
        disp = b[i + 1]
    return mod, reg, rm, disp


def body(ins):
    b = ins.bytes
    i = 0
    while b[i] in PREFIX:
        i += 1
    return b, i


class OvlGen(Gen):
    def __init__(self, name, data):
        g = {'title': name, 'segments': [('ovl', 0, len(data), True)], 'entries': []}
        super().__init__(g, SimpleNamespace(image=data, relocs=[]))
        self.name = name
        self.seg = self.segs[0]
        self.entries = list(struct.unpack('<5H', data[:10]))
        self.ptr_vars = set()     # words holding a routine's address (call word [var])
        self.ptr_tables = {}      # table address -> count of routine addresses
        self.code_lo = None

    def in_code(self, v):
        return self.code_lo is not None and self.code_lo <= v < len(self.image)

    def find_code_vars(self):
        """Routines reached through variables and tables, and the values put in them."""
        for _ in range(20):
            self.code_lo = min(self.code)
            covered = set()
            for a, ins in self.code.items():
                covered.update(range(a, a + ins.size))
            new = set()
            addrs = sorted(self.code)
            # call/jmp word [var]: var holds a routine
            for a in addrs:
                b, i = body(self.code[a])
                if b[i] == 0xFF and len(b) > i + 1:
                    mod, reg, rm, disp = modrm_disp(b, i + 1)
                    if reg in (2, 4) and mod == 0 and rm == 6:
                        self.ptr_vars.add(disp)
            # mov bx, [table+si] ... jmp bx: a table of routines (and mov bx, imm before it: a default)
            for k, a in enumerate(addrs):
                b, i = body(self.code[a])
                if not (b[i] == 0xFF and len(b) == i + 2 and b[i + 1] >> 6 == 3 and ((b[i + 1] >> 3) & 7) in (2, 4)):
                    continue
                r = b[i + 1] & 7
                for a2 in addrs[max(0, k - 12):k]:
                    b2, j = body(self.code[a2])
                    if b2[j] == 0x8B and ((b2[j + 1] >> 3) & 7) == r:
                        mod, _, rm, disp = modrm_disp(b2, j + 1)
                        if mod == 2 and disp < self.code_lo:
                            n = 0
                            while disp + 2 * n + 2 <= self.code_lo:
                                v = struct.unpack('<H', self.image[disp + 2 * n:disp + 2 * n + 2])[0]
                                if not self.in_code(v) or not self._plausible(v, self.seg, covered):
                                    break
                                new.add(v)
                                n += 1
                            if n:
                                self.ptr_tables[disp] = max(n, self.ptr_tables.get(disp, 0))
                    if b2[j] == 0xB8 + r and len(b2) == j + 3:
                        v = struct.unpack('<H', b2[j + 1:j + 3])[0]
                        if self.in_code(v):
                            new.add(v)
            # initial values of routine variables, and routines stored into them
            for v in self.ptr_vars:
                if v + 2 <= self.code_lo:
                    w = struct.unpack('<H', self.image[v:v + 2])[0]
                    if self.in_code(w):
                        new.add(w)
            for a in addrs:
                b, i = body(self.code[a])
                if b[i] == 0xC7 and len(b) == i + 6:
                    mod, _, rm, disp = modrm_disp(b, i + 1)
                    if mod == 0 and rm == 6 and disp in self.ptr_vars:
                        v = struct.unpack('<H', b[-2:])[0]
                        if self.in_code(v):
                            new.add(v)
            new = [v for v in new if v not in self.code]
            if not new:
                return
            for v in new:
                self.labels.setdefault(v, None)
                self.calls.add(v)
            self.trace([(self.seg, v) for v in new])

    def run(self):
        self.trace([(self.seg, e) for e in self.entries])
        for e in self.entries:
            self.calls.add(e)
            self.labels.setdefault(e, None)
        self.find_code_vars()
        self.find_tables()
        self.find_pointers()
        self.find_code_vars()
        self.fill_gaps()
        self.find_code_vars()
        self.name_labels()
        for e, n in zip(self.entries, ENTRY_NAMES):
            self.labels[e] = n
        for t in self.ptr_tables:
            self.labels[t] = 'tab_%04X' % t
        for v in self.ptr_vars:
            if v < self.code_lo:
                self.labels[v] = 'ptr_%04X' % v

    # ---------- output ----------
    def operand_text(self, ins, seg):
        txt = super().operand_text(ins, seg)
        if txt is None:
            return None
        # far calls through the header: name the game's routine
        for off, n in GAME_PTRS:
            txt = re.sub(r'far \[(cs:)?0x%x\]' % off, r'far [\g<1>%s]' % n, txt)
        return txt

    def emit(self, path):
        out = []
        self.line_addr = {}
        d = self.image
        out.append('; Mega Man (1990, Hi-Tech Expressions) - %s.BIN, the stage overlay' % self.name)
        out.append('; Generated by tools/gen_overlay.py.')
        out.append(';')
        out.append('; MM.EXE loads it at paragraph 2FB0 (load_stage_files) and calls the five entry')
        out.append('; points far; it writes far pointers to its own data and routines into the header.')
        out.append('')
        out.append('%include "../../masm.inc"')
        out.append('%define CURSEG 0')
        out.append('')
        out.append('        org 0')
        out.append('')
        out.append('; entry points, called far by the game')
        out.append('        dw %s' % ', '.join(self.lab(e) for e in self.entries))
        out.append('')
        out.append('; written by the game (load_stage): far pointers to its data and routines')
        for k, (off, n) in enumerate(GAME_PTRS):
            assert d[off:off + 4] == b'\0\0\0\0'
            if n == 'game_player':
                out.append('%s:  dd 0      ; the player object (0FFA:0A17)' % n)
            elif n == 'game_map':
                out.append('%s:  dd 0      ; the stage map (0000:8DF4)' % n)
            elif n == 'game_data':
                out.append('%s:  dd 0      ; the data segment (0000:0000)' % n)
            else:
                out.append('%s:  dd 0' % n)
        out.append('')
        a = HEADER_END
        end = len(d)
        while a < end:
            l = self.lab(a)
            if l:
                if a in self.calls and a in self.code:
                    out.append('')
                out.append('%s:' % l)
            if a in self.code and a not in self.force_db:
                ins = self.code[a]
                txt = self.operand_text(ins, self.seg)
                if txt is None:
                    txt = 'db ' + ', '.join('0x%02X' % x for x in ins.bytes) + '  ; ' + ins.mnemonic + ' ' + ins.op_str
                self.line_addr[len(out) + 1] = a
                out.append('        %s' % txt)
                a += ins.size
                continue
            if a in self.ptr_tables:
                for k in range(self.ptr_tables[a]):
                    v = struct.unpack('<H', d[a:a + 2])[0]
                    out.append('        dw %s' % (self.lab(v) or '0x%04X' % v))
                    a += 2
                continue
            if a in self.ptr_vars and a + 2 <= self.code_lo:
                v = struct.unpack('<H', d[a:a + 2])[0]
                out.append('        dw %s' % (self.lab(v) or '0x%04X' % v))
                a += 2
                continue
            if d[a] == 0x90 and (a - 2) in self.code and self.code[a - 2].bytes[0] == 0xEB:
                out.append('        nop')
                a += 1
                continue
            e = a + 1
            while e < end and e not in self.code and e not in self.labels and e not in self.ptr_tables \
                    and e not in self.ptr_vars:
                e += 1
            out.extend(self.data_lines(a, e))
            a = e
        open(path, 'w').write('\n'.join(out) + '\n')

    def match(self, path):
        """Assemble, compare, write what differs as bytes, until identical."""
        tmp = tempfile.mkdtemp()
        for it in range(500):
            self.emit(path)
            img = assemble(path, tmp)
            if isinstance(img, list):
                bad = [self.line_addr[l] for l in img if l in self.line_addr]
                if not bad:
                    raise SystemExit('error outside instructions: %s' % img[:5])
                self.force_db.update(bad)
                continue
            if img == self.image:
                print('%s: identical after %d passes, %d instructions, %d written as bytes' % (
                    self.name, it + 1, len(self.code), len(self.force_db)))
                return
            n = min(len(img), len(self.image))
            bad = next((i for i in range(n) if img[i] != self.image[i]), n - 1)
            cand = max((a for a in self.code if a <= bad), default=None)
            if cand is None or cand in self.force_db:
                raise SystemExit('%s: cannot match at %X' % (self.name, bad))
            self.force_db.add(cand)
        raise SystemExit('gave up')


def main():
    args = sys.argv[1:]
    gdir = os.path.join(ROOT, 'gamefiles', 'mm1')
    if '--dir' in args:
        k = args.index('--dir')
        gdir = args[k + 1]
        del args[k:k + 2]
    names = args or list(games.GAMES['mm1']['overlays'])
    odir = os.path.join(ROOT, 'decomp', 'mm1', 'overlays')
    os.makedirs(odir, exist_ok=True)
    for n in names:
        data = open(os.path.join(gdir, n + '.BIN'), 'rb').read()
        if hashlib.sha1(data).hexdigest() != games.GAMES['mm1']['overlays'][n]:
            print('%s: not the known file, generating anyway' % n)
        g = OvlGen(n, data)
        g.run()
        g.match(os.path.join(odir, n + '.ASM'))


if __name__ == '__main__':
    main()
