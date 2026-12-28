# K_JSFX runner v1.4 - runs a JSFX file's EEL2 code outside REAPER, for tests.
#
# A small EEL2 interpreter in Python (subset): numbers, $pi, variables, memory x[i],
# + - * / % ^ << >>, comparisons, ! && ||, ?:, = += -= *= /=, ( a; b; c ) sequences,
# loop(n, ...), while(...), user functions with arguments (local to the call), & |,
# strings ("...", #name, sprintf), @gfx with recorded gfx_* calls and a fake mouse
# (v1.1), and the built-ins below,
# including fft/ifft (fft_permute/fft_ipermute are no-ops: this fft is already in order).
# Sliders are read from the header ("sliderN:name=default<...>" or "sliderN:default<...>").
#
#   from K_JSFX runner import load      (load via importlib, the file name has spaces)
#   fx = load(path, srate=48000)
#   fx.set_slider(1, 80)                 # runs @slider
#   out = fx.process(left, right)        # lists of floats -> (left, right)
#   out = fx.process(left, right, sc_left=..., sc_right=...)   # v1.2: sidechain on spl2/spl3
# v1.4: while(condition) ( code ); slider(n) reads a slider; file_mem/file_var do nothing (@serialize parses, never runs here);
#       gfx_drawchar + gfx_texth;
#       fx.transport(playing, pos) sets play_state/play_position, and process() moves the position on.
# v1.3: strcpy/strcat, 'c' character literals, spl(n) read and assign; gmem[] (options:gmem=NAME) is shared between every FX loaded in the same Python process with
#       the same NAME, as in REAPER (GMEM[NAME] dict). Index >= GMEM_SIZE raises (assumed 8M slots).
#       fx.gmem gives that dict; reset_gmem() clears all.
# v1.2: function f() local(a, b) ( ... ) is supported (locals keep their value between calls,
#       like EEL2, and don't touch globals of the same name); num_ch = 4 when a sidechain is given.
#
# What it does NOT prove: REAPER-only behaviour (UI, PDC, slider shapes), exact EEL2 float
# quirks (== tolerance), and real fft ordering. Syntax outside the subset raises an error,
# so code using it can't be tested here.
import math, random, re

try:
    import numpy as np
except ImportError:
    np = None

TOK = re.compile(r"""\s*(?:
  (?P<num>\d+\.\d*|\.\d+|\d+)|
  (?P<chr>'[^']{1,4}')|
  (?P<str>"[^"]*")|
  (?P<name>[$#]?[A-Za-z_][A-Za-z_0-9.]*)|
  (?P<op>\+=|-=|\*=|/=|==|!=|<=|>=|&&|\|\||<<|>>|[-+*/%^<>=!?:;,()\[\]&|])
)""", re.X)


def strip_comments(s):
    s = re.sub(r"/\*.*?\*/", " ", s, flags=re.S)
    return re.sub(r"//[^\n]*", " ", s)


def tokenize(s):
    s = strip_comments(s)
    out, i = [], 0
    while i < len(s):
        m = TOK.match(s, i)
        if not m or m.end() == i:
            if s[i:].strip() == "":
                break
            raise SyntaxError("can't read EEL2 near: " + s[i:i + 40])
        i = m.end()
        if m.group("chr") is not None:          # v1.3: 'b' character literal -> its code
            v = 0
            for ch in m.group("chr")[1:-1]:
                v = v * 256 + ord(ch)
            out.append(("num", str(v)))
            continue
        for k in ("num", "str", "name", "op"):
            if m.group(k) is not None:
                out.append((k, m.group(k)))
    return out


GMEM = {}
GMEM_SIZE = 8 * 1024 * 1024


def reset_gmem():
    GMEM.clear()


class GMem(dict):
    def __getitem__(self, i):
        if i < 0 or i >= GMEM_SIZE:
            raise IndexError("gmem index %d out of range" % i)
        return self.get(i, 0.0)

    def __setitem__(self, i, v):
        if i < 0 or i >= GMEM_SIZE:
            raise IndexError("gmem index %d out of range" % i)
        dict.__setitem__(self, i, v)


