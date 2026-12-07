"""Which converted routines the C of a converted routine calls directly (a plain C call, or a
function pointer it names), not through call_asm and the other ways the rig sees. Read from the
sources, roughly: a routine's body, and the bodies of the helpers and macros it uses (not converted
routines themselves), are searched for the names of converted routines. Used by tools/gen_costs.py.

Plain C (docs/CONVERTING.md): a routine whose marker says plain=f (// @lift BBDD near plain=move_obj_x)
has its work in the plain function f, and the @lift function is a wrapper around it. A call of f
from anywhere but that wrapper counts as a call of the routine. What is inside CHARGED(...) is not
a direct call: the routine charges its own time there, as with call_asm (CHARGED_AT too).
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IDENT = re.compile(r'[A-Za-z_]\w*')


def strip(src):
    """comments, strings and character constants out, and what CHARGED(...) calls"""
    src = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                 lambda m: ' ' if m.group(0)[0] in '/' else '0', src, flags=re.S)
    out, i = [], 0
    for m in re.finditer(r'\bCHARGED(?:_AT)?\s*\(', src):
        if m.start() < i:
            continue
        j, d = m.end(), 1
        while j < len(src) and d:
            d += {'(': 1, ')': -1}.get(src[j], 0)
            j += 1
        out.append(src[i:m.start()] + 'CHARGED()')
        i = j
    out.append(src[i:])
    return ''.join(out)


def lifted_names(game, flag=None):
    """the converted routines' names (with flag, e.g. 'timed': only those whose marker has it)"""
    names = set()
    for path in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        if os.path.basename(path) == 'lifted.c':
            continue
        lines = open(path).read().split('\n')
        for i, l in enumerate(lines):
            if re.match(r'\s*//\s*@lift\b', l) and (flag is None or flag in l.split()):
                for k in range(i + 1, min(i + 10, len(lines))):
                    f = re.match(r'\s*void\s+(\w+)\s*\(\s*void\s*\)', lines[k])
                    if f:
                        names.add(f.group(1))
                        break
    return names


def plain_of(game):
    """plain function -> the converted routine it is the work of (marker option plain=f)"""
    out = {}
    for path in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        if os.path.basename(path) == 'lifted.c':
            continue
        lines = open(path).read().split('\n')
        for i, l in enumerate(lines):
            m = re.match(r'\s*//\s*@lift\b.*\splain=(\w+)', l)
            if m:
                for k in range(i + 1, min(i + 10, len(lines))):
                    f = re.match(r'\s*void\s+(\w+)\s*\(\s*void\s*\)', lines[k])
                    if f:
                        out[m.group(1)] = f.group(1)
                        break
    return out


def nodes(game):
    """name -> set of identifiers used in its body: functions, file-scope tables, macros"""
    out = {}
    files = [p for p in glob.glob(os.path.join(ROOT, 'game', game, '*.[ch]')) if os.path.basename(p) != 'lifted.c']
    for path in files:
        src = strip(open(path).read())
        # macros (with their continuation lines)
        for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+(\w+)((?:\\\n|[^\n])*)', src, flags=re.M):
            out.setdefault(m.group(1), set()).update(IDENT.findall(m.group(2)))
        src = re.sub(r'^[ \t]*#(?:\\\n|[^\n])*', '', src, flags=re.M)
        # top-level items: everything up to a ';' or a balanced {...} at depth 0
        i, n, start = 0, len(src), 0
        depth = 0
        while i < n:
            c = src[i]
            if c == '{':
                if depth == 0:
                    head = src[start:i]
                    j, d = i, 0
                    while j < n:
                        if src[j] == '{': d += 1
                        elif src[j] == '}':
                            d -= 1
                            if d == 0: break
                        j += 1
                    body = src[i:j + 1]
                    m = re.search(r'(\w+)\s*\([^()]*(?:\([^()]*\)[^()]*)*\)\s*$', head)      # a function
                    if m:
                        out.setdefault(m.group(1), set()).update(IDENT.findall(body))
                        i = j + 1; start = i
                        continue
                    m = re.search(r'(\w+)\s*(?:\[[^\]]*\]\s*)*=\s*$', head)                    # an initialised table
                    if m:
                        out.setdefault(m.group(1), set()).update(IDENT.findall(body))
                    i = j + 1
                    continue
            elif c == ';':
                start = i + 1
            i += 1
    return out


def direct_calls(game):
    lifted = lifted_names(game)
    body = nodes(game)
    plain = plain_of(game)
    result = {}
    for name in lifted:
        seen, found, todo = {name}, set(), list(body.get(name, ()))
        while todo:
            t = todo.pop()
            if t in seen:
                continue
            seen.add(t)
            if t in lifted:
                found.add(t)
            elif t in plain and plain[t] != name:
                found.add(plain[t])          # the plain work of another routine: a call of it
            elif t in body:
                todo.extend(body[t])
        result[name] = found
    return result


if __name__ == '__main__':
    import sys
    d = direct_calls(sys.argv[1])
    for k in sorted(d):
        if d[k]:
            print(k, ' '.join(sorted(d[k])))
