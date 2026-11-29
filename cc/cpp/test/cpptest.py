#!/usr/bin/env python3
"""Differential test: the port's cpp against 2.11BSD's own.

The preprocessor is 2.11BSD's lib/cpp, so the oracle is the cpp in the
reference system (tools/pdp11): the same inputs go through both and the
outputs must match byte for byte.  #elif, which the port added, has no such oracle:
the host's preprocessor stands in for it (input/elif.c).

usage: cpptest.py [-k DIR]
       cpptest.py --kernel SRCDIR

--kernel preprocesses every .c in SRCDIR through the port's cpp and
fails on any diagnostic: it is the check that a real 2.11BSD kernel
source gets through, with its headers found the way the kernel build
finds them.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
CPP = os.path.join(TOP, "cc", "cpp", "cpp")
INPUT = os.path.join(HERE, "input")
PDPRUN = os.path.join(TOP, "tools", "pdp11", "pdprun.py")
REF = os.path.join(TOP, "ref", "pdp11")

TESTS = ["t1.c", "t2.c", "t3.c", "t4.c", "t5.c"]


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        raise RuntimeError("%s failed:\n%s%s" % (cmd[0], r.stdout, r.stderr))
    return r


def reference(work):
    """The PDP-11's cpp on the same inputs, if the reference is there."""
    if not os.path.exists(os.path.join(REF, "211bsd.dsk")):
        return None
    indir = os.path.join(work, "in")
    outdir = os.path.join(work, "ref")
    os.makedirs(indir, exist_ok=True)
    for name in os.listdir(INPUT):
        shutil.copy(os.path.join(INPUT, name), indir)
    with open(os.path.join(indir, "run.sh"), "w") as f:
        f.write("mkdir -p out\n")
        for t in TESTS:
            f.write("/lib/cpp -P %s out/%s.i\n" % (t, t))
        f.write("/lib/cpp -P -DFOO=9 t1.c out/td.i\n")
        f.write("true\n")
    run([sys.executable, "-I", PDPRUN, REF, indir, outdir, "sh run.sh"])
    return outdir


def compare(work):
    ref = reference(work)
    if ref is None:
        print("skip: no reference system in ref/pdp11")
        return 0
    bad = 0
    for t in TESTS:
        ours = os.path.join(work, t + ".i")
        # a diagnostic is a result too
        subprocess.run([CPP, "-P", os.path.join(INPUT, t), ours],
                       capture_output=True)
        a = open(ours, "rb").read()
        b = open(os.path.join(ref, t + ".i"), "rb").read()
        if a != b:
            print("FAIL %s: output differs from 2.11BSD's cpp" % t)
            bad += 1
    ours = os.path.join(work, "td.i")
    subprocess.run([CPP, "-P", "-DFOO=9", os.path.join(INPUT, "t1.c"), ours],
                   capture_output=True)
    if open(ours, "rb").read() != open(os.path.join(ref, "td.i"), "rb").read():
        print("FAIL -DFOO: output differs")
        bad += 1
    return bad


def elif_test(work):
    """#elif against the host's preprocessor, line by line, blanks aside."""
    src = os.path.join(work, "elif.c")
    # an #elif after #else, in elif.c's last conditional, is an error to
    # the host and skipped here: the host gets the file without it
    text = open(os.path.join(INPUT, "elif.c")).read()
    with open(src, "w") as f:
        f.write(text.replace("#elif 1\nint no15;\n", ""))
    ours = os.path.join(work, "elif.i")
    run([CPP, "-P", os.path.join(INPUT, "elif.c"), ours])
    host = run(["cc", "-E", "-P", "-x", "c", src]).stdout

    def lines(t):
        return [x.strip() for x in t.splitlines() if x.strip()]

    if lines(open(ours).read()) != lines(host):
        print("FAIL elif: %r, the host's %r"
              % (lines(open(ours).read()), lines(host)))
        return 1
    return 0


def kernel(srcdir):
    """Every kernel source through cpp, with the kernel's include layout."""
    work = tempfile.mkdtemp(prefix="cppkernel.")
    try:
        sysinc = os.path.join(work, "sys")
        machinc = os.path.join(work, "machine")
        os.makedirs(sysinc)
        os.makedirs(machinc)
        h = os.path.join(srcdir, "..", "h")
        m = os.path.join(srcdir, "..", "machine")
        for name in os.listdir(h):
            shutil.copy(os.path.join(h, name), sysinc)
        for name in os.listdir(m):
            shutil.copy(os.path.join(m, name), machinc)
        bad = 0
        files = [n for n in sorted(os.listdir(srcdir)) if n.endswith(".c")]
        for name in files:
            src = os.path.join(sysinc, name)
            shutil.copy(os.path.join(srcdir, name), src)
            r = subprocess.run([CPP, "-P", "-I" + work, "-I" + sysinc,
                                src, os.path.join(work, name + ".i")],
                               capture_output=True, text=True)
            if r.returncode or r.stderr.strip():
                print("FAIL %s: %s" % (name, r.stderr.strip().splitlines()[:1]))
                bad += 1
        print("%d of %d kernel sources preprocessed" % (len(files) - bad,
                                                        len(files)))
        return bad
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--kernel":
        return 1 if kernel(sys.argv[2]) else 0
    work = tempfile.mkdtemp(prefix="cpptest.")
    keep = "-k" in sys.argv[1:]
    try:
        bad = compare(work) + elif_test(work)
        print("%d failures" % bad)
        return 1 if bad else 0
    finally:
        if not keep:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
