"""Write game/<game>/lifted.c, the table of converted routines, from the markers in the C files.

  python3 tools/gen_lifted.py mm1|mm3

A converted routine is marked on the line before its definition:
    // @lift 5F1A iret
    void kb_isr(void)
with the original offset in the code segment and how it returns (near, far or iret).
A routine in another segment gives the segment too, relative to the load segment: // @lift 0000:8838 far
A routine the verifier cannot check (it waits for a key) adds nocheck: // @lift 4A67 near nocheck
A routine in an overlay names it: // @lift 2FB0:0123 far overlay=SONIC
A routine whose C charges its own time with spend() adds timed: // @lift B1F3 near timed
A routine whose work is in a plain C function f, the @lift function only wrapping it, adds plain=f
(read by tools/c_calls.py): // @lift BBDD near plain=move_obj_x
A routine the machine itself enters by its address in the client too (an interrupt handler, the
program's entry, a far jump's target) adds entry: // @lift 5F1A iret entry
A routine of the machine's interface that the client calls directly as it is (register code by
nature: DOS and BIOS calls, interrupt vectors; in a GAME_MACHINE file) adds machine:
// @lift 5FBA near machine
Every wrapper in a GAME_MACHINE file outside #if GAME_LIFT is one (MM1's overlays: register code in
both builds, called through their own tables).
The time each other routine charges when it runs as C comes from game/<game>/costs.txt (tools/gen_costs.py).

Each routine gets a record in the table (its address, name, overlay, how it returns, its time) and
a pointer to it, lr_<name>, which CHARGED (game/x86.h) charges by. The @lift functions (the
wrappers) are the rig's (built with GAME_LIFT): a marker inside an #if GAME_LIFT block is a
wrapper the client does not build, and its record there has no function (the client calls the
plain C directly, charged by the record). The client's table has functions only for the others:
the entries, reached by their address. Every wrapper outside #if GAME_LIFT must be an entry or
a machine routine (the client builds it), in a game whose header says GAME_PLAIN.
"""
import glob, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    game = sys.argv[1]
    d = os.path.join(ROOT, 'game', game)
    rows = []
    timed = set()
    # a game whose code is plain C in the client (its header defines GAME_PLAIN, game/x86.h)
    plain = any('#define GAME_PLAIN' in open(h).read() for h in glob.glob(os.path.join(d, '*.h')))
    for path in sorted(glob.glob(os.path.join(d, '*.c'))):
        if os.path.basename(path) == 'lifted.c':
            continue
        text = open(path).read()
        machine_file = '#define GAME_MACHINE' in text
        lines = text.split('\n')
        cond = []                               # the #if blocks around the line: True a GAME_LIFT one
        for i, l in enumerate(lines):
            pp = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', l)
            if pp:
                dv, rest = pp.group(1), pp.group(2).strip()
                if dv in ('if', 'ifdef', 'ifndef'):
                    cond.append(dv != 'ifndef' and rest in ('GAME_LIFT', 'defined(GAME_LIFT)'))
                elif dv in ('else', 'elif') and cond:
                    cond[-1] = False
                elif dv == 'endif' and cond:
                    cond.pop()
                continue
            m = re.match(r'\s*//\s*@lift\s+(?:([0-9A-Fa-f]{1,4}):)?([0-9A-Fa-f]{1,4})\s+(near|far|iret)\b((?:\s+(?:nocheck|timed|entry|machine|overlay=\w+|plain=\w+))*)\s*$', l)
            if not m:
                if re.match(r'\s*//\s*@lift\b', l):
                    raise SystemExit('%s:%d: bad @lift marker' % (path, i + 1))
                continue
            opts = m.group(4).split()
            if machine_file and 'entry' not in opts and 'machine' not in opts:
                opts.append('machine')
            ovl = ''.join(o[8:] for o in opts if o.startswith('overlay='))
            for k in range(i + 1, min(i + 10, len(lines))):
                f = re.match(r'\s*void\s+(\w+)\s*\(\s*void\s*\)', lines[k])
                if f:
                    para = int(m.group(1), 16) if m.group(1) else 0xFFFF
                    if plain and not any(cond) and 'entry' not in opts and 'machine' not in opts:
                        raise SystemExit('%s:%d: %s: a wrapper the client builds must be an entry or a '
                                         'machine routine (else put it in #if GAME_LIFT)' % (path, i + 1, f.group(1)))
                    rows.append(((para, int(m.group(2), 16), ovl), f.group(1),
                                 m.group(3).upper() + ('|LIFT_NOCHECK' if 'nocheck' in opts else ''),
                                 any(cond) or 'machine' in opts))
                    if 'timed' in opts:
                        timed.add(f.group(1))
                    break
            else:
                raise SystemExit('%s:%d: @lift without a function after it' % (path, i + 1))
    seen = {}
    for off, name, _, _ in rows:
        if off in seen:
            raise SystemExit('%04X:%04X %s converted twice: %s and %s' % (off[0], off[1], off[2], seen[off], name))
        seen[off] = name
    rows.sort()
    # the time each routine charges in -c (game/<game>/costs.txt, from tools/gen_costs.py)
    costs = {}
    cp = os.path.join(d, 'costs.txt')
    if os.path.exists(cp):
        for l in open(cp):
            f = l.split()
            if f and not f[0].startswith('#'):
                seg, off = f[0].split(':')
                costs[(int(seg, 16), int(off, 16), '' if f[1] == '-' else f[1])] = (int(f[3]), int(f[4]))
    out = ['/* lifted.c - generated by tools/gen_lifted.py from the @lift markers. Do not edit. */',
           '#include "../x86.h"', '',
           '/* the wrappers: the rig\'s (GAME_LIFT); the client\'s table has only the entries (it calls',
           '   the machine routines directly) */',
           '#if GAME_LIFT']
    for off, name, _, rig in rows:
        if rig:
            out.append('void %s(void);' % name)
    out += ['#define LIFT_FN(f) f', '#else', '#define LIFT_FN(f) 0', '#endif']
    for off, name, _, rig in rows:
        if not rig:
            out.append('void %s(void);' % name)
    out += ['', 'const Lifted %s_lifted[] = {' % game]
    for (para, off, ovl), name, ret, rig in rows:
        ps = 'LIFT_CODE' if para == 0xFFFF else '0x%04X' % para
        pre, post = (0, 0) if name in timed else costs.get((para, off, ovl), (0, 0))
        fn = 'LIFT_FN(%s)' % name if rig else name
        out.append('    { %s, 0x%04X, %s, "%s", RET_%s, %s, %d, %d },' % (ps, off, fn, name, ret, '"%s"' % ovl if ovl else '0', pre, post))
    if not rows:
        out.append('    { 0, 0, 0, 0, 0, 0, 0, 0 },')
    out += ['};', 'const int %s_nlifted = %d;' % (game, len(rows)), '',
            '/* each routine\'s record, for CHARGED (x86.h) */']
    for i, (_, name, _, _) in enumerate(rows):
        out.append('const Lifted *const lr_%s = &%s_lifted[%d];' % (name, game, i))
    out.append('')
    new = '\n'.join(out)
    p = os.path.join(d, 'lifted.c')
    if not os.path.exists(p) or open(p).read() != new:
        open(p, 'w').write(new)
    print('%s: %d routines in C' % (game, len(rows)))


if __name__ == '__main__':
    main()
