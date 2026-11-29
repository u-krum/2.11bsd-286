#!/usr/bin/env python3
"""Check cc/lib286/float.s against the host's IEEE arithmetic, in QEMU.

usage: fptest.py [-n CASES] [-s SEED] [-k DIR] [-f FLOAT.S] [--as AS --ld LD]

Cases are generated here, with the answer the host's IEEE doubles give
(Python floats, and the C conversion to float through ctypes), and are
written as a table into a driver that calls each helper in turn from
16-bit code under tools/run286.  The driver also sets every register
to a sentinel before each call and checks it after, because the helpers
promise to keep all of them (docs/ABI.md section 5).

The generator leans on the cases that matter: random bit patterns over
the whole exponent range, so overflow, underflow and subnormals come up;
subtractions of nearby and of far smaller values, where cancellation and
rounding with lost bits happen; exact halfway cases; zeros of both signs,
infinities, NaNs and the extremes.  float.s has one NaN to give
(docs/ABI.md section 5), which is what a case expects wherever IEEE gives
any; a comparison with one says "greater".

A run holds about 2300 cases (the data segment is under 64K), so -n
larger than that is several runs.  -f tests another copy of float.s.  Exit status 0 means every case
matched.
"""
import argparse
import ctypes
import math
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
FLOAT_S = os.path.join(TOP, "cc", "lib286", "float.s")
RUN286 = os.path.join(TOP, "tools", "run286", "run286.py")

PERRUN = 2200

# op number, helper, kind
OPS = [
    ("fadd", "bin"), ("fsub", "bin"), ("fmul", "bin"), ("fdiv", "bin"),
    ("fcmp", "cmp"), ("fldf", "ldf"), ("fstf", "stf"), ("fint", "int"),
    ("flng", "lng"), ("fif", "if"), ("flf", "lf"), ("fulf", "ulf"),
    ("fneg", "neg"),
]
OPNO = {name: i for i, (name, _) in enumerate(OPS)}


def dbits(x):
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def bitsd(b):
    return struct.unpack("<d", struct.pack("<Q", b))[0]


def words(b, n=4):
    return [(b >> (16 * i)) & 0xFFFF for i in range(n)]


NAN = 0x7FF8000000000000
FNAN = 0x7FC00000


def tofloat(x):
    """The host C conversion of a double to float: nearest, overflow to inf."""
    if math.isnan(x):
        return FNAN
    return struct.unpack("<I", struct.pack("<f", ctypes.c_float(x).value))[0]


def rnd_double(r):
    """A finite double: random bits, or a random value of a random size."""
    k = r.random()
    if k < 0.4:
        while True:
            x = bitsd(r.getrandbits(64))
            if math.isfinite(x):
                return x
    if k < 0.5:   # subnormal
        return bitsd(r.getrandbits(52) | (r.getrandbits(1) << 63))
    if k < 0.6:   # small exact integers and halves
        return r.randint(-4096, 4096) / r.choice([1, 2, 4, 8])
    return r.uniform(-1, 1) * 2.0 ** r.randint(-60, 60)


SPECIAL = [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf,
           bitsd(NAN), bitsd(0xFFF8000000000000), bitsd(0x7FF0000000000001),
           5e-324, -5e-324, 2.2250738585072014e-308, 1.7976931348623157e308,
           -1.7976931348623157e308, 0.5, 3.0]


def operand(r):
    return r.choice(SPECIAL) if r.random() < 0.08 else rnd_double(r)


def ieee(op, a, b):
    """The bits of the IEEE result; NAN for any NaN."""
    try:
        if op == "fadd":
            v = a + b
        elif op == "fsub":
            v = a - b
        elif op == "fmul":
            v = a * b
        elif b == 0:
            if a == 0 or math.isnan(a):
                v = math.nan
            else:
                v = math.copysign(math.inf, a) * math.copysign(1, b)
        else:
            v = a / b
    except OverflowError:
        v = math.copysign(math.inf, a) * math.copysign(1, b)
    return NAN if math.isnan(v) else dbits(v)


