#!/usr/bin/env python3
"""Generate the operator tests: every operator, type, operand shape and
context c1's code tables have to cover.

usage: genops.py [-o DIR] [-l]

Writes DIR/o_*.c (default: this directory), each a test program in the
tests286 style: it prints "N value" for case N, and the PDP-11's output
for it is its expected result (mkexpect.sh).  -l lists the cases of each
file instead, one per line as "file N description", so a failure in
run.sh's diff can be read back to what it tested.

The nine hand-written tests check what a person thought of; these check
the cross product, so a code table missing for one operand shape is
found by the test and not by the kernel.  The dimensions:

  types     char, unsigned char, int, unsigned, long, unsigned long,
            float, double
  shapes    an automatic, a global, a register (int and unsigned), *p,
            sp->m, v[k], *(q + k) (a pointer computed at run time), a
            call's result, a constant, and an expression
  contexts  the value used, the value tested (if), and for effect
  operators every binary, assignment, unary, increment and comparison
            operator, and && || ?: on top of them

Same-type operands get every left shape against every right shape;
mixed types (the usual conversions, and assignment's) get the common
shapes.  Values are fixed and chosen so that nothing is undefined on
either machine: no division by zero, shift counts in range, and every
float value exact in binary, so the PDP-11's doubles and IEEE's agree.
"""
import argparse
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))

# type name, C type, the left operand's value, the right operand's
TYPES = [
    ("c", "char", "-100", "3"),
    ("uc", "unsigned char", "200", "3"),
    ("i", "int", "-12345", "3"),
    ("u", "unsigned", "50000", "3"),
    ("l", "long", "-1234567L", "3L"),
    ("ul", "unsigned long", "0xB2D05E00L", "3L"),	# 3000000000
    ("f", "float", "2.5", "0.5"),
    ("d", "double", "-6.25", "0.25"),
]
T = {t[0]: t for t in TYPES}
INTS = ["c", "uc", "i", "u", "l", "ul"]
FLOATS = ["f", "d"]

# shapes: an lvalue or a value of type t, for the left operand (L) or the
# right (R).  Each is a format with {r} for the role and {t} for the type.
LVAL = {
    "auto": "{r}a_{t}",
    "glob": "{r}g_{t}",
    "reg": "{r}r_{t}",
    "ptr": "*{r}p_{t}",
    "mem": "{r}s->m_{t}",
    "idx": "{r}v_{t}[k1]",
    "cptr": "*({r}q_{t} + k0)",
}
RVAL = dict(LVAL)
RVAL["call"] = "{r}f_{t}()"
RVAL["expr"] = "({r}g_{t} + z_{t})"

# constants by operator class, as a right operand
def consts(t, op):
    if t in FLOATS:
        return ["1.0", "0.75", "-4.0"] if op in ("/", "/=") else \
               ["0.0", "1.0", "0.75", "-3.5"]
    big = "100000L" if t in ("l", "ul") else "1000"
    if op in ("<<", ">>", "<<=", ">>="):
        return ["0", "1", "3"] + (["17", "20"] if t in ("l", "ul") else
                                  ["15"] if t in ("i", "u") else [])
    if op in ("/", "%", "/=", "%="):
        return ["1", "3", "-7", big]
    return ["0", "1", "-1", "3", big] + \
           (["0x7fffffffL"] if t in ("l", "ul") else
            ["0377"] if t in ("c", "uc") else ["0x7fff"])


def lshapes(t):
    return [s for s in LVAL if s != "reg" or t in ("i", "u")]


def rshapes(t):
    return [s for s in RVAL if s != "reg"]


def lval(t, shape, role="l"):
    return LVAL[shape].format(r=role, t=t)


def rval(t, shape, role="r"):
    return RVAL[shape].format(r=role, t=t)


