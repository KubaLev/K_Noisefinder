# K_JSFX to C v1.02 - turns a JSFX's sound code into a C++ class that needs no REAPER.
#
#   python3 "K_JSFX to C v1.02.py" <plugin.jsfx> <out folder> [<K_JSFX runner v1.4.py>]
#
# Writes nf_engine.h and nf_engine.cpp (class NfEngine, on top of nf_base.h). Every section is translated, the window (@gfx) too: its
# drawing calls go to nf_base.h, which makes a list of them. Texts are numbers that stand for a text, as in REAPER. Works on every NoiseFinder version, so a fix in the REAPER version is translated again, never typed again.
# Unlike the fast test runner every copy has its own numbers, and the small print of REAPER's language is followed (checked against
# REAPER's own published compiler, WDL eel2): what counts as true, dividing by nothing, square roots of negatives, whole loop counts, rand().
import importlib.util, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SECTIONS = ("@init", "@slider", "@block", "@sample", "@serialize", "@gfx")
MATH1 = {"sin": "std::sin", "cos": "std::cos", "tan": "std::tan", "sqrt": "root", "sqr": "sq", "abs": "std::fabs", "floor": "std::floor", "ceil": "std::ceil",
         "log": "std::log", "log10": "std::log10", "exp": "std::exp", "atan": "std::atan", "asin": "std::asin", "acos": "std::acos", "sign": "sgn"}
MATH2 = {"atan2": "std::atan2", "min": "mn", "max": "mx", "pow": "power"}
HOST = {"rand": 1, "memset": 3, "memcpy": 3, "fft": 2, "ifft": 2, "fft_permute": 2, "fft_ipermute": 2, "convolve_c": 3, "time_precise": 0, "sliderchange": 1,
        "slider_automate": 1, "midirecv": 4, "midisend": 4, "file_var": 2, "file_mem": 3, "file_avail": 1,
        "file_open": 1, "file_close": 1, "file_riff": 3, "strcpy": 2, "strcat": 2, "strlen": 1, "str_getchar": 2, "str_setchar": 3,
        "gfx_set": 4, "gfx_rect": 5, "gfx_line": 5, "gfx_circle": 5, "gfx_triangle": 6, "gfx_arc": 6, "gfx_blit": 11, "gfx_setfont": 3, "gfx_drawstr": 1,
        "gfx_measurestr": 3, "gfx_showmenu": 1, "gfx_getdropfile": 2, "gfx_getimgdim": 3, "gfx_setimgdim": 3}
BYREF = ("midirecv", "file_var", "file_riff", "gfx_measurestr", "gfx_getimgdim")          # these write into what they are given


def tokenizer(path):
    s = importlib.util.spec_from_file_location("k_runner", path); m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
    return m.tokenize


