"""MZ executables and Microsoft LINK /EXEPACK, as used by MM.EXE (1990) and MM3.EXE (1992).

unpack(exe_bytes) -> Unpacked  : the load image, relocations and register values the stub
                                 would hand over, plus everything needed to pack it again.
pack(...)         -> exe bytes  : packs an image back the way LINK did. Round-trips both
                                 shipped executables byte for byte.

EXEPACK in short: the image is stored with long runs of one byte (8 or more) replaced by
fill commands. Commands are read from the end of the packed data backwards, so they are
written lowest address first and the first one carries the "last" bit (0xB1 / 0xB3).
The low part of the image is left raw while packing it would leave less than 16 bytes
between the packed and unpacked data. Fills and copies are split into 0xFFF0 byte pieces.
The stub after the packed data has a 16 byte header (older LINK, MM3) or 18 byte header
with a skip length (newer LINK, MM1), its code, "Packed file is corrupt", then the
relocations grouped by 64K frame.
"""
import struct
from dataclasses import dataclass, field

MSG = b'Packed file is corrupt'
RUN_MIN = 8
CHUNK = 0xFFF0
SLACK = 16


@dataclass
class Unpacked:
    image: bytes                 # dest_len*16 bytes, what is in memory when the stub jumps to the game
    relocs: list                 # [(offset, segment)] as in an ordinary MZ header, address order
    cs: int
    ip: int
    ss: int
    sp: int
    hdr_len: int                 # 16 or 18
    stub_code: bytes             # stub code and message, between the header and the relocation table
    minalloc: int                # of the unpacked program (see pack)
    maxalloc: int
    true_len: int                # image bytes before the paragraph padding


def header(d):
    return struct.unpack('<2s13H', d[:28])


def unpack(d):
    sig, lastp, npages, nrel, hdrp, minal, maxal, ss, sp, ck, ip, cs, relo, ov = header(d)
    assert sig == b'MZ'
    img = d[hdrp * 16:(npages - 1) * 512 + (lastp or 512)]
    base = cs * 16
    hl = ip
    assert hl in (16, 18) and img[base + hl - 2:base + hl] == b'RB', 'not EXEPACKed'
    f = struct.unpack('<%dH' % (hl // 2 - 1), img[base:base + hl - 2])
    rIP, rCS, _, exsize, rSP, rSS, dest_len = f[:7]
    skip = f[7] if hl == 18 else 1
    assert skip == 1
    buf = bytearray(dest_len * 16)
    src = base
    buf[:src] = img[:src]
    while buf[src - 1] == 0xFF:
        src -= 1
    dst = dest_len * 16
    true_len = None
    while True:
        cmd = buf[src - 1]; n = buf[src - 2] << 8 | buf[src - 3]; src -= 3
        if cmd & 0xFE == 0xB0:
            v = buf[src - 1]; src -= 1
            buf[dst - n:dst] = bytes([v]) * n
        elif cmd & 0xFE == 0xB2:
            buf[dst - n:dst] = buf[src - n:src]; src -= n
        else:
            raise ValueError('bad EXEPACK command %02x' % cmd)
        dst -= n
        if cmd & 1:
            break
    assert dst == src
    stub = img[base:]
    k = stub.find(MSG) + len(MSG)
    stub_code = stub[hl:k]
    relocs = []
    p = k
    for frame in range(16):
        n = struct.unpack('<H', stub[p:p + 2])[0]; p += 2
        for _ in range(n):
            o = struct.unpack('<H', stub[p:p + 2])[0]; p += 2
            relocs.append((o, frame * 0x1000))
    relocs.sort(key=lambda r: r[1] * 16 + r[0])
    load_paras = len(img) // 16
    image = bytes(buf)
    # the paragraph padding LINK added is a fill of its own at the top; find it from the commands
    true_len = _true_len(image, img[:base])
    return Unpacked(image, relocs, rCS, rIP, rSS, rSP, hl, stub_code,
                    minal - dest_len + load_paras, maxal, true_len)


def _true_len(image, packed):
    for n in range(len(image), len(image) - 16, -1):
        if compress(image, n) == packed:
            return n
    raise ValueError('could not repack the image')


def _commands(d):
    runs = []; i = 0; n = len(d)
    while i < n:
        j = i
        while j < n and d[j] == d[i]:
            j += 1
        if j - i >= RUN_MIN:
            runs.append((i, j))
        i = j
    out = []; pos = 0

    def emit(kind, a, b):
        while b - a > CHUNK:
            out.append((kind, a, a + CHUNK)); a += CHUNK
        out.append((kind, a, b))
    for a, b in runs:
        if a > pos:
            emit('C', pos, a)
        emit('F', a, b); pos = b
    if pos < n:
        emit('C', pos, n)
    return out


def compress(image, true_len):
    cmds = _commands(image[:true_len])
    unc = comp = 0; k = 0
    for i, (kind, a, b) in enumerate(cmds):
        unc = b; comp += 4 if kind == 'F' else (b - a) + 3
        if unc - comp < SLACK:
            k = i + 1
    raw_end = cmds[k][1] if k < len(cmds) else true_len
    cmds = cmds[k:]
    if true_len < len(image):
        cmds.append(('F', true_len, len(image)))
    out = bytearray(image[:raw_end])
    for i, (kind, a, b) in enumerate(cmds):
        last = 1 if i == 0 else 0
        if kind == 'F':
            out += bytes([image[a]]) + struct.pack('<H', b - a) + bytes([0xB0 | last])
        else:
            out += image[a:b] + struct.pack('<H', b - a) + bytes([0xB2 | last])
    out += b'\xff' * (-len(out) % 16)
    return bytes(out)


def pack(u):
    comp = compress(u.image, u.true_len)
    dest_len = len(u.image) // 16
    table = bytearray()
    for frame in range(16):
        offs = [s * 16 + o - frame * 0x10000 for o, s in u.relocs if (s * 16 + o) >> 16 == frame]
        table += struct.pack('<H', len(offs)) + b''.join(struct.pack('<H', o) for o in offs)
    size = u.hdr_len + len(u.stub_code) + len(table)
    fields = [u.ip, u.cs, 0, size, u.sp, u.ss, dest_len] + ([1] if u.hdr_len == 18 else [])
    stub = struct.pack('<%dH' % len(fields), *fields) + b'RB' + u.stub_code + table
    body = comp + stub
    total = 512 + len(body)
    minalloc = u.minalloc + dest_len - len(body) // 16
    hdr = bytearray(512)
    struct.pack_into('<2s13H', hdr, 0, b'MZ', total % 512, (total + 511) // 512, 0, 32,
                     minalloc, u.maxalloc, dest_len + (size + 15) // 16, 0x80, 0,
                     u.hdr_len, len(comp) // 16, 0x1E, 0)
    struct.pack_into('<H', hdr, 0x1C, 1)
    return bytes(hdr) + body
