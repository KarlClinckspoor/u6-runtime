#!/usr/bin/env python3
"""Finds the expressions whose result depends on an order that C leaves open.

    python3 runtime/tools/argorder.py [--port port] [--list FILE ...] [-j N] [--all]

C does not say in which order a call's arguments are evaluated, nor an operator's two operands.
Turbo C has an order (its calling convention's, for arguments), gcc another and clang a third, so
`Draw(rand(), rand())` drew elsewhere on a Mac than in DOS. This check reads what clang makes of
every file of the port, as the port builds it (clang -ast-dump=json with the build's own flags),
works out what each function reads and changes, directly or through the functions it calls, and
reports each call or operator with two parts where one changes something the other reads or changes.

A finding is an error unless a list has it: tests/argorder.txt in the game's repository and in the
runtime, one line each:

    FILE | FUNCTION | TEXT | why the order does not matter

TEXT is the expression as the report prints it. A function that changes something its callers cannot
tell (it sets itself up at the first call, say) has one line for all its calls:

    function | NAME | why its changes do not matter

and a variable that no expression changes, whatever the pointers may seem to do, one for all its reads:

    variable | NAME | what sets it, and when

A line that fits nothing any more is an error too. --why NAME shows what a function changes, and through what.
Exit status: 0 nothing open, 1 something is, 2 the check itself could not run.

What it takes for granted: a function outside the port's C (the C library, SDL) changes only what
its row in LIBC says, or else "the outside" (files, the clock, the screen); a call through a pointer
does what any function may do whose address is taken somewhere; two different named variables do not overlap, unless one is reached by a pointer; a pointer variable is not changed
through a pointer to something else (an array of bytes, say).
"""
import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.realpath(__file__))
RUNTIME = os.path.dirname(HERE)

MEM = ('D', '')         # something reached by a pointer, not itself a pointer
PTR = ('D', '*')        # a pointer reached by a pointer
OUT = ('X', '')            # the outside: files, the clock, the screen, SDL
# library functions: (reads, writes); any other one reads and changes the outside and memory
R, W, RW, NO = ({MEM}, set()), (set(), {MEM}), ({MEM}, {MEM}), (set(), set())
LIBC = dict.fromkeys('strlen strcmp strncmp strcasecmp strncasecmp memcmp strchr strrchr strstr strspn strcspn atoi atol strtol '
                     'strtoul strtoull strtod'.split(), R)
LIBC.update(dict.fromkeys('memset'.split(), W))
LIBC.update(dict.fromkeys('memcpy memmove strcpy strncpy strcat strncat sprintf snprintf vsnprintf sscanf qsort'.split(), RW))
LIBC.update(dict.fromkeys('abs labs toupper tolower isalpha isdigit isspace isalnum isxdigit isprint isupper islower floor '
                          'ceil sqrt sin cos pow fabs exp log lround __ctype_b_loc __ctype_toupper_loc __ctype_tolower_loc '
                          '__errno_location __error'.split(), NO))
LIBC.update(dict.fromkeys('exit abort plat_log va_start va_end __builtin_va_start __builtin_va_end'.split(), NO))   # (the log's lines are nobody's input)
LIBC.update(dict.fromkeys('getenv time clock ftell feof ferror SDL_GetTicks SDL_GetTicks64 SDL_GetPerformanceCounter'.split(), ({OUT}, set())))
LIBC.update(dict.fromkeys('fwrite fputs fputc puts printf fprintf vfprintf putchar fopen remove rename'.split(), ({OUT, MEM}, {OUT})))
LIBC.update(dict.fromkeys('fclose fseek fflush fgetc rewind clearerr'.split(), ({OUT}, {OUT})))
COMMUTES = {'+', '*', '&', '|', '^', '==', '!='}
SEQUENCED = {'&&', '||', ','}


def spots(n):
    """a node's loc and range ends, in the order clang wrote them (a field is left out when it is the last one's)"""
    for l in (n.get('loc') or {}, (n.get('range') or {}).get('begin') or {}, (n.get('range') or {}).get('end') or {}):
        yield [l[k] for k in ('spellingLoc', 'expansionLoc') if k in l] or [l]


