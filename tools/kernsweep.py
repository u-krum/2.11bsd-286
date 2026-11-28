#!/usr/bin/env python3
"""Compile a kernel tree's C sources through the port's toolchain.

usage: kernsweep.py [-k DIR] [-v] BSDDIR [NAME...]

BSDDIR is the earlier port's bsd/ directory (old-bsd-port/bsd): its
machine layer in sys/i286, its 2.11BSD kernel sources in sys/sys, and the
configuration files its build generated in build/gen.  Each .c goes
through cc/cpp, cc/c0, cc/c1 and cc/as, as the kernel build will, with
that build's include layout and -DKERNEL.  Nothing is linked.

For each source this reports the first stage that fails and the first
of its diagnostics; -v prints them all.  The summary counts sources by
the stage they reached, which is the measure of how far the compiler is
from the kernel.  NAME limits the sweep to sources whose name contains
it.  -k keeps every intermediate file in DIR.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.abspath(os.path.join(HERE, ".."))
CC = os.path.join(TOP, "cc")
CPP = os.path.join(CC, "cpp", "cpp")
C0 = os.path.join(CC, "c0", "c0")
C1 = os.path.join(CC, "c1", "c1")
AS = os.path.join(CC, "as", "as")

DIRS = ["sys/i286", "sys/sys", "build/gen"]
STAGES = ["cpp", "c0", "c1", "as"]
TIMEOUT = 10


def stage(cmd):
    """Run one stage; a stage that runs past TIMEOUT is a failure too."""
    try:
        r = subprocess.run(cmd, capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=TIMEOUT,
                           errors="replace")
    except subprocess.TimeoutExpired:
        return False, "did not finish in %d seconds" % TIMEOUT
    out = (r.stdout + r.stderr).strip()
    if r.returncode < 0:
        out = ("killed by signal %d\n" % -r.returncode) + out
    return r.returncode == 0 and not out, out


def compile_one(bsd, path, work):
    base = os.path.splitext(os.path.basename(path))[0]
    w = os.path.join(work, base)
    legacy_inc = os.path.join(bsd, "include", "sys")
    if os.path.isdir(legacy_inc):
        inc = ["-I" + legacy_inc,
               "-I" + os.path.join(bsd, "build", "gen"),
               "-I" + os.path.join(bsd, "include"),
               "-I" + os.path.dirname(path)]
    else:
        inc = ["-I" + os.path.join(bsd, "build", "include"),
               "-I" + os.path.join(bsd, "h"),
               "-I" + bsd,
               "-I" + os.path.join(bsd, "build", "gen"),
               "-I" + os.path.dirname(path)]
    cmds = [
        [CPP, "-P", "-DKERNEL"] + inc + [path, w + ".i"],
        [C0, w + ".i", w + ".1", w + ".2"],
        [C1, w + ".1", w + ".2", w + ".s"],
        [AS, "-o", w + ".o", w + ".s"],
    ]
    for name, cmd in zip(STAGES, cmds):
        ok, out = stage(cmd)
        if not ok:
            return name, out
    return "ok", ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-k")
    ap.add_argument("-v", action="store_true")
    ap.add_argument("bsd")
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    bsd = os.path.abspath(a.bsd)
    work = a.k or tempfile.mkdtemp(prefix="kernsweep.")
    os.makedirs(work, exist_ok=True)
    dirs = DIRS
    if not os.path.isdir(os.path.join(bsd, "include", "sys")):
        dirs = ["i286", "sys", "build/gen"]
    srcs = []
    for d in dirs:
        p = os.path.join(bsd, d)
        srcs += [os.path.join(p, n) for n in sorted(os.listdir(p))
                 if n.endswith(".c")]
    if a.names:
        srcs = [s for s in srcs if any(n in os.path.basename(s)
                                       for n in a.names)]
    count = {s: 0 for s in STAGES + ["ok"]}
    try:
        for s in srcs:
            st, out = compile_one(bsd, s, work)
            count[st] += 1
            rel = os.path.relpath(s, bsd)
            if st == "ok":
                if a.v:
                    print("ok   %s" % rel)
                continue
            lines = out.splitlines() or ["(no message)"]
            print("FAIL %-28s %-3s %s" % (rel, st, lines[0]))
            if a.v:
                for l in lines[1:]:
                    print("\t" + l)
    finally:
        if not a.k:
            shutil.rmtree(work, ignore_errors=True)
    n = len(srcs)
    print("%d sources: %d through as; failed at cpp %d, c0 %d, c1 %d, as %d"
          % (n, count["ok"], count["cpp"], count["c0"], count["c1"],
             count["as"]))
    return 0 if count["ok"] == n else 1


if __name__ == "__main__":
    sys.exit(main())