# PDPFORMS: what 2.11BSD's own compiler cannot do, found by running these
# tests on the PDP-11, and how each case is written for it instead.  The
# 286 compiles the case as it is; the PDP-11 computes the same value
# another way, under #ifdef pdp11, so its output is still the expected
# result.  Each form below was checked to give the value the 286 does.
#
#   x++ and x-- of a float or a double: no code table, even for effect;
#	x += 1, and ((x += 1) - 1) for the value
#   a long or unsigned long ^= through a pointer, the value wanted: no
#	code table; (x = x ^ y)
#   ! && || of a long expression: register overflow; written with != 0
#   unsigned long x /= 1 and x %= -7, x at or above 2**31: x becomes 0
#	unless the value is passed as an argument; x = x / 1 and
#	sink = (x /= 1) are the same.  Each leaves x as it was, so the
#	PDP-11 is given x = x
#   an unsigned long x / 1 and x % -7 tested, x at or above 2**31: false
#	(the bug of /= and %= above); for the values the tests use both
#	are x, so the PDP-11 tests x
#   an unsigned char x++ and x--, the value wanted, where x is a member or
#	an element found through a call: the wrong value, and x
#	unchanged; ((x += 1) - 1)
#   an unsigned long converted to or from a float or double: wrong
#	values, and a division by zero when it is the divisor; the
#	values the tests use fit in a long, so through (long)

def ulf(t, u):
    """An unsigned long mixed with a floating type: PDPFORMS."""
    return (t == "ul" and u in FLOATS) or (u == "ul" and t in FLOATS)


def vialong(e):
    return "(long)(%s)" % e


BINOPS = ["+", "-", "*", "/", "%", "<<", ">>", "&", "|", "^"]
FBINOPS = ["+", "-", "*", "/"]
CMPOPS = ["==", "!=", "<", "<=", ">", ">="]
ASGOPS = ["=", "+=", "-=", "*=", "/=", "%=", "<<=", ">>=", "&=", "|=", "^="]
FASGOPS = ["=", "+=", "-=", "*=", "/="]


def ops_for(t, ops, fops):
    return fops if t in FLOATS else ops


def shiftable(t, op):
    return t not in FLOATS or op not in ("<<", ">>", "%", "&", "|", "^",
                                         "<<=", ">>=", "%=", "&=", "|=",
                                         "^=")


# the value printed: scaled for a float so its exact value is an integer
def shown(e, t):
    if t in FLOATS:
        return "(long)((%s) * 64.0)" % e
    return "(long)(%s)" % e


class Gen:
    """Cases into files of at most MAXCASES each."""
    MAXCASES = 300

    def __init__(self, outdir):
        self.outdir = outdir
        self.files = []
        self.cur = None

    def start(self, name):
        self.cur = {"name": name, "part": 0, "cases": [], "fns": [],
                    "body": [], "n": 0}
        self.files.append(self.cur)

    def weight(self, stmts):
        """About how much code a case makes, in integer cases."""
        text = " ".join(stmts)
        fl = len(re.findall(r"_[fd]\b|_[fd]\[|_[fd]\(|\d\.\d", text))
        return 1 + 2 * fl

    def case(self, desc, stmts, reset=None, pdp=None):
        """stmts: lines that print case number N with pc(N, value).
        reset: the type of the variables the case changes, which are set
        back to their values first; None if it changes nothing.
        pdp: the same case written so that the PDP-11 can do it, where
        2.11BSD's compiler cannot (see PDPFORMS); the 286 compiles stmts."""
        f = self.cur
        n = len(f["cases"])
        f["cases"].append(desc + (" (PDP-11: another form)" if pdp else ""))
        num = lambda l: [x.replace("@N", str(n)) for x in l]
        f["body"].append((reset, num(stmts), num(pdp) if pdp else None))
        f.setdefault("weights", []).append(self.weight(stmts))

    def write(self, files=True):
        listing = []
        out = []
        for f in self.files:
            cases = f["body"]
            # split by weight, so a file of float cases is shorter
            parts, cur, w = [], [], 0
            for i, c in enumerate(cases):
                if cur and w + f["weights"][i] > self.MAXCASES:
                    parts.append(cur)
                    cur, w = [], 0
                cur.append(i)
                w += f["weights"][i]
            if cur:
                parts.append(cur)
            for k, idx in enumerate(parts):
                name = f["name"] if len(parts) == 1 else \
                       "%s%d" % (f["name"], k + 1)
                if files:
                    path = os.path.join(self.outdir, name + ".c")
                    with open(path, "w") as fp:
                        fp.write(program(name, [cases[i] for i in idx]))
                out.append(name)
                for i in idx:
                    listing.append("%s %d %s" % (name, i, f["cases"][i]))
        return out, listing