def place(n, st):
    """n['at'] = (file, line, first offset, end offset), for n and all in it"""
    got = []
    for group in spots(n):
        for l in group:
            if 'file' in l:
                st['f'] = l['file']
            if 'line' in l:
                st['l'] = l['line']
        got.append((st['f'], st['l'], group[-1].get('offset'), group[-1].get('tokLen', 0)))
    b, e = got[1], got[2]
    n['at'] = (b[0], b[1], b[2], e[2] + e[3] if e[2] is not None else None)
    for c in n.get('inner') or ():
        if c:
            place(c, st)


def bare(n):
    while n.get('kind') in ('ParenExpr', 'ImplicitCastExpr', 'CStyleCastExpr', 'ConstantExpr') and n.get('inner'):
        n = n['inner'][-1]
    return n


def variable(d, statics):
    if d.get('kind') in ('ParmVarDecl', 'VarDecl') and d['id'] in statics['local']:
        return ('L', d['id'])
    return ('G', d.get('name'))


def is_pointer(n):
    t = n.get('type') or {}
    return (t.get('desugaredQualType') or t.get('qualType') or '').replace('const', '').replace('volatile', '').rstrip().endswith('*')


def where(n, tu):
    """what an lvalue names: a variable (with the field, when it is one of a struct's), a field reached by a pointer, memory"""
    w = named(n, tu)
    if w == MEM and is_pointer(n):
        return PTR
    if w[0] in 'GLF' and is_pointer(n):
        tu['pointers'].add(w)
    return w


def named(n, tu):
    k = n.get('kind')
    if k in ('ParenExpr', 'ImplicitCastExpr', 'CStyleCastExpr') and n.get('castKind') != 'LValueToRValue':
        if n.get('castKind') == 'ArrayToPointerDecay' or k == 'ParenExpr' or n.get('castKind') in ('NoOp', 'BitCast'):
            return named(n['inner'][-1], tu)
        return MEM
    if k == 'DeclRefExpr':
        return variable(n['referencedDecl'], tu)
    if k == 'MemberExpr':
        if n.get('isArrow'):
            return ('F', n.get('name'))
        b = named(n['inner'][0], tu)
        t = (n['inner'][0].get('type') or {})
        union = 'union' in (t.get('desugaredQualType') or t.get('qualType') or '')
        return b if union or b[0] not in 'GL' or not n.get('name') else (b[0], b[1] + '.' + n['name'])
    if k == 'ArraySubscriptExpr':
        b = n['inner'][0]
        while b.get('kind') == 'ParenExpr':
            b = b['inner'][0]
        if b.get('castKind') == 'ArrayToPointerDecay':
            return named(b['inner'][0], tu)
        return MEM
    return MEM


class Effects:
    """what evaluating something reads, changes and calls"""
    __slots__ = ('r', 'w', 'c')

    def __init__(self):
        self.r, self.w, self.c = set(), set(), set()

    def add(self, o):
        self.r |= o.r
        self.w |= o.w
        self.c |= o.c