def tie_with_lost_bits(r, op):
    """a and b whose sum or difference, aligned and truncated to 64 bits,
    is exactly half way between two doubles while bits of b were shifted
    out: the case where the lost bits alone decide the rounding, and where
    a subtraction's true result is below the computed one."""
    while True:
        ma = (1 << 52) | r.getrandbits(52)
        mb = (1 << 52) | r.getrandbits(52)
        d = r.randint(12, 63)
        bm = mb << 11
        lost = bm & ((1 << d) - 1)
        bm >>= d
        sub = r.random() < 0.7
        m = (ma << 11) - bm if sub else (ma << 11) + bm
        if not lost or m <= 0:
            continue
        while m >= 1 << 64:
            m >>= 1   # a sum that carried: no longer quite a tie, which is
                      # worth having too
        while m < 1 << 63:
            m <<= 1
        if (m & 0x7FF) != 0x400:
            continue
        e = r.randint(-20, 20)
        a = math.ldexp(ma, e - 52) * r.choice([1, -1])
        b = math.ldexp(mb, e - 52 - d)
        b = math.copysign(b, a) if sub == (op == "fsub") else math.copysign(b, -a)
        return a, b


def gen_bin(r, op):
    while True:
        a = operand(r)
        k = r.random()
        if op in ("fadd", "fsub") and k < 0.25:
            a, b = tie_with_lost_bits(r, op)
        elif op in ("fadd", "fsub") and k < 0.5:
            # near values, and values far smaller: cancellation and lost bits
            e = r.randint(0, 70)
            b = a * 2.0 ** -e * r.uniform(1, 2) * r.choice([1, -1])
            if r.random() < 0.3:
                b = bitsd(dbits(b) ^ r.getrandbits(12))
        elif k < 0.6:
            # a halfway case: b one bit below a's last place, or a tie
            b = math.ldexp(1.0, math.frexp(a)[1] - 54) if a else 1.0
            b *= r.choice([1, -1, 3, -3])
        else:
            b = operand(r)
        if not (math.isfinite(a) and math.isfinite(b)) and r.random() < 0.5:
            continue
        return a, dbits(b), words(ieee(op, a, b))


def gen(r, op):
    """One case: (a as a double's bits, b's four words, the wanted words)."""
    if op in ("fadd", "fsub", "fmul", "fdiv"):
        a, b, want = gen_bin(r, op)
        return dbits(a), words(b), want
    if op == "fcmp":
        a = operand(r)
        b = a if r.random() < 0.1 else operand(r)
        if r.random() < 0.2:
            b = bitsd(dbits(a) ^ r.choice([1, 1 << 63, 1 << 40]))
        c = (a > b) - (a < b)
        if math.isnan(a) or math.isnan(b):
            c = 1
        return dbits(a), words(dbits(b)), [c & 0xFFFF]
    if op == "fldf":
        f = r.getrandbits(32)
        if r.random() < 0.05:       # infinities and NaNs
            f |= 0x7F800000
            if r.random() < 0.5:
                f &= ~0x7FFFFF
        v = struct.unpack("<f", struct.pack("<I", f))[0]
        return f, [0] * 4, words(NAN if math.isnan(v) else dbits(v))
    if op == "fstf":
        a = operand(r)
        k = r.random()
        if k < 0.3:   # near the float range's ends
            a = r.uniform(-1, 1) * 2.0 ** r.randint(-160, 130)
        elif k < 0.5:  # a halfway case for float
            f = r.getrandbits(32) & 0x7F7FFFFF
            a = struct.unpack("<f", struct.pack("<I", f))[0]
            a = bitsd(dbits(a) | (1 << 28) | (r.getrandbits(1) * r.getrandbits(28)))
        return dbits(a), [0] * 4, words(tofloat(a), 2)
    if op == "fint":
        a = r.uniform(-32767.99, 32767.99) / r.choice([1, 1, 100, 1e4])
        if r.random() < 0.1:
            a = r.choice([0.0, -0.0, 0.5, -0.5, 1e-300])
        return dbits(a), [0] * 4, [int(a) & 0xFFFF]
    if op == "flng":
        a = r.uniform(-2147483647.9, 2147483647.9) / 2.0 ** r.randint(0, 40)
        return dbits(a), [0] * 4, words(int(a) & 0xFFFFFFFF, 2)
    if op == "fif":
        n = r.randint(-32768, 32767)
        return 0, [n & 0xFFFF, 0, 0, 0], words(dbits(float(n)))
    if op == "flf":
        n = r.randint(-2 ** 31, 2 ** 31 - 1) >> r.randint(0, 31)
        return 0, words(n & 0xFFFFFFFF, 2) + [0, 0], words(dbits(float(n)))
    if op == "fulf":
        n = r.getrandbits(32) >> r.randint(0, 31)
        return 0, words(n, 2) + [0, 0], words(dbits(float(n)))
    if op == "fneg":
        a = operand(r)
        return dbits(a), [0] * 4, words(dbits(a) ^ (1 << 63))
    raise ValueError(op)