class T:
    def __init__(self):
        self.vars, self.bodies, self.args, self.statics, self.odds, self.texts, self.named = {}, [], {}, [], [], [], []

    def load(self, toks):
        self.t, self.i, self.loc = toks, 0, {}
        return self.seq(None)

    def pk(self):
        return self.t[self.i][1] if self.i < len(self.t) else None

    def eat(self, v=None):
        x = self.t[self.i][1]
        if v is not None and x != v:
            raise SyntaxError("expected %r, got %r near %s" % (v, x, " ".join(str(q[1]) for q in self.t[max(0, self.i - 12):self.i + 5])))
        self.i += 1
        return x

    # Everything has a value in this language. what() makes an expression: (code, kind), kind "b" for a yes/no that hasn't been made a number yet
    def seq(self, stop):
        out = []
        while self.pk() is not None and self.pk() != stop:
            if self.pk() == ";":
                self.eat(); continue
            if self.pk() == "function":
                self.func(); continue
            out.append(self.assign())
            if self.pk() not in (";", stop, None):
                raise SyntaxError("missing ; before %r" % self.pk())
        if not out:
            return "0.0"
        if len(out) == 1:
            return out[0]
        return "({ " + " ".join(o + ";" for o in out) + " })"

    def func(self):
        self.eat(); name = self.eat().lower(); self.eat("("); ps, ls = [], []
        while self.pk() != ")":
            x = self.eat()
            if x != ",": ps.append(x.lower())
        self.eat()
        while self.pk() in ("local", "instance", "global", "globals", "static"):
            if self.pk() != "local":
                raise SyntaxError("not covered: %s(...) in function %s" % (self.pk(), name))
            self.eat(); self.eat("(")
            while self.pk() != ")":
                x = self.eat()
                if x != ",": ls.append(x.lower())
            self.eat()
        if name in self.args:
            raise SyntaxError("function %s is there twice" % name)
        old = self.loc; self.loc = {p: "a_" + p for p in ps}; self.loc.update({l: "S->%s_%s" % (name, l) for l in ls})
        self.statics += ["%s_%s" % (name, l) for l in ls]
        self.args[name] = len(ps)
        self.eat("("); body = self.seq(")"); self.eat(")"); self.loc = old
        self.bodies.append(("double u_%s(%s)" % (name, ", ".join("double a_" + p for p in ps)), body))

    def var(self, n):
        n = n.lower()
        if n in self.loc:
            return self.loc[n]
        if n in ("spl0", "spl1"):
            return n
        if "." in n:
            raise SyntaxError("not covered: " + n)
        self.vars[n] = 1
        return "v_" + n

    def assign(self):
        a = self.tern(); op = self.pk()
        if op == "=":
            self.eat(); return "(%s = kept(%s))" % (a, self.assign())
        if op in ("+=", "-=", "*=", "/="):
            self.eat(); return "(%s %s %s)" % (a, op, self.assign())
        return a

    def yes(self, c):
        m = re.fullmatch(r"(lt|le|gt|ge)\((.*)\)", c, re.S)       # a plain comparison is already yes or no
        return "tr(%s)" % c

    def tern(self):
        c = self.lor()
        if self.pk() == "?":
            self.eat(); a = self.assign(); b = "0.0"
            if self.pk() == ":":
                self.eat(); b = self.assign()
            return "(tr(%s) ? (double) (%s) : (double) (%s))" % (c, a, b)
        return c

    # REAPER's own order of things (eel2.y), which isn't C's: && and || count the same, left to right; % before / before *; - before +
    def lor(self):
        a = self.bit(); seen = set()
        while self.pk() in ("&&", "||"):
            o = self.eat(); seen.add(o); a = "b(tr(%s) %s tr(%s))" % (a, o, self.bit())
            if o == "&&" and "||" in seen: self.odd("&& after ||")
        return a

    def odd(self, what):                      # places where C or a pretend REAPER could read the code otherwise
        self.odds.append((what, " ".join(str(q[1]) for q in self.t[max(0, self.i - 14):self.i + 4])))

    def bit(self):
        a = self.cmp()
        while self.pk() in ("&", "|"):
            o = self.eat(); a = self.inorder("andi" if o == "&" else "ori", a, self.cmp())
        return a

    def cmp(self):
        a = self.add()
        while self.pk() in ("<", ">", "<=", ">=", "==", "!="):
            o = self.eat(); a = self.inorder({"<": "lt", "<=": "le", ">": "gt", ">=": "ge", "==": "same", "!=": "diff"}[o], a, self.add())
        return a

    def row(self, op, lower, code):
        a = lower()
        while self.pk() == op:
            self.eat(); a = code % (a, lower())
        return a

    def add(self): return self.row("+", self.sub, "(%s + %s)")
    def sub(self): return self.row("-", self.mul, "(%s - %s)")
    def mul(self): return self.row("*", self.div, "(%s * %s)")
    def div(self): return self.row("/", self.mod, "(%s / %s)")

    def mod(self):
        j = self.i; a = self.un()
        while self.pk() == "%":
            if j and self.t[j - 1][1] in ("*", "/"): self.odd("% after " + self.t[j - 1][1])
            self.eat(); a = self.inorder("md", a, self.un())
        return a

    def un(self):
        if self.pk() == "-":
            self.eat(); return "(-%s)" % self.un()
        if self.pk() == "+":
            self.eat(); return self.un()
        if self.pk() == "!":
            self.eat(); return "b(!tr(%s))" % self.un()
        a = self.prim()
        if self.pk() == "^":
            self.eat(); return self.inorder("power", a, self.un())
        return a

    def prim(self):
        k, x = self.t[self.i]; self.i += 1
        if k == "num":
            return repr(float(x))
        if x == "(":
            c = self.seq(")"); self.eat(")")
            return self.index("(%s)" % c)
        if k == "str":
            v = x[1:-1]
            if v not in self.texts: self.texts.append(v)
            return "%d.0" % (1000 + self.texts.index(v))
        if k == "name" and x.startswith("#"):
            v = x.lower()
            if v not in self.named: self.named.append(v)
            return "%d.0" % (1 + self.named.index(v))
        if k != "name":
            raise SyntaxError("unexpected %r" % (x,))
        n = x.lower()
        if n == "$pi":
            return "3.141592653589793"
        if self.pk() == "[":
            if n == "gmem":
                self.eat(); i = self.assign(); self.eat("]"); return "gm(%s)" % i
            return self.index(self.var(n))
        if self.pk() != "(":
            return self.var(n)
        self.eat("(")
        if n == "loop":
            c = self.assign(); self.eat(","); body = self.seq(")"); self.eat(")")
            return "({ for (long n_ = cnt(%s); n_ > 0; --n_) { %s; } 0.0; })" % (c, body)
        if n == "while":
            c = self.seq(")"); self.eat(")")
            if self.pk() == "(":
                self.eat(); body = self.seq(")"); self.eat(")")
                return "({ while (tr(%s)) { %s; } 0.0; })" % (c, body)
            return "({ long n_ = 1048576; while (tr(%s) && --n_ > 0) {} 0.0; })" % c
        a = []
        while self.pk() != ")":
            a.append(self.assign())
            if self.pk() == ",": self.eat()
        self.eat(")")
        return self.index(self.call(n, a))

    def index(self, a):
        while self.pk() == "[":
            self.eat(); i = "0.0" if self.pk() == "]" else self.assign(); self.eat("]"); a = "mm(%s + %s)" % (a, i)
        return a

    # C++ may work out a function's values in any order, and Windows does it from the right. Where one of them does something (a call, a random number,
    # a value stored), they are written out one after another, from the left, as REAPER does it.
    def inorder(self, name, *a):
        if len(a) > 1 and any(re.search(r"\b[uf]_\w+\(|\({|[^=!<>]=[^=]", x) for x in a) and sum(not re.fullmatch(r"[-(). \de]+", x) for x in a) > 1:
            return "({ %s %s(%s); })" % (" ".join("const double q%d_ = %s;" % (i, x) for i, x in enumerate(a)), name, ", ".join("q%d_" % i for i in range(len(a))))
        return "%s(%s)" % (name, ", ".join(a))

    def call(self, n, a):
        if n in self.args:
            if len(a) != self.args[n]:
                raise SyntaxError("%s wants %d values and gets %d" % (n, self.args[n], len(a)))
            return self.inorder("u_" + n, *a)
        if n == "slider": return "sl(%s)" % a[0]
        if len(a) == 1 and n in MATH1: return "%s(%s)" % (MATH1[n], a[0])
        if len(a) == 2 and n in MATH2: return self.inorder(MATH2[n], a[0], a[1])
        if n == "sprintf":
            p = ["const double q%d_ = %s;" % (i, x) for i, x in enumerate(a)]
            return "({ %s const double qs_[] = { %s }; f_sprintf(q0_, q1_, qs_, %d); })" % (" ".join(p), ", ".join(["q%d_" % i for i in range(2, len(a))] or ["0.0"]), len(a) - 2)
        if n == "gfx_rect" and len(a) == 4: a = a + ["1.0"]
        if n in ("gfx_getdropfile",) and len(a) == 1: a = a + ["0.0"]
        if n == "gfx_line" and len(a) == 4: a = a + ["1.0"]
        if n == "gfx_circle" and len(a) in (3, 4): a = a + ["0.0"] * (5 - len(a))
        if n in BYREF and HOST.get(n) == len(a): return "f_%s(%s)" % (n, ", ".join(a + (["v_samplesblock"] if n == "midirecv" else [])))
        if HOST.get(n) == len(a):
            return self.inorder("f_" + n, *(a + (["v_samplesblock"] if n == "midirecv" else [])))
        raise SyntaxError("not covered: %s with %d values" % (n, len(a)))