def scan(job):
    """one file: ({function: its effects}, [candidates], the variables whose address is taken)"""
    cwd, cmd, src = job
    r = subprocess.run(cmd, cwd=cwd, capture_output=True)
    if not r.stdout or r.returncode:
        return src, None, r.stderr.decode(errors='replace')[-1500:], None
    sys.setrecursionlimit(100000)
    tree, st = json.loads(r.stdout), {'f': '', 'l': 0}
    funcs, found, taken, texts, pointers = {}, [], set(), {}, set()

    def text(at):
        f, _, a, b = at
        if f not in texts:
            try:
                texts[f] = open(os.path.join(cwd, f), 'rb').read()
            except OSError:
                texts[f] = b''
        if a is None or not b:
            return ''
        s = texts[f]
        if re.match(rb'\w+\(', s[a:]) and re.fullmatch(rb'\w+', s[a:b]):    # a macro: its arguments too
            depth = 0
            while b < len(s):
                depth += (s[b:b + 1] == b'(') - (s[b:b + 1] == b')')
                b += 1
                if depth <= 0:
                    break
        return ' '.join(re.sub(rb'/\*.*?\*/', b'', s[a:b], flags=re.S).decode('latin-1').split())

    static = {n['name'] for n in tree['inner'] if n.get('kind') == 'FunctionDecl' and n.get('storageClass') == 'static'}

    def own(name):
        """a static function's name with its file's: another file may have one of that name"""
        return os.path.basename(src) + ':' + name if name in static else name

    def look(n, tu, fn):
        e = Effects()
        k = n.get('kind')
        if k in ('UnaryExprOrTypeTraitExpr',) or not k:
            return e
        kids = [c for c in n.get('inner') or () if c]
        if k == 'CallExpr':
            bare(kids[0])['called'] = 1
        elif k == 'DeclRefExpr' and n['referencedDecl'].get('kind') == 'FunctionDecl' and 'called' not in n:
            taken.add(('P', own(n['referencedDecl']['name'])))
        parts = [look(c, tu, fn) for c in kids]
        for p in parts:
            e.add(p)
        if k == 'VarDecl' and n.get('storageClass') != 'static' and kids:
            return e
        pairs = ()
        if k == 'CallExpr':
            f = bare(kids[0])
            d = f.get('referencedDecl') or {}
            pairs = parts
            here = Effects()
            here.c.add(own(d['name']) if f.get('kind') == 'DeclRefExpr' and d.get('kind') == 'FunctionDecl' else '?')
            e.add(here)
        elif k in ('BinaryOperator', 'CompoundAssignOperator'):
            op = n['opcode']
            if op not in SEQUENCED:
                pairs = parts
            if op == '=' or k == 'CompoundAssignOperator':
                to = where(kids[0], tu)
                if op != '=':
                    e.r.add(to)
                    old = Effects()
                    old.add(parts[0])
                    old.r.add(to)
                    pairs = [old, parts[1]]
                e.w.add(to)
        elif k == 'UnaryOperator' and n['opcode'] in ('++', '--'):
            to = where(kids[0], tu)
            e.r.add(to)
            e.w.add(to)
        elif k == 'UnaryOperator' and n['opcode'] == '&':
            taken.add(where(kids[0], tu))
        elif k == 'ImplicitCastExpr' and n.get('castKind') == 'LValueToRValue':
            e.r.add(where(kids[0], tu))
        elif k == 'ImplicitCastExpr' and n.get('castKind') == 'ArrayToPointerDecay' and not n.get('indexed'):
            taken.add(where(kids[0], tu))
        elif k in ('ArraySubscriptExpr', 'InitListExpr'):
            pairs = parts
        if len(pairs) > 1 and any(p.w or p.c for p in pairs):
            same = k == 'BinaryOperator' and n['opcode'] in COMMUTES and text(kids[0]['at']) == text(kids[1]['at'])
            if not same:
                what = 'call' if k == 'CallExpr' else n.get('opcode', 'index' if k == 'ArraySubscriptExpr' else 'list')
                found.append((n['at'], fn, what, text(n['at']), [(p.r, p.w, p.c) for p in pairs]))
        return e

    def index(n):
        if n.get('kind') == 'ArraySubscriptExpr':
            b = n['inner'][0]
            while b.get('kind') == 'ParenExpr':
                b = b['inner'][0]
            b['indexed'] = 1
        for c in n.get('inner') or ():
            if c:
                index(c)

    def local(n, ids):
        if n.get('kind') == 'ParmVarDecl' or (n.get('kind') == 'VarDecl' and n.get('storageClass') not in ('static', 'extern')):
            ids.add(n['id'])
        for c in n.get('inner') or ():
            if c:
                local(c, ids)

    for n in tree['inner']:
        place(n, st)
        if n.get('kind') != 'FunctionDecl' or not any(c.get('kind') == 'CompoundStmt' for c in n.get('inner') or ()):
            continue
        if n['at'][0].startswith(('/usr/', '/opt/', '/Library/', '/Applications/')):
            continue
        ids = set()
        local(n, ids)
        index(n)
        e = look(n, {'local': ids, 'pointers': pointers}, n['name'])
        funcs[own(n['name'])] = (e.r, e.w, e.c)
    # a local whose address is given away is memory like any other; the rest is nobody else's
    return src, funcs, found, (taken, pointers)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--port', default='port', help="the port's CMake folder")
    ap.add_argument('--list', action='append', default=[], help='the harmless ones (default: tests/argorder.txt next to the '
                                                                'port folder and in the runtime)')
    ap.add_argument('--clang', default=os.environ.get('CLANG', 'clang'))
    ap.add_argument('--build', help='a CMake build folder to use (default: a new one, removed afterwards)')
    ap.add_argument('-j', type=int, default=os.cpu_count() or 1)
    ap.add_argument('--why', metavar='NAME', help='show what this function changes, and the shortest way to it')
    ap.add_argument('--all', action='store_true', help='print the listed ones too')
    a = ap.parse_args()
    root = os.path.dirname(os.path.abspath(a.port))
    lists = a.list or [p for p in (os.path.join(root, 'tests', 'argorder.txt'), os.path.join(RUNTIME, 'tests', 'argorder.txt'))
                       if os.path.exists(p)]
    with tempfile.TemporaryDirectory() as tmp:
        b = a.build or tmp
        r = subprocess.run(['cmake', '-S', a.port, '-B', b, '-DCMAKE_C_COMPILER=' + a.clang, '-DCMAKE_BUILD_TYPE=Release',
                            '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'], capture_output=True, text=True)
        if r.returncode:
            print('argorder: cmake failed:\n' + r.stderr[-2000:])
            return 2
        jobs = []
        for c in json.load(open(os.path.join(b, 'compile_commands.json'))):
            cmd, args = shlex.split(c['command']), []
            skip = False
            for x in cmd:
                if skip:
                    skip = False
                elif x == '-o':
                    skip = True
                elif x != '-c':
                    args.append(x)
            jobs.append((c['directory'], args + ['-w', '-D__NO_CTYPE', '-fsyntax-only', '-Xclang', '-ast-dump=json'], c['file']))
        jobs.sort(key=lambda j: -os.path.getsize(j[2]))
        with ProcessPoolExecutor(a.j) as ex:
            got = list(ex.map(scan, jobs))
    funcs, found, taken, ptrs = {}, {}, set(), set()
    for src, fs, cand, tk in got:
        if fs is None:
            print('argorder: clang could not read %s:\n%s' % (src, cand))
            return 2
        for name, (r_, w, c) in fs.items():
            o = funcs.setdefault(name, (set(), set(), set()))
            o[0].update(r_)
            o[1].update(w)
            o[2].update(c)
        taken |= tk[0]
        ptrs |= tk[1]
        for at, fn, what, text, parts in cand:
            key = (os.path.realpath(os.path.join(b, at[0])) if not os.path.isabs(at[0]) else os.path.realpath(at[0]), at[2], at[3], what)
            found[key] = (at[1], fn, text, parts)
    known, quiet, fixed = {}, {}, set()
    for p in lists:
        for i, l in enumerate(open(p, encoding='latin-1'), 1):
            if l.strip() and not l.startswith('#'):
                x = l.rstrip('\n').split(' | ')
                if x[0] == 'function' and len(x) == 3 and x[2].strip():
                    mine = [f for f in funcs if f.split(':')[-1] == x[1]]
                    quiet[x[1]] = [p, i, len(mine)]
                    for f in mine:
                        funcs[f] = (funcs[f][0], set(), set())
                    continue
                if x[0] == 'variable' and len(x) == 3 and x[2].strip():
                    fixed.add(x[1])
                    continue
                if len(x) < 4 or not x[-1].strip():
                    print('%s:%d: not FILE | FUNCTION | TEXT | reason, nor function or variable | NAME | reason' % (p, i))
                    return 2
                known[(x[0], x[1], ' | '.join(x[2:-1]))] = [p, i, 0]
    # what each function reads and changes with all it calls; its own variables are nobody else's
    total = {}
    for name, (r_, w, c) in funcs.items():
        total[name] = ({x for x in r_ if x[0] != 'L'}, {x for x in w if x[0] != 'L'})

    def of(name):
        if name == '?':     # a function whose address is taken somewhere
            return pointed_at
        if name in total:
            return total[name]
        return LIBC.get(name, ({OUT, MEM}, {OUT, MEM}))
    pointers = [x[1] for x in taken if x[0] == 'P']
    pointed_at = ({OUT}, {OUT})
    change = True
    while change:
        change = False
        for f in pointers:
            for i in (0, 1):
                pointed_at[i].update(of(f)[i])
        for name, (r_, w, c) in funcs.items():
            t = total[name]
            n = len(t[0]) + len(t[1])
            for f in c:
                x = of(f)
                t[0].update(x[0])
                t[1].update(x[1])
            change |= len(t[0]) + len(t[1]) != n

    roots = {(x[0], x[1].split('.')[0]) for x in taken if x[0] in 'LG'}

    def pointed(x, kind):
        """whether a pointer to a pointer (kind '*') or to anything else may lead to x"""
        if x[0] == 'D':
            return x[1] == kind
        return (x[0] == 'F' or (x[0] in 'LG' and (x[0], x[1].split('.')[0]) in roots)) and (x in ptrs) == (kind == '*')

    def overlap(w, x):
        if w[1] in fixed or x[1] in fixed:
            return False
        if w == x:
            return True
        if w[0] == x[0] and w[0] in 'LG' and ((w[1] + '.').startswith(x[1] + '.') or (x[1] + '.').startswith(w[1] + '.')):
            return True             # a struct and one of its fields
        return (w[0] == 'D' and pointed(x, w[1])) or (x[0] == 'D' and pointed(w, x[1]))

    def clash(ws, xs):
        """something in ws (changed) that is in xs (read or changed) too"""
        for w in ws:
            for x in xs:
                if overlap(w, x):
                    return w if w[0] != 'D' else x
        return None

    def name_of(x):
        return {'D': 'memory', 'X': 'the outside'}.get(x[0]) or \
            ('->' + x[1] if x[0] == 'F' else x[1] if x[0] == 'G' else 'a local variable')

    if a.why:
        start = next((f for f in sorted(funcs) if f.split(':')[-1] == a.why), a.why)
        seen, todo, told = {start: start}, [start], set()
        while todo:             # the shortest way to each thing changed
            n = todo.pop(0)
            f = funcs.get(n)
            for x in (f[1] if f else of(n)[1]):
                if x[0] != 'L' and name_of(x) not in told:
                    told.add(name_of(x))
                    print('%s changes %s' % (seen[n], name_of(x)))
            for c in sorted(f[2]) if f else ():
                for c in (pointers if c == '?' else [c]):
                    if c not in seen:
                        seen[c] = seen[n] + ' > ' + c
                        todo.append(c)
        return 0
    def shown(path):
        for d, to in ((RUNTIME, 'runtime'), (os.path.join(root, 'runtime'), 'runtime'), (root, '')):
            d = os.path.realpath(d) + os.sep
            if path.startswith(d):
                return os.path.join(to, path[len(d):])
        return path

    out = []
    for (path, _, _, what), (line, fn, text, parts) in found.items():
        full = []
        for r_, w, c in parts:
            r_, w = set(r_), set(w)
            for f in c:
                x = of(f)
                r_ |= x[0]
                w |= x[1]
            full.append((r_, w))
        for i in range(len(full)):
            for j in range(len(full)):
                hit = i != j and clash(full[i][1], full[j][0] | full[j][1])
                if hit:
                    break
            if hit:
                break
        if hit:
            out.append((shown(path), line, fn, what, text, name_of(hit)))
    out.sort()
    built = {shown(os.path.realpath(j[2])) for j in jobs}
    bad = 0
    for f, line, fn, what, text, hit in out:
        k = known.get((f, fn, text))
        if k:
            k[2] += 1
        else:
            bad += 1
        if not k or a.all:
            print('%s:%d: %s: %s in two parts of %s%s\n    %s | %s | %s |' % (f, line, fn, hit, 'a ' if what in ('call', 'list') else '', what +
                  (' (listed)' if k else ''), f, fn, text))
    stale = [(v, ' | '.join(k)) for k, v in known.items() if not v[2] and (v[0].startswith(root + os.sep + 'tests') or k[0] in built)]
    stale += [(v, k) for k, v in quiet.items() if not v[2] and v[0].startswith(root + os.sep + 'tests')]
    for v, k in stale:
        print('%s:%d: fits nothing any more: %s' % (v[0], v[1], k))
    print('argorder: %d files, %d functions, %d places where the order counts or may: %d listed as harmless, %d open%s' % (
        len(jobs), len(funcs), len(out), len(out) - bad, bad, ', %d old lines in the lists' % len(stale) if stale else ''))
    return 1 if bad or stale else 0


if __name__ == '__main__':
    sys.exit(main())