def decls():
    """The variables every case can use, all reset by init()."""
    g = []
    g.append("int\tk0, k1, n17;")
    for t, ct, lv, rv in TYPES:
        for r in "lr":
            g.append("%s\t%sg_%s, %st_%s, %sv_%s[3], *%sp_%s, *%sq_%s;"
                     % (ct, r, t, r, t, r, t, r, t, r, t))
        g.append("%s\tz_%s;" % (ct, t))
    g.append("struct\tall {")
    for t, ct, lv, rv in TYPES:
        g.append("\t%s\tm_%s;" % (ct, t))
    g.append("} ls0, rs0, *ls, *rs;")
    for t, ct, lv, rv in TYPES:
        for r, v in (("l", lv), ("r", rv)):
            g.append("%s\n%sf_%s() { return (%s); }" % (ct, r, t, v))
    # for destinations whose address takes a call to compute
    for t, ct, lv, rv in TYPES:
        g.append("%s *lpf_%s() { return (&lt_%s); }" % (ct, t, t))
    g.append("struct\tall *lsf() { return (&ls0); }")
    g.append("int\tkf1() { return (1); }")
    g.append("struct\tbits { int b_i:5; unsigned b_u:7; } bits0;")
    g.append("struct\tbits *bsf() { return (&bits0); }")
    g.append("")
    g.append("init()\n{")
    g.append("\tbits0.b_i = 9; bits0.b_u = 100;")
    g.append("\tk0 = 0; k1 = 1; n17 = 17;")
    g.append("\tls = &ls0; rs = &rs0;")
    for t, ct, lv, rv in TYPES:
        g.append("\tz_%s = 0;" % t)
        for r, v in (("l", lv), ("r", rv)):
            g.append("\t%sg_%s = %st_%s = %sv_%s[1] = %ss0.m_%s = %s;"
                     % (r, t, r, t, r, t, r, t, v))
            g.append("\t%sp_%s = &%st_%s; %sq_%s = &%sv_%s[1];"
                     % (r, t, r, t, r, t, r, t))
    g.append("}")
    return "\n".join(g)


def autos():
    """The automatics and registers of a test function, set from the
    globals: so they hold the same values without being constants."""
    a = ["\tregister int lr_i;", "\tregister unsigned lr_u;"]
    for t, ct, lv, rv in TYPES:
        a.append("\t%s\tla_%s, ra_%s;" % (ct, t, t))
    a.append("")
    a.append("\tinit();")
    a.append("\tlr_i = lg_i; lr_u = lg_u;")
    for t, ct, lv, rv in TYPES:
        a.append("\tla_%s = lg_%s; ra_%s = rg_%s;" % (t, t, t, t))
    return "\n".join(a)


PERFN = 25