DRIVER_HEAD = r"""
	cpu	286
	bits	16
	section	.text
	global	_main
	extern	_out, fltacc, fres, fcmpres
	extern	fadd, fsub, fmul, fdiv, fcmp, fldf, fstf
	extern	fint, flng, fif, flf, fulf, fneg

; a record: op, a (4 words), b (4 words), the wanted words (up to 4)
%define	OP	0
%define	A	2
%define	B	10
%define	WANT	18
%define	RECSZ	26

; every register a sentinel, the helper called, its arguments popped,
; and every register checked
%macro	callh	2
	mov	ax,0x1111
	mov	bx,0x2222
	mov	cx,0x3333
	mov	dx,0x4444
	mov	di,0x5555
	mov	[savesi],si
	call	%1
	add	sp,%2
	call	chkregs
%endmacro

; a binary operation's arguments: the accumulator, then b by value
%macro	binop	0
	push	word [si+B+6]
	push	word [si+B+4]
	push	word [si+B+2]
	push	word [si+B]
	push	word fltacc
%endmacro

_main:
	push	bp
	mov	bp,sp
	push	si
	push	di
	mov	si,cases
.next:
	cmp	si,cases_end
	jb	.go
	jmp	.done			; no near conditional jump on a 286
.go:
	mov	ax,[si+A]
	mov	[fltacc],ax
	mov	ax,[si+A+2]
	mov	[fltacc+2],ax
	mov	ax,[si+A+4]
	mov	[fltacc+4],ax
	mov	ax,[si+A+6]
	mov	[fltacc+6],ax
	mov	word [regbad],0
	mov	bx,[si+OP]
	shl	bx,1
	jmp	[optab+bx]
"""

STUBS = {
    "bin": """
	binop
	callh	{h},10
	mov	di,fltacc
	mov	cx,4
	jmp	compare
""",
    "cmp": """
	binop
	callh	{h},10
	mov	di,fcmpres
	mov	cx,1
	jmp	compare
""",
    "ldf": """
	lea	ax,[si+A]
	push	ax
	push	word fltacc
	callh	{h},4
	mov	di,fltacc
	mov	cx,4
	jmp	compare
""",
    "stf": """
	push	word scratch
	push	word fltacc
	callh	{h},4
	mov	di,scratch
	mov	cx,2
	jmp	compare
""",
    "int": """
	push	word fltacc
	callh	{h},2
	mov	di,fres
	mov	cx,1
	jmp	compare
""",
    "lng": """
	push	word fltacc
	callh	{h},2
	mov	di,fres
	mov	cx,2
	jmp	compare
""",
    "if": """
	push	word [si+B]
	push	word fltacc
	callh	{h},4
	mov	di,fltacc
	mov	cx,4
	jmp	compare
""",
    "lf": """
	push	word [si+B+2]
	push	word [si+B]
	push	word fltacc
	callh	{h},6
	mov	di,fltacc
	mov	cx,4
	jmp	compare
""",
    "neg": """
	push	word fltacc
	callh	{h},2
	mov	di,fltacc
	mov	cx,4
	jmp	compare
""",
}
STUBS["ulf"] = STUBS["lf"]

