#!/usr/bin/env python3
"""Check fetch's cryptography against the host's: Python's hashlib and
hmac, and the openssl command (ChaCha20, Poly1305, X25519).

usage: cryptotest.py [-n CASES] [-s SEED] [-k DIR] [host] [c] [asm]

The cases are generated here, built into a table with ctest.c, and run
three ways, all of them unless some are named:

    host  the C, compiled for this machine
    c     the C, compiled by the port's compiler, on a 286 in QEMU
    asm   the same with the inner loops in crypto286.s

Cases lean on carries and edges: keys and messages of all ones, lengths
around block sizes, and field elements at and above 2^255 - 19.  The AEAD
has no openssl command, so what it should give is put together here from
openssl's ChaCha20 and Poly1305 as RFC 8439 section 2.8 says; fetch
against a real server is the other check of it.  Exit status 0 means
every case matched.
"""
import argparse
import hashlib
import hmac
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(HERE)
TOP = os.path.abspath(os.path.join(SRC, "..", ".."))
CC = os.path.join(TOP, "cc")
RUN286 = os.path.join(TOP, "tools", "run286", "run286.py")
OPENSSL = "openssl"
MODULES = ["sha256.c", "chapoly.c", "x25519.c"]
P = 2 ** 255 - 19
PERRUN = 24000          # bytes of cases in one 286 run's data segment


def openssl(args, data=b""):
    return subprocess.run([OPENSSL] + args, input=data, capture_output=True,
                          check=True).stdout


def chacha(key, nonce, counter, data):
    if not data:
        return b""
    iv = counter.to_bytes(4, "little") + nonce
    return openssl(["enc", "-chacha20", "-K", key.hex(), "-iv", iv.hex()],
                   data)


def poly(key, data):
    with tempfile.NamedTemporaryFile() as f:
        f.write(data)
        f.flush()
        out = openssl(["mac", "-macopt", "hexkey:" + key.hex(), "-in", f.name,
                       "POLY1305"])
    return bytes.fromhex(out.decode().strip())


def x25519(scalar, point, work):
    priv = os.path.join(work, "priv.der")
    pub = os.path.join(work, "pub.der")
    with open(priv, "wb") as f:
        f.write(bytes.fromhex("302e020100300506032b656e04220420") + scalar)
    with open(pub, "wb") as f:
        f.write(bytes.fromhex("302a300506032b656e032100") + point)
    r = subprocess.run([OPENSSL, "pkeyutl", "-derive", "-keyform", "DER",
                        "-inkey", priv, "-peerform", "DER", "-peerkey", pub],
                       capture_output=True)
    if r.returncode == 0:
        return r.stdout
    # openssl refuses to give the all-zero result of a point of low order
    u = (int.from_bytes(point, "little") & (2 ** 255 - 1)) % P
    if u in (0, 1, P - 1) or u in LOW_ORDER:
        return bytes(32)
    sys.exit("openssl pkeyutl failed: " + r.stderr.decode())


# the u coordinates of the points of order 8
LOW_ORDER = (
    325606250916557431795983626356110631294008115727848805560023387167927233504,
    39382357235489614581723060781553021112529911719440698176882885853963445705823,
)


def aead(key, nonce, aad, text):
    otk = chacha(key, nonce, 0, bytes(32))
    ct = chacha(key, nonce, 1, text)

    def pad(b):
        return b + bytes(-len(b) % 16)
    mac = pad(aad) + pad(ct) + len(aad).to_bytes(8, "little") + \
        len(ct).to_bytes(8, "little")
    return ct + poly(otk, mac)


def label(secret, name, ctx, olen):
    full = b"tls13 " + name
    info = olen.to_bytes(2, "big") + bytes([len(full)]) + full + \
        bytes([len(ctx)]) + ctx
    return hmac.new(secret, info + b"\x01", hashlib.sha256).digest()[:olen]


def blob(r, n):
    k = r.random()
    if k < 0.15:
        return b"\xff" * n
    if k < 0.2:
        return bytes(n)
    return r.randbytes(n)


