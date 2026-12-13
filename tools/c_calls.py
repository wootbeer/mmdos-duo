"""List the converted routines each converted routine calls directly from C (a plain call or a
function pointer it names), not through call_asm. Searches a routine's body and the helpers and
macros it uses. Used by tools/gen_costs.py.

A call of a routine's plain function (// @lift ... plain=f) from outside its wrapper counts as a call
of the routine. Calls inside CHARGED(...) and the like do not count: the callee charges its own time.

By default the rig's build is read (#if GAME_LIFT sides and REGS(...) in); --client reads the
client's. Both must list the same calls, since there is one time table.

  python3 tools/c_calls.py mm1|mm3 [--client]
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IDENT = re.compile(r'[A-Za-z_]\w*')


CLIENT = False                                  # read the client's build (--client)


def branches(src):
    """the build's side of each #if GAME_LIFT / #if !GAME_LIFT block (others are kept whole)"""
    out, stack = [], []                         # stack: None (another #if) or whether this side is in
    for l in src.split('\n'):
        m = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', l)
        if m:
            d, rest = m.group(1), m.group(2).strip()
            if d in ('if', 'ifdef', 'ifndef'):
                if rest in ('GAME_LIFT', 'defined(GAME_LIFT)') and d != 'ifndef':
                    stack.append(not CLIENT)
                elif rest in ('!GAME_LIFT', '!defined(GAME_LIFT)') or (d == 'ifndef' and rest == 'GAME_LIFT'):
                    stack.append(CLIENT)
                else:
                    stack.append(None)
                out.append('')
                continue
            if d in ('else', 'elif') and stack and stack[-1] is not None:
                stack[-1] = not stack[-1]
                out.append('')
                continue
            if d == 'endif' and stack:
                stack.pop()
                out.append('')
                continue
        out.append(l if all(x is not False for x in stack) else '')
    return '\n'.join(out)


def strip_call(src, name, repl):
    """replace each name(...) by repl (balanced parentheses)"""
    out, i = [], 0
    for m in re.finditer(r'\b%s\s*\(' % name, src):
        if m.start() < i:
            continue
        j, d = m.end(), 1
        while j < len(src) and d:
            d += {'(': 1, ')': -1}.get(src[j], 0)
            j += 1
        out.append(src[i:m.start()] + repl)
        i = j
    out.append(src[i:])
    return ''.join(out)


def strip(src):
    """remove comments, strings, character constants, the other build's side and CHARGED(...) calls"""
    src = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                 lambda m: ' ' if m.group(0)[0] in '/' else '0', src, flags=re.S)
    src = branches(src)
    if CLIENT:
        src = strip_call(src, 'REGS', '0')
    src = re.sub(r'\bVIA_REGS\s*\(\s*(\w+)\s*,\s*(\w+)\s*\)',
                 lambda m: m.group(2 if CLIENT else 1), src)
    return strip_call(src, r'(?:CHARGED(?:_AT|_BY|_ARG|_BY_ARG)?|DRV(?:_ARG|_GET)?|VIA)', 'CHARGED()')


def lifted_names(game, flag=None):
    """the converted routines' names (with flag, e.g. 'timed': only those whose marker has it)"""
    names = set()
    for path in glob.glob(os.path.join(ROOT, 'game', game, '*.c')):
        if os.path.basename(path) == 'lifted.c':
            continue
        lines = open(path).read().split('\n')
        lines = [l if not re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b', l) else '' for l in lines]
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
        start = body.get(name)
        if start is None:                    # no wrapper in this build: its plain function
            start = next((body.get(p, ()) for p, w in plain.items() if w == name), ())
        seen, found, todo = {name}, set(), list(start)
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
    CLIENT = '--client' in sys.argv
    d = direct_calls([a for a in sys.argv[1:] if not a.startswith('--')][0])
    for k in sorted(d):
        if d[k]:
            print(k, ' '.join(sorted(d[k])))