class Ctx:
    def __init__(self, memsize=1 << 20):
        self.gmem = GMem()
        self.slider_names = {}
        self.v = {}
        self.mem = [0.0] * memsize
        self.funcs = {}
        self.rng = random.Random(1)
        self.strings = {}
        self.calls = []          # recorded gfx_* / slider_automate calls
        self.time = 0.0
        self.menu_answer = 0
        self.font, self.fonts, self.fontbold = 0, {}, {}


def ival(x):
    return int(math.floor(x + 0.00001))


class Parser:
    def __init__(self, toks, ctx):
        self.t, self.i, self.ctx = toks, 0, ctx

    def peek(self, o=0):
        return self.t[self.i + o] if self.i + o < len(self.t) else (None, None)

    def eat(self, val=None):
        tok = self.peek()
        if val is not None and tok[1] != val:
            raise SyntaxError("expected %r, got %r (token %d)" % (val, tok[1], self.i))
        self.i += 1
        return tok

    def program(self, stop=None):
        # sequence of statements separated by ';' until stop token or end
        items = []
        while self.peek()[1] is not None and self.peek()[1] != stop:
            if self.peek()[1] == ";":
                self.eat(); continue
            if self.peek()[1] == "function":
                self.function(); continue
            items.append(self.expr())
            if self.peek()[1] == ";":
                self.eat()
            elif self.peek()[1] not in (stop, None):
                raise SyntaxError("missing ';' before %r (token %d)" % (self.peek()[1], self.i))
        def run(items=items):
            r = 0.0
            for f in items:
                r = f()
            return r
        return run

    def function(self):
        self.eat("function")
        name = self.eat()[1].lower()
        self.eat("(")
        params = []
        while self.peek()[1] != ")":
            tok = self.eat()
            if tok[0] == "name":
                params.append(tok[1].lower())
        self.eat(")")
        locs = []
        if self.peek()[1] in ("instance", "global"):
            raise SyntaxError("instance()/global() not supported by this runner")
        if self.peek()[1] == "local":
            self.eat(); self.eat("(")
            while self.peek()[1] != ")":
                tok = self.eat()
                if tok[0] == "name":
                    locs.append(tok[1].lower())
            self.eat(")")
        self.eat("(")
        body = self.program(")")
        self.eat(")")
        self.ctx.funcs[name] = (params, body, locs, {})

    def expr(self):
        return self.assign()

    def assign(self):
        start = self.i
        lhs = self.ternary()
        op = self.peek()[1]
        if op in ("=", "+=", "-=", "*=", "/="):
            target = self.lvalue_at(start)
            self.eat()
            rhs = self.assign()
            return self.make_assign(target, op, rhs)
        return lhs

    def lvalue_at(self, start):
        toks = self.t[start:self.i]
        if len(toks) == 1 and toks[0][0] == "name":
            return ("var", toks[0][1].lower())
        if len(toks) >= 4 and toks[0][0] == "name" and toks[1][1] == "[" and toks[-1][1] == "]":
            sub = Parser(toks[2:-1], self.ctx)
            idx = sub.expr()
            if sub.i != len(sub.t):
                raise SyntaxError("bad index expression")
            return ("mem", toks[0][1].lower(), idx)
        if len(toks) >= 4 and toks[0][1].lower() == "spl" and toks[1][1] == "(" and toks[-1][1] == ")":
            sub = Parser(toks[2:-1], self.ctx)
            idx = sub.expr()
            return ("spl", idx)
        raise SyntaxError("can't assign to: " + " ".join(t[1] for t in toks))

    def make_assign(self, target, op, rhs):
        V, M = self.ctx.v, self.ctx.mem
        ops = {"=": lambda a, b: b, "+=": lambda a, b: a + b, "-=": lambda a, b: a - b,
               "*=": lambda a, b: a * b, "/=": lambda a, b: a / b if b != 0 else 0.0}
        f = ops[op]
        if target[0] == "spl":
            idx = target[1]
            def run():
                n = "spl%d" % ival(idx())
                r = f(V.get(n, 0.0), rhs()); V[n] = r; return r
            return run
        if target[0] == "var":
            n = target[1]
            def run():
                r = f(V.get(n, 0.0), rhs()); V[n] = r; return r
        else:
            n, idx = target[1], target[2]
            if n == "gmem":
                G = self.ctx.gmem
                def run():
                    a = ival(idx())
                    r = f(G[a], rhs()); G[a] = r; return r
                return run
            def run():
                a = ival(V.get(n, 0.0) + idx())
                r = f(M[a], rhs()); M[a] = r; return r
        return run

    def ternary(self):
        c = self.oror()
        if self.peek()[1] == "?":
            self.eat()
            a = self.assign()
            b = None
            if self.peek()[1] == ":":
                self.eat()
                b = self.assign()
            if b is None:
                return lambda: a() if c() != 0 else 0.0
            return lambda: a() if c() != 0 else b()
        return c

    def oror(self):
        a = self.andand()
        while self.peek()[1] == "||":
            self.eat(); b = self.andand()
            a = (lambda a, b: lambda: 1.0 if (a() != 0 or b() != 0) else 0.0)(a, b)
        return a

    def andand(self):
        a = self.bits()
        while self.peek()[1] == "&&":
            self.eat(); b = self.bits()
            a = (lambda a, b: lambda: 1.0 if (a() != 0 and b() != 0) else 0.0)(a, b)
        return a

    def bits(self):
        a = self.cmp()
        while self.peek()[1] in ("&", "|"):
            op = self.eat()[1]; b = self.cmp()
            if op == "&":
                a = (lambda a, b: lambda: float(int(a()) & int(b())))(a, b)
            else:
                a = (lambda a, b: lambda: float(int(a()) | int(b())))(a, b)
        return a

    def cmp(self):
        a = self.shift()
        ops = {"<": lambda x, y: x < y, ">": lambda x, y: x > y, "<=": lambda x, y: x <= y,
               ">=": lambda x, y: x >= y, "==": lambda x, y: abs(x - y) < 0.00001,
               "!=": lambda x, y: abs(x - y) >= 0.00001}
        while self.peek()[1] in ops:
            f = ops[self.eat()[1]]; b = self.shift()
            a = (lambda a, b, f: lambda: 1.0 if f(a(), b()) else 0.0)(a, b, f)
        return a

    def shift(self):
        a = self.add()
        while self.peek()[1] in ("<<", ">>"):
            op = self.eat()[1]; b = self.add()
            if op == "<<":
                a = (lambda a, b: lambda: float(int(a()) << int(b())))(a, b)
            else:
                a = (lambda a, b: lambda: float(int(a()) >> int(b())))(a, b)
        return a

    def add(self):
        a = self.mul()
        while self.peek()[1] in ("+", "-"):
            op = self.eat()[1]; b = self.mul()
            a = (lambda a, b: lambda: a() + b())(a, b) if op == "+" else (lambda a, b: lambda: a() - b())(a, b)
        return a

    def mul(self):
        a = self.unary()
        while self.peek()[1] in ("*", "/", "%"):
            op = self.eat()[1]; b = self.unary()
            if op == "*":
                a = (lambda a, b: lambda: a() * b())(a, b)
            elif op == "/":
                def d(a=a, b=b):
                    y = b()
                    return a() / y if y != 0 else 0.0
                a = d
            else:
                def m(a=a, b=b):
                    y = int(abs(b()))
                    return float(int(abs(a())) % y) if y else 0.0
                a = m
        return a

    def unary(self):
        op = self.peek()[1]
        if op == "-":
            self.eat(); a = self.unary(); return lambda: -a()
        if op == "+":
            self.eat(); return self.unary()
        if op == "!":
            self.eat(); a = self.unary(); return lambda: 1.0 if a() == 0 else 0.0
        return self.power()

    def power(self):
        a = self.postfix()
        if self.peek()[1] == "^":
            self.eat(); b = self.unary()
            def p(a=a, b=b):
                try:
                    return float(math.pow(a(), b()))
                except (ValueError, OverflowError):
                    return 0.0
            return p
        return a

    def postfix(self):
        a = self.primary()
        return a

    def primary(self):
        kind, val = self.peek()
        V, M = self.ctx.v, self.ctx.mem
        if kind == "num":
            self.eat(); x = float(val); return lambda: x
        if kind == "str":
            self.eat(); x = val[1:-1]; return lambda: x
        if kind == "name" and val.startswith("#"):
            self.eat(); key = val.lower(); S = self.ctx.strings
            return lambda: S.get(key, "")
        if val == "(":
            self.eat()
            body = self.program(")")
            self.eat(")")
            return body
        if kind == "name":
            self.eat()
            name = val.lower()
            if name == "$pi":
                return lambda: math.pi
            if self.peek()[1] == "(":
                return self.call(name)
            if self.peek()[1] == "[":
                self.eat("[")
                idx = self.expr() if self.peek()[1] != "]" else (lambda: 0.0)
                self.eat("]")
                if name == "gmem":
                    G = self.ctx.gmem
                    return lambda: G[ival(idx())]
                return lambda: M[ival(V.get(name, 0.0) + idx())]
            return lambda: V.get(name, 0.0)
        raise SyntaxError("unexpected %r (token %d)" % (val, self.i))

    def args(self):
        self.eat("(")
        out = []
        self._argnames = []
        start = self.i
        while self.peek()[1] != ")":
            tok = self.peek()
            self._argnames.append(tok[1].lower() if tok[1] else None)
            out.append(self.argseq())
            if self.peek()[1] == ",":
                self.eat()
        self.eat(")")
        self._argname0 = self._argnames[0] if self._argnames else None
        return out

    def argseq(self):
        # an argument may be a ';' sequence (as in loop bodies)
        items = []
        while self.peek()[1] not in (",", ")"):
            if self.peek()[1] == ";":
                self.eat(); continue
            items.append(self.expr())
            if self.peek()[1] == ";":
                self.eat()
        def run(items=items):
            r = 0.0
            for f in items:
                r = f()
            return r
        return run

    def call(self, name):
        A = self.args()
        argnames = list(self._argnames)
        self._argnames = argnames
        self._argname0 = argnames[0] if argnames else None
        ctx, V, M = self.ctx, self.ctx.v, self.ctx.mem
        if name == "loop":
            n, body = A
            def lp():
                for _ in range(max(0, ival(n()))):
                    body()
                return 0.0
            return lp
        if name == "while" and self.peek()[1] == "(":   # v1.4: while(condition) ( code )
            cond = A[0]
            self.eat("("); code = self.program(")"); self.eat(")")
            def wh2():
                c = 0
                while cond() != 0:
                    code()
                    c += 1
                    if c > 10000000:
                        raise RuntimeError("while() ran away")
                return 0.0
            return wh2
        if name == "while":
            body = A[0]
            def wh():
                c = 0
                while body() != 0:
                    c += 1
                    if c > 10000000:
                        raise RuntimeError("while() ran away")
                return 0.0
            return wh
        simple = {
            "sin": math.sin, "cos": math.cos, "tan": math.tan, "sqrt": lambda x: math.sqrt(max(0.0, x)),
            "sqr": lambda x: x * x, "abs": abs, "floor": math.floor, "ceil": math.ceil,
            "log": lambda x: math.log(x) if x > 0 else -1e300,
            "log10": lambda x: math.log10(x) if x > 0 else -1e300,
            "exp": lambda x: math.exp(min(700, x)), "atan": math.atan, "atan2": math.atan2,
            "min": min, "max": max, "pow": lambda a, b: math.pow(a, b),
            "sign": lambda x: (x > 0) - (x < 0),
        }
        if name in simple:
            f = simple[name]
            if len(A) == 1:
                a0 = A[0]; return lambda: float(f(a0()))
            a0, a1 = A; return lambda: float(f(a0(), a1()))
        if name == "spl":
            a0 = A[0]
            return lambda: V.get("spl%d" % ival(a0()), 0.0)
        if name == "slider":                     # v1.4
            a0 = A[0]; names = ctx.slider_names
            return lambda: V.get(names.get(ival(a0()), "?"), 0.0)
        if name in ("file_mem", "file_var"):     # v1.4
            return lambda: 0.0
        if name == "rand":
            a0 = A[0] if A else (lambda: 1.0)
            return lambda: ctx.rng.random() * a0()
        if name == "memset":
            d, val, ln = A
            def ms():
                a, x, n = ival(d()), val(), ival(ln())
                M[a:a + n] = [x] * n
                return float(a)
            return ms
        if name in ("fft", "ifft"):
            b, sz = A
            inv = name == "ifft"
            def ff():
                a, n = ival(b()), ival(sz())
                if a // 65536 != (a + 2 * n - 1) // 65536:
                    raise RuntimeError("fft buffer crosses a 65536 boundary")
                z = np.array(M[a:a + 2 * n:2]) + 1j * np.array(M[a + 1:a + 2 * n:2])
                # EEL2 uses e^(-i) forward, both directions unscaled
                y = np.fft.ifft(z) * n if inv else np.fft.fft(z)
                M[a:a + 2 * n:2] = y.real.tolist()
                M[a + 1:a + 2 * n:2] = y.imag.tolist()
                return 0.0
            return ff
        if name in ("fft_permute", "fft_ipermute"):
            return lambda: 0.0
        if name in ("strcpy", "strcat"):         # v1.3
            key0 = self._argname0; src = A[1]
            def sc_():
                v = src()
                v = v if isinstance(v, str) else ("%g" % v)
                ctx.strings[key0] = (ctx.strings.get(key0, "") + v) if name == "strcat" else v
                return key0
            return sc_
        if name == "sprintf":
            fmt, rest = A[1], A[2:]
            key0 = self._argname0
            def spf2():
                vals = [r() for r in rest]
                f = fmt()
                conv = re.findall(r"%[-+ #0-9.]*([a-zA-Z%])", f)
                conv = [c for c in conv if c != "%"]
                txt = f % tuple(int(v) if c == "d" else v for v, c in zip(vals, conv))
                ctx.strings[key0] = txt
                return key0
            return spf2
        def self_col():
            return (V.get("gfx_r", 1.0), V.get("gfx_g", 1.0), V.get("gfx_b", 1.0), V.get("gfx_a", 1.0))
        if name == "gfx_measurestr":
            s0, wt, ht = A[0], self._argnames[1], self._argnames[2]
            def ms_():
                txt = s0()
                txt = ctx.strings.get(txt, txt) if isinstance(txt, str) and txt.startswith("#") else txt
                sz = ctx.fonts.get(ctx.font, 13.0)
                V[wt] = 0.56 * sz * len(str(txt)); V[ht] = sz
                return 0.0
            return ms_
        if name == "gfx_drawstr":
            s0 = A[0]
            def ds_():
                txt = s0()
                txt = ctx.strings.get(txt, txt) if isinstance(txt, str) and txt.startswith("#") else txt
                sz = ctx.fonts.get(ctx.font, 13.0)
                ctx.calls.append(("gfx_drawstr", str(txt), V.get("gfx_x", 0.0), V.get("gfx_y", 0.0),
                                  sz, ctx.fontbold.get(ctx.font, 0), self_col()))
                V["gfx_x"] = V.get("gfx_x", 0.0) + 0.56 * sz * len(str(txt))
                return 0.0
            return ds_
        if name == "gfx_drawchar":               # v1.4: recorded as a one-letter gfx_drawstr
            c0 = A[0]
            def dc_():
                sz = ctx.fonts.get(ctx.font, 13.0)
                ctx.calls.append(("gfx_drawstr", chr(int(c0())), V.get("gfx_x", 0.0), V.get("gfx_y", 0.0),
                                  sz, ctx.fontbold.get(ctx.font, 0), self_col()))
                V["gfx_x"] = V.get("gfx_x", 0.0) + 0.56 * sz
                return 0.0
            return dc_
        if name.startswith("gfx_") or name in ("slider_automate", "sliderchange"):
            def gf(A=A):
                vals = [a() for a in A]
                if name == "gfx_setfont":
                    ctx.font = int(vals[0]) if vals else 0
                    if len(vals) >= 3:
                        ctx.fonts[ctx.font] = vals[2]
                        ctx.fontbold[ctx.font] = 1 if len(vals) >= 4 and int(vals[3]) == 98 else 0
                    V["gfx_texth"] = float(ctx.fonts.get(ctx.font, 13.0))
                ctx.calls.append((name,) + tuple(vals) + (self_col(),))
                if name == "gfx_showmenu":
                    return float(ctx.menu_answer)
                return 0.0
            return gf
        if name == "time_precise":
            return lambda: ctx.time
        if True:   # user function (looked up when called)
            nargs = len(A)
            def uf():
                f = ctx.funcs.get(name)
                if f is None:
                    raise NameError("unknown function " + name + "()")
                params, body, locs, store = f
                if len(params) != nargs:
                    raise TypeError("%s() takes %d arguments, got %d" % (name, len(params), nargs))
                vals = [a() for a in A]
                saved = [V.get(p, 0.0) for p in params]
                savedl = [V.get(p, 0.0) for p in locs]
                for p_, v_ in zip(params, vals):
                    V[p_] = v_
                for p_ in locs:
                    V[p_] = store.get(p_, 0.0)
                try:
                    return body()
                finally:
                    for p_ in locs:
                        store[p_] = V.get(p_, 0.0)
                    for p_, v_ in zip(locs, savedl):
                        V[p_] = v_
                    for p_, v_ in zip(params, saved):
                        V[p_] = v_
            return uf
        raise NameError("unsupported function " + name + "()")