def program(name, cases):
    p = ["/*",
         " * %s: generated by genops.py, which says what it covers." % name,
         " * Each case prints its number and a value; expect/%s.out is"
         % name,
         " * what the PDP-11 printed.  genops.py -l lists the cases.",
         " */",
         decls(),
         "",
         "pc(n, v)\nlong v;\n{\n\tpri(n);\n\tout(' ');\n\tprl(v);"
         "\n\tout('\\n');\n}",
         ""]
    fns = [cases[i:i + PERFN] for i in range(0, len(cases), PERFN)]
    for k, chunk in enumerate(fns):
        p.append("t%d()\n{" % k)
        p.append(autos())
        for reset, stmts, pdp in chunk:
            if reset:
                p.append("\tinit(); la_%s = lg_%s;" % (reset, reset))
                if reset in ("i", "u"):
                    p.append("\tlr_%s = lg_%s;" % (reset, reset))
            if pdp:
                p.append("#ifdef pdp11")
                p += ["\t" + x for x in pdp]
                p.append("#else")
            for x in stmts:
                p.append("\t" + x)
            if pdp:
                p.append("#endif")
        p.append("}")
        p.append("")
    p.append("main()\n{")
    for k in range(len(fns)):
        p.append("\tt%d();" % k)
    p.append("\treturn (0);\n}")
    return "\n".join(p) + "\n"


def binary(g, t, u, op, ls, rs, rc=None):
    """t op u: left shape ls, right shape rs or the constant rc."""
    le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
    re = rc if rc is not None else rval(u, rs)
    e = "%s %s %s" % (le, op, re)
    st = t if t in FLOATS else u if u in FLOATS else "i"
    pdp = None
    if ulf(t, u):
        pe = "%s %s %s" % (vialong(le) if t == "ul" else le, op,
                           vialong(re) if u == "ul" else re)
        pdp = ["pc(@N, %s);" % shown(pe, st)]
    g.case("%s %s %s: %s" % (T[t][1], op, T[u][1], e),
           ["pc(@N, %s);" % shown(e, st)], pdp=pdp)


def gen_binary(g):
    for t in [x[0] for x in TYPES]:
        g.start("o_bin_" + t)
        for op in ops_for(t, BINOPS, FBINOPS):
            for ls in lshapes(t) + ["call", "expr"]:
                for rs in rshapes(t):
                    binary(g, t, t, op, ls, rs)
                for c in consts(t, op):
                    binary(g, t, t, op, ls, None, c)
            # a constant on the left
            for rs in ("glob", "ptr", "cptr"):
                c = "100.0" if t in FLOATS else "100"
                e = "%s %s %s" % (c, op, rval(t, rs))
                g.case("const %s %s: %s" % (op, T[t][1], e),
                       ["pc(@N, %s);" % shown(e, t if t in FLOATS else "i")])
        if t in ("l", "ul", "i", "u"):
            # a shift by a count that is a variable of each type, and 17
            for op in ("<<", ">>"):
                for cnt in ("rg_c", "rg_uc", "rg_i", "rg_u", "rg_l", "n17"):
                    if cnt == "n17" and t in ("i", "u"):
                        continue
                    for ls in ("auto", "glob", "ptr", "expr"):
                        le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
                        e = "%s %s %s" % (le, op, cnt)
                        g.case("shift: " + e, ["pc(@N, %s);" % shown(e, "i")])
                # a widened int shifted, as the kernel does: (long)n << 6
                if t in ("l", "ul"):
                    for w in ("lg_i", "lg_u", "*lp_i", "lr_i", "lg_c"):
                        for cnt in ("6", "16", "rg_i"):
                            e = "(%s)%s %s %s" % (T[t][1], w, op, cnt)
                            g.case("shift: " + e,
                                   ["pc(@N, %s);" % shown(e, "i")])


def gen_mixed(g):
    """The usual arithmetic conversions: every pair of different types."""
    g.start("o_mix")
    names = [x[0] for x in TYPES]
    for t in names:
        for u in names:
            if t == u:
                continue
            fl = t in FLOATS or u in FLOATS
            if t == "ul" and u in FLOATS:
                continue
            for op in (FBINOPS if fl else BINOPS):
                if op in ("<<", ">>"):
                    continue
                for ls, rs in (("glob", "glob"), ("auto", "ptr"),
                               ("ptr", "auto"), ("cptr", "call")):
                    binary(g, t, u, op, ls, rs)
            for op in CMPOPS:
                for ls, rs in (("glob", "glob"), ("ptr", "auto")):
                    a, b = lval(t, ls), rval(u, rs)
                    e = "%s %s %s" % (a, op, b)
                    pe = "%s %s %s" % (vialong(a) if t == "ul" else a, op,
                                       vialong(b) if u == "ul" else b)
                    alt = ulf(t, u)
                    g.case("compare %s %s %s: %s" % (T[t][1], op, T[u][1], e),
                           ["pc(@N, (long)(%s));" % e],
                           pdp=["pc(@N, (long)(%s));" % pe] if alt else None)
                    g.case("test %s %s %s: %s" % (T[t][1], op, T[u][1], e),
                           ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % e],
                           pdp=["if (%s) pc(@N, 1L); else pc(@N, 0L);" % pe]
                           if alt else None)


