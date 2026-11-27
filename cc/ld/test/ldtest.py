#!/usr/bin/env python3
"""Differential test: the port's linker against GNU ld.

Builds each 286 test program's code, data and runtime the way the port
does -- cc/as then cc/ld -- and the way the harness did before those
existed: nasm, GNU ld with tools/run286/link.ld, and objcopy.  The two
images must be byte-identical, which checks the relocations, the
placement of each module's text and data, and the alignment and fill.

usage: ldtest.py [-v] [-k DIR]
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
AS = os.path.join(TOP, "cc", "as", "as")
LD = os.path.join(TOP, "cc", "ld", "ld")
RUN = os.path.join(TOP, "tools", "run286")
NASM = "nasm"
GLD = "x86_64-elf-ld"
OBJCOPY = "x86_64-elf-objcopy"
CC = "clang"

verbose = False


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        raise RuntimeError("%s failed:\n%s%s" % (cmd[0], r.stdout, r.stderr))
    return r


def sources(work):
    """each test's .s, with the runtime and libc-ish parts the tests use"""
    c0 = os.path.join(TOP, "cc", "c0", "c0")
    c1 = os.path.join(TOP, "cc", "c1", "c1")
    tests = os.path.join(TOP, "cc", "tests286")
    names = [n[:-2] for n in sorted(os.listdir(tests))
             if n.endswith(".c") and n not in ("pdpout.c", "lib.c")]
    out = []
    for name in names:
        base = os.path.join(work, name)
        run([CC, "-E", "-P", "-traditional-cpp", "-nostdinc", "-x", "c",
             os.path.join(tests, name + ".c"), "-o", base + ".i"])
        run([c0, base + ".i", base + ".1", base + ".2"])
        run([c1, base + ".1", base + ".2", base + ".s"])
        out.append((name, base + ".s"))
    return out


def ours(files, work):
    """Our image, and where its relocations landed.

    The common symbols are placed in the order they are met, and GNU ld
    places them in a hash order of its own, so the two images can differ
    in which address each common gets.  Where a relocation put a common's
    address is therefore masked on both sides: what is compared is the
    code, the data and the layout, not the hash."""
    objs = []
    for i, f in enumerate(files):
        o = os.path.join(work, "o%d.o" % i)
        run([AS, "-o", o, f])
        objs.append(o)
    prog = os.path.join(work, "prog")
    run([LD, "-f", "flat", "-o", prog, "-m", prog + ".map",
         "-R", prog + ".rel"] + objs)
    masked = {"text": set(), "data": set()}
    for line in open(prog + ".rel"):
        seg, off, name = line.split()
        seg = "text" if seg == "0" else "data"
        for k in range(2):
            masked[seg].add(int(off) + k)
    return ((open(prog + ".text", "rb").read(),
             open(prog + ".data", "rb").read()), masked)


def theirs(files, work):
    objs = []
    for i, f in enumerate(files):
        # link.ld puts rt.o's text first, so its object keeps that name
        name = "rt.o" if os.path.basename(f) == "rt.asm" else "n%d.o" % i
        o = os.path.join(work, name)
        run([NASM, "-f", "elf32", "-w+all", "-w-reloc-abs-word",
             "-w-reloc-rel-word", "-o", o, f])
        objs.append(name)
    elf = os.path.join(work, "prog.elf")
    run([GLD, "-m", "elf_i386", "--no-check-sections", "-T",
         os.path.join(RUN, "link.ld"), "-o", elf] + objs, cwd=work)
    text = os.path.join(work, "text.bin")
    data = os.path.join(work, "data.bin")
    run([OBJCOPY, "-O", "binary", "--only-section=.text", elf, text])
    run([OBJCOPY, "-O", "binary", "--only-section=.data", elf, data])
    return open(text, "rb").read(), open(data, "rb").read()


# The kernel's several code segments: what may cross one and what may not.
# Each case is the caller's code and whether a link with the callee in
# segment 1 should succeed.
SEGCASES = [
    ("call", "\tcall\t_f\n", False),
    ("address", "\tmov\tax,_f\n\tcall\tax\n", False),
    ("data", "\tsection\t.data\ntab:\tdw\t_f\n", True),
    ("far", "\tcall\tfar _f:0\n", True),     # R_SEG16 names a segment
]


def segments(work):
    """ld -T: a code reference into another code segment is refused."""
    bad = 0
    callee = os.path.join(work, "segb.s")
    with open(callee, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\tglobal\t_f\n_f:\tret\n")
    run([AS, "-o", os.path.join(work, "segb.o"), callee])
    recipe = os.path.join(work, "recipe")
    with open(recipe, "w") as f:
        f.write("segment 0 code\nsegment 1 code\nmodule segb.o 1\n")
    for name, body, ok in SEGCASES:
        src = os.path.join(work, "sega.s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                    "\textern\t_f\n\tglobal\t_start\n_start:\n" + body)
        run([AS, "-o", os.path.join(work, "sega.o"), src])
        r = subprocess.run([LD, "-T", recipe, "-f", "image", "-o",
                            os.path.join(work, "seg.img"), "sega.o", "segb.o"],
                           capture_output=True, text=True, cwd=work)
        if (r.returncode == 0) != ok:
            print("FAIL segments %s: ld %s it%s" % (
                name, "linked" if r.returncode == 0 else "refused",
                ": " + r.stderr.strip() if r.stderr else ""))
            bad += 1
        elif verbose:
            print("ok   segments %s" % name)
    return bad


def main():
    global verbose
    verbose = "-v" in sys.argv[1:]
    keep = None
    args = sys.argv[1:]
    if "-k" in args:
        keep = args[args.index("-k") + 1]
    work = keep or tempfile.mkdtemp(prefix="ldtest.")
    if keep:
        os.makedirs(keep, exist_ok=True)
    try:
        rt = os.path.join(RUN, "rt.asm")
        rtlib = [os.path.join(TOP, "cc", "lib286", f)
                 for f in ("long.s", "float.s")]
        lib = os.path.join(work, "lib.s")
        run([CC, "-E", "-P", "-traditional-cpp", "-nostdinc", "-x", "c",
             os.path.join(TOP, "cc", "tests286", "lib.c"), "-o",
             os.path.join(work, "lib.i")])
        run([os.path.join(TOP, "cc", "c0", "c0"),
             os.path.join(work, "lib.i"),
             os.path.join(work, "lib.1"), os.path.join(work, "lib.2")])
        run([os.path.join(TOP, "cc", "c1", "c1"),
             os.path.join(work, "lib.1"), os.path.join(work, "lib.2"), lib])
        bad = 0
        for name, src in sources(work):
            files = [rt] + rtlib + [lib, src]
            a, masked = ours(files, work)
            b = theirs(files, work)
            diff = []
            for k, seg in ((0, "text"), (1, "data")):
                if len(a[k]) != len(b[k]):
                    diff.append("%s size %d, gnu ld %d"
                                % (seg, len(a[k]), len(b[k])))
                    continue
                for i in range(len(a[k])):
                    if a[k][i] != b[k][i] and i not in masked[seg]:
                        diff.append("%s byte %d is 0x%02x, gnu ld 0x%02x"
                                    % (seg, i, a[k][i], b[k][i]))
                        break
            if diff:
                print("FAIL %s: %s" % (name, "; ".join(diff)))
                bad += 1
            elif verbose:
                print("ok   %s (%d bytes of text)" % (name, len(a[0])))
        bad += segments(work)
        print("%d failures" % bad)
        return 1 if bad else 0
    finally:
        if not keep:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