class FX:
    def __init__(self, path, srate=48000, seed=1):
        src = open(path, encoding="utf-8").read()
        self.ctx = Ctx()
        m = re.search(r"^options:.*gmem=(\S+)", src, re.M)
        if m:
            self.ctx.gmem = GMEM.setdefault(m.group(1), GMem())
        self.gmem = self.ctx.gmem
        self.ctx.rng.seed(seed)
        self.sliders = {}
        self.ctx.slider_names = self.sliders
        self.desc = None
        sections, cur = {}, None
        for line in src.split("\n"):
            if line.startswith("@"):
                cur = line.strip().split()[0]
                sections[cur] = []
                continue
            if cur:
                sections[cur].append(line)
            else:
                m = re.match(r"slider(\d+):(?:([A-Za-z_]\w*)=)?([-\d.]+)<", line)
                if m:
                    n = int(m.group(1))
                    var = (m.group(2) or "slider%d" % n).lower()
                    self.sliders[n] = var
                    self.ctx.v[var] = float(m.group(3))
                if line.startswith("desc:"):
                    self.desc = line[5:].strip()
        self.code = {}
        for k, lines in sections.items():
            p = Parser(tokenize("\n".join(lines)), self.ctx)
            self.code[k] = p.program()
            if p.i != len(p.t):
                raise SyntaxError("%s: stopped early at token %d" % (k, p.i))
        self.ctx.v["srate"] = float(srate)
        self.ctx.v["samplesblock"] = 512.0
        self.run("@init")
        self.run("@slider")

    def run(self, sec):
        if sec in self.code:
            self.code[sec]()

    def gfx(self, w=760, h=440, mouse_x=-1, mouse_y=-1, mouse_cap=0, wheel=0, dt=0.05):
        V = self.ctx.v
        V.update(gfx_w=float(w), gfx_h=float(h), mouse_x=float(mouse_x), mouse_y=float(mouse_y),
                 mouse_cap=float(mouse_cap), mouse_wheel=float(wheel))
        self.ctx.calls = []
        self.ctx.time += dt
        self.run("@gfx")
        return self.ctx.calls

    def var(self, name):
        return self.ctx.v.get(name.lower(), 0.0)

    def transport(self, playing, pos):
        self.ctx.v["play_state"] = 1.0 if playing else 0.0
        self.ctx.v["play_position"] = float(pos)

    def set_slider(self, n, val):
        self.ctx.v[self.sliders[n]] = float(val)
        self.run("@slider")

    def process(self, left, right, block=512, sc_left=None, sc_right=None):
        V = self.ctx.v
        smp = self.code.get("@sample")
        outl, outr = [0.0] * len(left), [0.0] * len(right)
        if sc_left is not None and sc_right is None:
            sc_right = sc_left
        V["num_ch"] = 4.0 if sc_left is not None else 2.0
        for i in range(len(left)):
            if i % block == 0:
                V["samplesblock"] = float(min(block, len(left) - i))
                self.run("@block")
                if V.get("play_state", 0.0):     # v1.4: the next block starts this much later
                    V["play_position"] = V.get("play_position", 0.0) + min(block, len(left) - i) / V["srate"]
            V["spl0"], V["spl1"] = float(left[i]), float(right[i])
            if sc_left is not None:
                V["spl2"], V["spl3"] = float(sc_left[i]), float(sc_right[i])
            smp()
            outl[i], outr[i] = V.get("spl0", 0.0), V.get("spl1", 0.0)
        return outl, outr


def load(path, srate=48000, seed=1):
    return FX(path, srate, seed)