def gen_tested(g):
    """A binary operator's value tested, as in if (a & b): & is c0's TAND,
    which only cctab can compile, so every shape pair; the others fall
    back to computing the value, so the shapes that need it computed."""
    for t in INTS:
        g.start("o_tst_" + t)
        for op in ops_for(t, BINOPS, FBINOPS):
            lefts = lshapes(t) + ["call", "expr"] if op == "&" else \
                ["call", "expr"]
            for ls in lefts:
                le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
                rights = [rval(t, rs) for rs in rshapes(t)] + consts(t, op)
                for re in rights:
                    e = "%s %s %s" % (le, op, re)
                    pdp = None
                    if t == "ul" and (op, re) in (("/", "1"), ("%", "-7")):
                        pdp = ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % le]
                    g.case("tested %s: %s" % (T[t][1], e),
                           ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % e],
                           pdp=pdp)


def gen_compare(g):
    for t in [x[0] for x in TYPES]:
        g.start("o_cmp_" + t)
        for op in CMPOPS:
            for ls in lshapes(t) + ["call", "expr"]:
                le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
                rights = [rval(t, rs) for rs in rshapes(t)] + \
                         consts(t, "==")
                for re in rights:
                    e = "%s %s %s" % (le, op, re)
                    g.case("value %s: %s" % (T[t][1], e),
                           ["pc(@N, (long)(%s));" % e])
                    g.case("test %s: %s" % (T[t][1], e),
                           ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % e])
        # a value tested alone, its negation, and && || ?: over it
        for ls in lshapes(t) + ["call", "expr"]:
            le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
            g.case("truth %s: %s" % (T[t][1], le),
                   ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % le])
            hard = t in ("l", "ul") and ls == "expr"
            pn = "(%s) == 0" % le
            g.case("not %s: !%s" % (T[t][1], le),
                   ["if (!%s) pc(@N, 1L); else pc(@N, 0L);" % le,
                    "pc(@N, (long)!%s);" % le],
                   pdp=["if (%s) pc(@N, 1L); else pc(@N, 0L);" % pn,
                        "pc(@N, (long)(%s));" % pn] if hard else None)
            zero = "z_%s" % t
            nz = lambda x: "(%s) != 0" % x
            for a, o, b in ((le, "&&", zero), (zero, "||", le),
                            (le, "&&", rval(t, "glob"))):
                e = "%s %s %s" % (a, o, b)
                pe = "%s %s %s" % (nz(a), o, nz(b))
                g.case("logic: " + e,
                       ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % e,
                        "pc(@N, (long)(%s));" % e],
                       pdp=["if (%s) pc(@N, 1L); else pc(@N, 0L);" % pe,
                            "pc(@N, (long)(%s));" % pe] if hard else None)
            e = "%s ? %s : %s" % (le, rval(t, "glob"), rval(t, "ptr"))
            g.case("?: " + e, ["pc(@N, %s);" % shown(e, t if t in FLOATS
                                                      else "i")])
        # a tested assignment, as while ((x = y) != 0) and while (n = n/b)
        for ls in lshapes(t):
            le = lval(t, ls)
            for re in (rval(t, "glob"), "%s / %s" % (le, rval(t, "ptr")),
                       rval(t, "call")):
                e = "(%s = %s)" % (le, re)
                g.case("tested assignment: " + e,
                       ["if %s pc(@N, 1L); else pc(@N, 0L);" % e,
                        "pc(@N, %s);" % shown(le, t if t in FLOATS else "i")],
                       t)
                e2 = "(%s = %s) == 0" % (le, re)
                g.case("tested assignment: " + e2,
                       ["if (%s) pc(@N, 1L); else pc(@N, 0L);" % e2], t)