def length(r, most):
    if r.random() < 0.5:
        return min(most, r.choice([0, 1, 15, 16, 17, 31, 32, 33, 47, 55, 56,
                                   63, 64, 65, 119, 120, 127, 128, 129,
                                   255, 256, 257]))
    return r.randint(0, most)


def generate(r, n, work):
    """A list of (name, op, [arguments], expected result)."""
    cases = []

    def add(name, op, args, want):
        cases.append((name, op, args, want.hex()))

    for _ in range(n):
        m = blob(r, length(r, 600))
        step = r.choice([1, 7, 63, 64, 65, 255])
        add("sha256", 1, [m, bytes([step])], hashlib.sha256(m).digest())
    for _ in range(n // 2):
        k, m = blob(r, r.randint(0, 64)), blob(r, length(r, 200))
        add("hmac", 2, [k, m], hmac.new(k, m, hashlib.sha256).digest())
    for _ in range(n // 2):
        s = r.randbytes(32)
        name = r.choice([b"key", b"iv", b"finished", b"derived",
                         b"c hs traffic", b"s ap traffic", b"traffic upd"])
        ctx = r.choice([b"", r.randbytes(32)])
        olen = r.choice([12, 32, 32, 1])
        add("label", 3, [s, name + b"\0", ctx, bytes([olen])],
            label(s, name, ctx, olen))
    for _ in range(n):
        k, nonce = blob(r, 32), blob(r, 12)
        ctr = r.choice([0, 1, 0xffff, 0xfffffff0, r.getrandbits(31)])
        m = blob(r, length(r, 300))
        if not m:
            m = b"x"
        add("chacha20", 4, [k, nonce, ctr.to_bytes(4, "little"), m],
            chacha(k, nonce, ctr, m))
    # the key and message that carry furthest, at every length of one block
    for i in range(1, 49):
        k, m = b"\xff" * 32, b"\xff" * i
        add("poly1305", 5, [k, m], poly(k, m))
    # h just below, at and above 2^130 - 5 before the last reduction
    for last in range(0xf0, 0x100):
        k = b"\x02" + bytes(31)
        m = bytes([last]) + b"\xff" * 15
        add("poly1305", 5, [k, m], poly(k, m))
    for _ in range(n * 2):
        k, m = blob(r, 32), blob(r, max(1, length(r, 400)))
        add("poly1305", 5, [k, m], poly(k, m))
    points = [0, 1, 2, 9, P - 2, P - 1, P, P + 1, P + 2, P + 18,
              2 ** 255 - 1, 2 ** 256 - 1, 2 ** 255 + 9] + list(LOW_ORDER)
    for u in points:
        k, pt = blob(r, 32), u.to_bytes(32, "little")
        add("x25519", 6, [k, pt], x25519(k, pt, work))
    for _ in range(max(4, n // 4)):
        k, pt = blob(r, 32), blob(r, 32)
        add("x25519", 6, [k, pt], x25519(k, pt, work))
    for _ in range(n // 2):
        k, nonce = r.randbytes(32), r.randbytes(12)
        aad = r.randbytes(r.choice([5, 0, 16, 17]))
        m = blob(r, length(r, 500))
        add("aead", 7, [k, nonce, aad, m], aead(k, nonce, aad, m))
    # elements around 0, p, 2p and 2^256, where the folding carries
    near = [v + d for v in (0, 38, P, 2 * P, 2 ** 255, 2 ** 256 - 38)
            for d in (-2, -1, 0, 1, 2, 19, 37) if 0 <= v + d < 2 ** 256]
    near.append(2 ** 256 - 1)

    def element():
        k = r.random()
        if k < 0.5:
            return r.choice(near)
        if k < 0.7:     # words that are all ones or all zeros
            return sum(r.choice([0, 0xffff, 1]) << (16 * i)
                       for i in range(16))
        return r.getrandbits(256)

    def packed(v):
        return (v % P).to_bytes(32, "little")

    for _ in range(n * 5):
        x, y = element(), element()
        s = (x + y) % P
        d = (s - y) % P
        add("field", 8, [x.to_bytes(32, "little"), y.to_bytes(32, "little")],
            packed(x + y) + packed(x - y) + packed(x * y) + packed(s * d) +
            packed(d * d))
    return cases


def table(cases):
    b = bytearray()
    for _, op, args, _ in cases:
        b.append(op)
        for a in args:
            b += len(a).to_bytes(2, "little") + a
    b.append(0)
    lines = [",".join(str(x) for x in b[i:i + 20])
             for i in range(0, len(b), 20)]
    return "u8 cases[] = {\n" + ",\n".join(lines) + "\n};\n"


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        sys.exit("%s failed:\n%s%s" % (cmd[0], r.stdout, r.stderr))
    return r.stdout


def run_host(work, cases):
    exe = os.path.join(work, "ctest")
    run(["clang", "-std=gnu89", "-w", "-fsigned-char",
         "-Wno-implicit-function-declaration", "-Wno-implicit-int",
         "-fno-builtin", "-I", work, "-I", SRC, "-o", exe,
         os.path.join(HERE, "ctest.c")] +
        [os.path.join(SRC, m) for m in MODULES])
    return run([exe])


def run_286(work, cases, asm):
    flags = ["-Di286"] + ([] if asm else ["-DPORTABLE"])
    outs = []
    for src in [os.path.join(HERE, "ctest.c")] + \
            [os.path.join(SRC, m) for m in MODULES]:
        base = os.path.join(work, os.path.basename(src)[:-2] +
                            ("-asm" if asm else "-c"))
        run([os.path.join(CC, "cpp", "cpp"), "-P"] + flags +
            ["-I" + work, "-I" + SRC, src, base + ".i"])
        run([os.path.join(CC, "c0", "c0"), base + ".i", base + ".1",
             base + ".2"])
        run([os.path.join(CC, "c1", "c1"), base + ".1", base + ".2",
             base + ".s"])
        outs.append(base + ".s")
    libs = [os.path.join(CC, "lib286", f) for f in ("long.s", "float.s")]
    if asm:
        libs.append(os.path.join(SRC, "crypto286.s"))
    return run([sys.executable, "-I", RUN286, "-t", "300",
                "--as", os.path.join(CC, "as", "as"),
                "--ld", os.path.join(CC, "ld", "ld")] + libs + outs)


def check(way, work, cases):
    with open(os.path.join(work, "cases.h"), "w") as f:
        f.write(table(cases))
    if way == "host":
        out = run_host(work, cases)
    else:
        out = run_286(work, cases, way == "asm")
    lines = out.split("\n")[:-1]
    bad = []
    for i, (name, op, args, want) in enumerate(cases):
        got = lines[i] if i < len(lines) else "(nothing)"
        if got != want:
            bad.append((name, args, want, got))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=80)
    ap.add_argument("-s", type=int, default=1)
    ap.add_argument("-k")
    ap.add_argument("ways", nargs="*")
    a = ap.parse_args()
    ways = a.ways or ["host", "c", "asm"]
    work = a.k or tempfile.mkdtemp(prefix="cryptotest.")
    os.makedirs(work, exist_ok=True)
    try:
        cases = generate(random.Random(a.s), a.n, work)
        runs, size = [[]], 0
        for c in cases:
            n = 1 + sum(2 + len(x) for x in c[2])
            if size + n > PERRUN:
                runs.append([])
                size = 0
            runs[-1].append(c)
            size += n
        failed = 0
        for way in ways:
            bad = []
            for group in runs:
                bad += check(way, work, group)
            for name, args, want, got in bad[:6]:
                print("FAIL %s %s: %s\n  want %s\n  got  %s" % (
                    way, name, " ".join(x.hex() for x in args), want, got))
            names = {}
            for c in cases:
                names[c[0]] = names.get(c[0], 0) + 1
            print("%s: %d cases, %d failed (%s)" % (
                way, len(cases), len(bad),
                " ".join("%s %d" % kv for kv in names.items())))
            failed += len(bad)
        return 1 if failed else 0
    finally:
        if not a.k:
            shutil.rmtree(work)


if __name__ == "__main__":
    sys.exit(main())