DRIVER_TAIL = r"""
; sentinels as they were set, and si as it was pushed
chkregs:
	cmp	ax,0x1111
	jne	.bad
	cmp	bx,0x2222
	jne	.bad
	cmp	cx,0x3333
	jne	.bad
	cmp	dx,0x4444
	jne	.bad
	cmp	di,0x5555
	jne	.bad
	cmp	si,[savesi]
	jne	.bad
	ret
.bad:
	mov	word [regbad],1
	mov	si,[savesi]
	ret

; cx words at di against the record's wanted words
compare:
	push	di
	push	cx
	lea	bx,[si+WANT]
.loop:
	mov	ax,[di]
	cmp	ax,[bx]
	jne	.fail
	add	di,2
	add	bx,2
	dec	cx
	jnz	.loop
	pop	cx
	pop	di
	cmp	word [regbad],0
	jne	.fail1
	jmp	.ok
.fail:
	pop	cx
	pop	di
.fail1:
	inc	word [nfail]
	; "F index regbad w..." : what the helper left
	mov	ax,'F'
	call	putc
	mov	ax,[ncase]
	call	putn
	mov	ax,[regbad]
	call	putn
.wloop:
	mov	ax,[di]
	call	putn
	add	di,2
	dec	cx
	jnz	.wloop
	mov	ax,10
	call	putc
.ok:
	inc	word [ncase]
	add	si,RECSZ
	jmp	_main.next

; a character, through out(c), which may change ax, bx, cx and dx
putc:
	push	ax
	push	bx
	push	cx
	push	dx
	push	ax
	call	_out
	add	sp,2
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	ret

; a space and the unsigned decimal in ax
putn:
	push	ax
	push	bx
	push	dx
	mov	bx,ax
	mov	ax,' '
	call	putc
	mov	ax,bx
	xor	dx,dx
	push	word 0xffff
.digit:
	mov	bx,10
	div	bx
	push	dx
	xor	dx,dx
	test	ax,ax
	jnz	.digit
.out:
	pop	ax
	cmp	ax,0xffff
	je	.end
	add	ax,'0'
	call	putc
	jmp	.out
.end:
	pop	dx
	pop	bx
	pop	ax
	ret

_main.done:
	mov	ax,'N'
	call	putc
	mov	ax,[ncase]
	call	putn
	mov	ax,[nfail]
	call	putn
	mov	ax,10
	call	putc
	mov	ax,[nfail]
	pop	di
	pop	si
	pop	bp
	ret

	section	.bss
savesi:	resw	1
regbad:	resw	1
ncase:	resw	1
nfail:	resw	1
scratch: resw	4
"""


def driver(cases):
    out = [DRIVER_HEAD]
    for name, kind in OPS:
        out.append("op_%s:" % name)
        out.append(STUBS[kind].format(h=name))
    out.append(DRIVER_TAIL)
    out.append("\tsection\t.data\noptab:\n")
    for name, _ in OPS:
        out.append("\tdw\top_%s\n" % name)
    out.append("cases:\n")
    for op, a, b, want in cases:
        w = [OPNO[op]] + words(a) + b + (want + [0, 0, 0, 0])[:4]
        out.append("\tdw\t" + ",".join(str(x) for x in w) + "\n")
    out.append("cases_end:\n")
    return "".join(out)


def describe(case, got):
    op, a, b, want = case
    def d(w):
        return repr(bitsd(sum(x << (16 * i) for i, x in enumerate(w))))
    if op in ("fadd", "fsub", "fmul", "fdiv", "fcmp"):
        args = "%s, %s" % (repr(bitsd(a)), d(b))
    elif op == "fldf":
        args = repr(struct.unpack("<f", struct.pack("<I", a & 0xFFFFFFFF))[0])
    elif op in ("fif", "flf", "fulf"):
        args = str(b[:2])
    else:
        args = repr(bitsd(a))
    if len(want) == 4:
        return "%s(%s): got %s, want %s" % (op, args, d(got), d(want))
    return "%s(%s): got %s, want %s" % (op, args, got, want)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=6600)
    ap.add_argument("-s", type=int, default=1)
    ap.add_argument("-k")
    ap.add_argument("-f", default=FLOAT_S)
    ap.add_argument("--as", dest="asm")
    ap.add_argument("--ld")
    a = ap.parse_args()
    r = random.Random(a.s)
    cases = []
    for i in range(a.n):
        op = OPS[i % len(OPS)][0]
        x, b, want = gen(r, op)
        cases.append((op, x, b, want))
    work = a.k or tempfile.mkdtemp(prefix="fptest.")
    os.makedirs(work, exist_ok=True)
    tools = ["--as", a.asm, "--ld", a.ld] if a.asm else []
    total = bad = 0
    for start in range(0, len(cases), PERRUN):
        batch = cases[start:start + PERRUN]
        path = os.path.join(work, "drv%d.s" % (start // PERRUN))
        with open(path, "w") as f:
            f.write(driver(batch))
        p = subprocess.run([sys.executable, "-I", RUN286] + tools
                           + [os.path.abspath(a.f), path], capture_output=True, text=True)
        done = False
        for line in p.stdout.splitlines():
            f = line.split()
            if f and f[0] == "F":
                i, regbad, got = int(f[1]), int(f[2]), [int(x) for x in f[3:]]
                bad += 1
                if bad <= 20:
                    msg = describe(batch[i], got)
                    if regbad:
                        msg += " (a register was not kept)"
                    print("FAIL " + msg)
            elif f and f[0] == "N":
                total += int(f[1])
                done = int(f[1]) == len(batch)
        if not done:
            print("FAIL batch %d did not finish:\n%s%s"
                  % (start // PERRUN, p.stdout[-500:], p.stderr[-500:]))
            return 1
    print("%d cases, %d failures" % (total, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