def gen_assign(g):
    for t in [x[0] for x in TYPES]:
        g.start("o_asg_" + t)
        st = t if t in FLOATS else "i"
        for op in ops_for(t, ASGOPS, FASGOPS):
            for ls in lshapes(t):
                le = lval(t, ls)
                rights = [rval(t, rs) for rs in rshapes(t)] + consts(t, op)
                for re in rights:
                    e = "%s %s %s" % (le, op, re)
                    plain = "%s = %s %s (%s)" % (le, le, op[:-1], re)
                    # for effect, then the value wanted, then tested
                    alt = t == "ul" and (op, re) in (("/=", "1"),
                                                     ("%=", "-7"))
                    g.case("effect: " + e,
                           ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["%s = %s;" % (le, le),
                                "pc(@N, %s);" % shown(le, st)]
                           if alt else None)
                    alt = t in ("l", "ul") and op == "^=" and \
                          ls in ("ptr", "mem", "idx", "cptr")
                    g.case("value: " + e,
                           ["pc(@N, %s);" % shown(e, st),
                            "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["pc(@N, %s);" % shown("(%s)" % plain, st),
                                "pc(@N, %s);" % shown(le, st)]
                           if alt else None)
            # a chain: a = b = c, and a op= b op= c; not for / % << >>,
            # where the inner result may be a zero divisor or a count
            # out of range
            if op in ("/=", "%=", "<<=", ">>="):
                continue
            # (lg op= ... inside lg op= ... would change lg twice)
            for ls in ("auto", "ptr", "cptr"):
                le = lval(t, ls)
                e = "%s %s (lg_%s %s %s)" % (le, op, t, op, rval(t, "glob"))
                after = ["pc(@N, %s);" % shown(le, st),
                         "pc(@N, %s);" % shown("lg_%s" % t, st)]
                alt = t in ("l", "ul") and op == "^=" and ls != "auto"
                pe = "(%s = %s ^ (lg_%s = lg_%s ^ %s))" % (
                    le, le, t, t, rval(t, "glob"))
                g.case("chain: " + e, ["pc(@N, %s);" % shown(e, st)] + after,
                       t, pdp=["pc(@N, %s);" % shown(pe, st)] + after
                       if alt else None)
        # increment and decrement, both ways, value and effect
        for ls in lshapes(t):
            le = lval(t, ls)
            for form, pv, pf in (("++%s", None, None),
                                 ("(%s)++", "((%s += 1) - 1)", "%s += 1"),
                                 ("--%s", None, None),
                                 ("(%s)--", "((%s -= 1) + 1)", "%s -= 1")):
                e = form % le
                alt = t in FLOATS and pv
                g.case("incr: " + e,
                       ["pc(@N, %s);" % shown(e, st),
                        "pc(@N, %s);" % shown(le, st)], t,
                       pdp=["pc(@N, %s);" % shown(pv % le, st),
                            "pc(@N, %s);" % shown(le, st)] if alt else None)
                g.case("incr effect: " + e,
                       ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                       pdp=["%s;" % (pf % le), "pc(@N, %s);" % shown(le, st)]
                       if alt else None)
        # unary operators
        for ls in lshapes(t) + ["call", "expr"]:
            le = lval(t, ls) if ls in LVAL else rval(t, ls, "l")
            for op in ("-",) if t in FLOATS else ("-", "~"):
                e = "%s%s" % (op, le)
                g.case("unary: " + e, ["pc(@N, %s);" % shown(e, st)])