def main():
    src, out = sys.argv[1], sys.argv[2]; tok = tokenizer(sys.argv[3] if len(sys.argv) > 3 else os.path.join(HERE, "K_JSFX runner v1.4.py"))
    text = open(src, encoding="utf-8").read()
    p = re.split(r"^(@\w+).*$", text, flags=re.M); head, sec = p[0], dict(zip(p[1::2], p[2::2]))
    clean = lambda s: "\n".join(re.sub(r"//.*", "", q) for q in re.sub(r"/\*.*?\*/", "", s, flags=re.S).split("\n"))
    t = T(); code = {}
    sliders = []
    for n, var, d, lo, hi, step, names, label in re.findall(r"^slider(\d+):(?:([A-Za-z_]\w*)=)?([-\d.]+)<([-\d.]+),([-\d.]+)(?:,([-\d.]+))?(?:\{([^}]*)\})?>-?(.*)$", head, re.M):
        sliders.append((int(n), (var or "slider" + n).lower(), float(d), float(lo), float(hi), float(step or 0), names, label.strip()))
    for v in ("gfx_x", "gfx_y", "gfx_w", "gfx_h", "gfx_a", "gfx_r", "gfx_g", "gfx_b", "gfx_mode", "gfx_dest", "mouse_x", "mouse_y", "mouse_cap", "mouse_wheel", "gfx_ext_retina", "srate", "samplesblock", "play_state", "play_position", "beat_position", "tempo", "ts_num", "ts_denom"): t.vars[v] = 1
    for s in sliders: t.vars[s[1]] = 1
    for s in SECTIONS: code[s] = t.load(tok(clean(sec.get(s, ""))))
    gname = re.search(r"maxmem=(\d+)", head); mem = int(gname.group(1)) if gname else 8000000
    ver = re.search(r"^desc:(.*)$", head, re.M).group(1).strip()
    kn = re.search(r"^function kindname\(k\) \((.*)$", text, re.M)               # the sound types' names stand in the window's code
    kinds = {int(a): b for a, b in re.findall(r'k == (\d+) \? "([^"]+)"', kn.group(1))} if kn else {}
    rest = re.findall(r': "([^"]+)"', kn.group(1)) if kn else []
    if kinds: kinds = [kinds.get(i, rest[-1] if rest else "Type %d" % i) for i in range(max(kinds) + 1)]
    if len(set(kinds)) != len(kinds): sys.exit("two sound types got the same name, look at kindname(): %s" % kinds)
    names = sorted(t.vars); q = lambda s: '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
    h = ["// Made by K_JSFX to C v1.02 from %s. Don't edit: change the .jsfx and translate again." % os.path.basename(src), "#pragma once", '#include "nf_base.h"', "",
         "struct NfSlider { int number; const char* id; double standard, lowest, highest, step; const char* choices; const char* label; };", "",
         "class NfEngine : public NfBase", "{", "public:", "    static const char* const name;", "    static const int sliderCount;", "    static const NfSlider sliders[];", "    static const int kindCount;", "    static const char* const kindNames[];", "",
         "    NfEngine();", "    void init();        // @init: at the start, and when the sample rate changes", "    void slider();      // @slider: after the host changed one",
         "    void block();       // @block", "    void sample();      // @sample: spl0 and spl1 in and out", "    void serialize();   // @serialize", "    void gfx();         // @gfx: one picture of the window, as a list of what to draw", "    void* here() override { return S; }", "    void back(void* s) override { S = (Own*) s; }", "    double* find(const char* variable);", "",
         "    double spl0 = 0, spl1 = 0;"]
    h += ["    double " + ", ".join("v_%s = 0" % n for n in names[i:i + 8]) + ";" for i in range(0, len(names), 8)]
    # a function's own numbers keep their last value until the next call, and REAPER keeps a set of them for every section
    h += ["", "    struct Own", "    {"] + ["        double " + ", ".join("%s = 0" % n for n in t.statics[i:i + 8]) + ";" for i in range(0, len(t.statics), 8)]
    h += ["    };", "    Own own[%d]; Own* S = own;" % len(SECTIONS), ""]
    h += ["    %s;" % s for s, _ in t.bodies] + ["};", ""]
    c = ["// Made by K_JSFX to C v1.02 from %s. Don't edit: change the .jsfx and translate again." % os.path.basename(src), '#include "nf_engine.h"', "",
         '#if defined(__clang__)\n#pragma clang diagnostic ignored "-Wgnu-statement-expression"\n#pragma clang diagnostic ignored "-Wunused-value"\n#pragma clang diagnostic ignored "-Wparentheses-equality"\n#endif', "",
         "const char* const NfEngine::name = %s;" % q(ver), "const int NfEngine::sliderCount = %d;" % len(sliders), "const NfSlider NfEngine::sliders[] = {"]
    c += ["    { %d, %s, %r, %r, %r, %r, %s, %s }," % (n, q(v), d, lo, hi, st, q(nm), q(lb)) for n, v, d, lo, hi, st, nm, lb in sliders] + ["};", "const int NfEngine::kindCount = %d;" % len(kinds), "const char* const NfEngine::kindNames[] = { %s };" % ", ".join([q(k) for k in kinds] + ["nullptr"]), ""]
    c += ["NfEngine::NfEngine() : NfBase(%d, 1000000)" % mem, "{"] + ["    SL[%d] = &v_%s; v_%s = %r;" % (n, v, v, d) for n, v, d, *_ in sliders] + ["    static const char* const t[] = { %s };" % ", ".join([q(x) for x in t.texts] + ["nullptr"]), "    literals = t; literalCount = %d;" % len(t.texts)] + ["    pen.%s = &v_gfx_%s;" % (p, p) for p in ("x", "y", "a", "mode", "dest", "r", "g", "b")] + ["}", ""]
    for s, b in t.bodies: c += [s.replace("double u_", "double NfEngine::u_", 1), "{ return %s; }" % b]
    for s in SECTIONS: c += ["", "void NfEngine::%s()" % s[1:], "{ S = &own[%d]; (void) (%s); }" % (SECTIONS.index(s), code[s])]
    c += ["", "double* NfEngine::find(const char* n)", "{", "    static const struct { const char* n; double NfEngine::* p; } all[] = {"] + ["        { %s, &NfEngine::v_%s }," % (q(n), n) for n in names]
    c += ["    };", "    for (auto& a : all) if (!std::strcmp(a.n, n)) return &(this->*a.p);", "    return nullptr;", "}", ""]
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "nf_engine.h"), "w").write("\n".join(h)); open(os.path.join(out, "nf_engine.cpp"), "w").write("\n".join(c))
    print("%s: %d functions, %d numbers, %d sliders, sound types: %s" % (ver, len(t.bodies), len(names), len(sliders), ", ".join(kinds)))
    for o in t.odds: print("  read REAPER's way:", *o)


main()