# a destination that cannot be reached without a call: the call leaves
# nothing in the registers the other operand might be waiting in
CALLDEST = {
    "cmem": "lsf()->m_{t}",
    "cstar": "*lpf_{t}()",
    "cidx": "lv_{t}[kf1()]",
    "cadd": "*(lpf_{t}() + k0)",
}


def gen_calldest(g):
    for t in [x[0] for x in TYPES]:
        g.start("o_cdst_" + t)
        st = t if t in FLOATS else "i"
        for ls in CALLDEST:
            le = CALLDEST[ls].format(t=t)
            for op in ops_for(t, ASGOPS, FASGOPS):
                rights = [rval(t, rs) for rs in
                          ("auto", "glob", "ptr", "idx", "call", "expr")]
                rights += consts(t, op)
                if t in ("i", "u"):
                    rights.append("lr_%s" % ("i" if t == "i" else "u"))
                for re in rights:
                    e = "%s %s %s" % (le, op, re)
                    plain = "%s = %s %s (%s)" % (le, le, op[:-1], re)
                    alt = t == "ul" and (op, re) in (("/=", "1"),
                                                     ("%=", "-7"))
                    g.case("effect: " + e,
                           ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["%s = %s;" % (le, le),
                                "pc(@N, %s);" % shown(le, st)]
                           if alt else None)
                    alt = t in ("l", "ul") and op == "^="
                    g.case("value: " + e,
                           ["pc(@N, %s);" % shown(e, st),
                            "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["pc(@N, %s);" % shown("(%s)" % plain, st),
                                "pc(@N, %s);" % shown(le, st)]
                           if alt else None)
                # a source of another type
                for u in ("c", "i", "l", "d"):
                    if u == t or (t in FLOATS and op not in FASGOPS) or \
                       (u in FLOATS and op not in FASGOPS) or \
                       (u == "d" and t in ("uc", "u", "ul")):
                        continue
                    if op in ("<<=", ">>=") and (u in FLOATS):
                        continue
                    re = "rg_%s" % u
                    if u == "d" and op != "=" and t not in FLOATS:
                        continue
                    e = "%s %s %s" % (le, op, re)
                    pe = "%s %s %s" % (le, op, vialong(re))
                    alt = ulf(t, u)
                    g.case("mixed: " + e,
                           ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["%s;" % pe, "pc(@N, %s);" % shown(le, st)]
                           if alt else None)
            for form, pv, pf in (("++%s", None, None),
                                 ("(%s)++", "((%s += 1) - 1)", "%s += 1"),
                                 ("--%s", None, None),
                                 ("(%s)--", "((%s -= 1) + 1)", "%s -= 1")):
                e = form % le
                alt = t in FLOATS and pv
                altv = alt or pv and t == "uc" and ls in ("cmem", "cidx")
                g.case("incr: " + e,
                       ["pc(@N, %s);" % shown(e, st),
                        "pc(@N, %s);" % shown(le, st)], t,
                       pdp=["pc(@N, %s);" % shown(pv % le, st),
                            "pc(@N, %s);" % shown(le, st)] if altv else None)
                g.case("incr effect: " + e,
                       ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                       pdp=["%s;" % (pf % le), "pc(@N, %s);" % shown(le, st)]
                       if alt else None)
            # binary operators with the call on either side
            for op in ops_for(t, BINOPS, FBINOPS):
                for re in (rval(t, "glob"), rval(t, "call"), "3"):
                    if t in FLOATS and re == "3":
                        re = "0.75"
                    e = "%s %s %s" % (le, op, re)
                    g.case("binary: " + e, ["pc(@N, %s);" % shown(e, st)])
                if op not in ("/", "%", "<<", ">>"):
                    e = "%s %s %s" % (rval(t, "glob"), op, le)
                    g.case("binary: " + e, ["pc(@N, %s);" % shown(e, st)])
    g.start("o_cdst_bits")
    for m in ("b_i", "b_u"):
        le = "bsf()->%s" % m
        # the PDP-11 has no other assignment operator on a field; nor,
        # yet, has the 286 &= (docs/TODO.md)
        for op in ("=", "+=", "-=", "|=", "^="):
            for re in ("rg_i", "ra_i", "lr_i", "rf_i()", "3"):
                if re == "lr_i" and op in ("/=", "%=", "<<=", ">>="):
                    continue
                e = "%s %s %s" % (le, op, re)
                g.case("effect: " + e,
                       ["%s;" % e, "pc(@N, (long)%s);" % le], "i")
                g.case("value: " + e,
                       ["pc(@N, (long)(%s));" % e,
                        "pc(@N, (long)%s);" % le], "i")


def gen_convert(g):
    """Assignment between every pair of types, through common shapes."""
    g.start("o_cvt")
    names = [x[0] for x in TYPES]
    for t in names:
        for u in names:
            if t == u:
                continue
            srcs = [rval(u, rs) for rs in ("glob", "ptr", "auto", "call",
                                            "idx", "expr")]
            # the left values have the signs and the widths that matter;
            # a negative double into an unsigned is undefined, and an
            # unsigned long near 3e9 as a float does not scale to a long
            if not (u == "d" and t in ("uc", "u", "ul")) and \
               not (u == "ul" and t in FLOATS):
                srcs += ["lg_%s" % u, "*lp_%s" % u, "la_%s" % u]
            shapes = ["glob", "auto", "ptr", "mem", "cptr", "idx"]
            for i, src in enumerate(srcs):
                ls = shapes[i % len(shapes)]
                le = lval(t, ls)
                e = "%s = %s" % (le, src)
                pe = "%s = %s" % (le, vialong(src))
                alt = ulf(t, u)
                st = t if t in FLOATS else "i"
                g.case("convert %s = %s: %s" % (T[t][1], T[u][1], e),
                       ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                       pdp=["%s;" % pe, "pc(@N, %s);" % shown(le, st)]
                       if alt else None)
                g.case("convert value %s = %s: %s" % (T[t][1], T[u][1], e),
                       ["pc(@N, %s);" % shown(e, st)], t,
                       pdp=["pc(@N, %s);" % shown(pe, st)] if alt else None)
            # a cast, and += of another type
            e = "(%s)%s" % (T[t][1], rval(u, "ptr"))
            pe = "(%s)%s" % (T[t][1], vialong(rval(u, "ptr")))
            cs = t if t in FLOATS else "i"
            g.case("cast: " + e, ["pc(@N, %s);" % shown(e, cs)],
                   pdp=["pc(@N, %s);" % shown(pe, cs)] if ulf(t, u) else None)
            if True:
                # >>= of one integer type by another: whether the shift
                # is signed is the usual conversions' to decide
                for op in ("+=", "*=", ">>="):
                    if t not in FLOATS and u in FLOATS and op == "*=":
                        continue
                    if op == ">>=" and (t in FLOATS or u in FLOATS):
                        continue
                    le = lval(t, "ptr")
                    e = "%s %s %s" % (le, op, rval(u, "glob"))
                    pe = "%s %s %s" % (le, op, vialong(rval(u, "glob")))
                    st = t if t in FLOATS else "i"
                    g.case("mixed %s: %s" % (op, e),
                           ["%s;" % e, "pc(@N, %s);" % shown(le, st)], t,
                           pdp=["%s;" % pe, "pc(@N, %s);" % shown(le, st)]
                           if ulf(t, u) else None)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", default=HERE)
    ap.add_argument("-l", action="store_true")
    a = ap.parse_args()
    g = Gen(a.o)
    gen_binary(g)
    gen_compare(g)
    gen_tested(g)
    gen_assign(g)
    gen_mixed(g)
    gen_convert(g)
    gen_calldest(g)
    names, listing = g.write(files=not a.l)
    if a.l:
        print("\n".join(listing))
    else:
        print("%d files, %d cases" % (len(names), len(listing)))


if __name__ == "__main__":
    main()
