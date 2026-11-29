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
    paths = [os.path.join(tests, n) for n in sorted(os.listdir(tests))
             if n.endswith(".c") and n not in ("pdpout.c", "lib.c")]
    # and the operator tests genops.py makes
    gen = os.path.join(work, "gen")
    os.makedirs(gen, exist_ok=True)
    run([sys.executable, "-I", os.path.join(tests, "genops.py"), "-o", gen])
    paths += [os.path.join(gen, n) for n in sorted(os.listdir(gen))
              if n.endswith(".c")]
    out = []
    for path in paths:
        name = os.path.basename(path)[:-2]
        base = os.path.join(work, name)
        run([CC, "-E", "-P", "-traditional-cpp", "-nostdinc", "-x", "c",
             path, "-o", base + ".i"])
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
    ("call", "\tcall\t_f\n", True),
    ("address", "\tmov\tax,_f\n\tcall\tax\n", True),
    ("data", "\tsection\t.data\ntab:\tdw\t_f\n", True),
    ("far", "\tcall\tfar _f:0\n", True),
    ("segment", "\tmov\tax,seg _f\n", True),
    ("label", "\tmov\tax,lab\n", False),
]

# What segment 1's module may not do: a function pointer is a segment-0
# offset, so a call through one there would land in the wrong code, and a
# static function's address has no thunk to stand for it.
SEG1CASES = [
    ("indirect call in segment 1", "\tcall\tax\n", False),
    ("static address in segment 1", "_h:\tret\n\tmov\tax,_h\n", False),
    ("own label in segment 1", "\tjmp\tword [tab+bx]\ntab:\tdw\tlab\n",
     True),
]


def segments(work):
    """ld -T: a code reference into another code segment is refused."""
    bad = 0
    callee = os.path.join(work, "segb.s")
    with open(callee, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\tglobal\t_f,lab\n_f:\tret\nlab:\tret\n")
    run([AS, "-o", os.path.join(work, "segb.o"), callee])
    recipe = os.path.join(work, "recipe")
    with open(recipe, "w") as f:
        f.write("segment 0 code\nsegment 1 code\nmodule segb.o 1\n")
    for name, body, ok in SEGCASES:
        src = os.path.join(work, "sega.s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                    "\textern\t_f,lab\n\tglobal\t_start\n_start:\n" + body)
        run([AS, "-o", os.path.join(work, "sega.o"), src])
        r = subprocess.run([LD, "-T", recipe, "-f", "image", "-o",
                            os.path.join(work, "seg.img"), "-S", "0x18",
                            "sega.o", "segb.o"],
                           capture_output=True, text=True, cwd=work)
        if (r.returncode == 0) != ok:
            print("FAIL segments %s: ld %s it%s" % (
                name, "linked" if r.returncode == 0 else "refused",
                ": " + r.stderr.strip() if r.stderr else ""))
            bad += 1
        elif verbose:
            print("ok   segments %s" % name)
        if name in ("far", "segment") and r.returncode == 0:
            image = open(os.path.join(work, "seg.img"), "rb").read()
            off = int.from_bytes(image[16 + 12:16 + 16], "little")
            code = image[off:off + int.from_bytes(
                image[16 + 8:16 + 12], "little")]
            field = code[3:5] if name == "far" else code[1:3]
            if field != b"\x20\x00":
                print("FAIL segments %s: selector %s, expected 0x0020"
                      % (name, field.hex()))
                bad += 1
        if name == "call" and r.returncode == 0:
            map_path = os.path.join(work, "seg.map")
            r2 = subprocess.run([LD, "-T", recipe, "-f", "image", "-o",
                                 os.path.join(work, "seg.img"), "-S", "0x18",
                                 "-m", map_path, "sega.o", "segb.o"],
                                capture_output=True, text=True, cwd=work)
            report = open(map_path).read() if r2.returncode == 0 else ""
            for text in ("far _f (6 bytes)", "thunk _f from 0 (11 bytes)",
                         "segment 0 stubs 0x000b bytes",
                         "segment 1 stubs 0x0074 bytes"):
                if text not in report:
                    print("FAIL segments call: map lacks %r" % text)
                    bad += 1
    start = os.path.join(work, "sega.s")
    with open(start, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\textern\t_f\n\tglobal\t_start\n_start:\tcall\t_f\n")
    run([AS, "-o", os.path.join(work, "sega.o"), start])
    for name, body, ok in SEG1CASES:
        src = os.path.join(work, "segb.s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                    "\tglobal\t_f\n_f:\tret\nlab:\n" + body)
        run([AS, "-o", os.path.join(work, "segb.o"), src])
        r = subprocess.run([LD, "-T", recipe, "-f", "image", "-o",
                            os.path.join(work, "seg.img"), "-S", "0x18",
                            "sega.o", "segb.o"],
                           capture_output=True, text=True, cwd=work)
        if (r.returncode == 0) != ok:
            print("FAIL segments %s: ld %s it%s" % (
                name, "linked" if r.returncode == 0 else "refused",
                ": " + r.stderr.strip() if r.stderr else ""))
            bad += 1
        elif verbose:
            print("ok   segments %s" % name)
    return bad


def bridge_boot(work):
    """A generated bridge preserves the near ABI, and every register but
    the flags for a callee that does (the runtime helpers), directly and
    through a pointer; the loader boots it twice."""
    caller = os.path.join(work, "bridgea.s")
    callee = os.path.join(work, "bridgeb.s")
    with open(caller, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\tglobal\t_start,_g\n\textern\t_f\n"
                "\textern\t_xcall_depth\n_start:\n"
                "\tmov\tsi,0x1234\n\tmov\tdi,0x2345\n"
                "\tmov\tbp,0x3456\n\tmov\tbx,0x4567\n\tmov\tcx,0x5678\n"
                "\tpush\t7\n\tcall\t_f\n\tadd\tsp,2\n"
                "\tcmp\tax,72\n\tjne\t.failax\n"
                "\tcmp\tbx,0x4567\n\tjne\t.failbx\n"
                "\tcmp\tcx,0x5678\n\tjne\t.failcx\n"
                "\tmov\tax,_f\n\tpush\t8\n\tcall\tax\n\tadd\tsp,2\n"
                "\tcmp\tax,73\n\tjne\t.failptr\n"
                "\tcmp\tsi,0x1234\n\tjne\t.failsi\n"
                "\tcmp\tdi,0x2345\n\tjne\t.faildi\n"
                "\tcmp\tbp,0x3456\n\tjne\t.failbp\n"
                "\tcmp\tword [_xcall_depth],0\n\tjne\t.faildepth\n"
                "\tout\t0xe9,al\n\tmov\tal,0x7f\n\tout\t0xf4,al\n"
                ".success_halt:\tcli\n\thlt\n\tjmp\t.success_halt\n"
                ".failax:\tmov\tal,'A'\n\tjmp\t.exit_fail\n"
                ".failbx:\tmov\tal,'b'\n\tjmp\t.exit_fail\n"
                ".failcx:\tmov\tal,'C'\n\tjmp\t.exit_fail\n"
                ".failptr:\tmov\tal,'P'\n\tjmp\t.exit_fail\n"
                ".failsi:\tmov\tal,'S'\n\tjmp\t.exit_fail\n"
                ".faildi:\tmov\tal,'D'\n\tjmp\t.exit_fail\n"
                ".failbp:\tmov\tal,'B'\n"
                "\tjmp\t.exit_fail\n"
                ".faildepth:\tmov\tal,'X'\n"
                ".exit_fail:\tout\t0xe9,al\n"
                "\tmov\tal,0x7e\n\tout\t0xf4,al\n"
                ".fail_halt:\tcli\n\thlt\n\tjmp\t.fail_halt\n"
                "_g:\tmov\tax,65\n\tret\n"
                "\tsection\t.data\n\tglobal\t_xcall_depth,_xcall_frames\n"
                "_xcall_depth:\tdw\t0\n"
                "_xcall_frames:\ttimes\t320 db 0\n")
    with open(callee, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\tglobal\t_f\n\textern\t_g\n_f:\n"
                "\tpush\tbp\n\tmov\tbp,sp\n"
                "\tpush\tsi\n\tpush\tdi\n\tcall\t_g\n"
                "\tadd\tax,[bp+4]\n\tpop\tdi\n\tpop\tsi\n\tpop\tbp\n"
                "\tret\n")
    run([AS, "-o", os.path.join(work, "bridgea.o"), caller])
    run([AS, "-o", os.path.join(work, "bridgeb.o"), callee])
    recipe = os.path.join(work, "bridge.recipe")
    with open(recipe, "w") as f:
        f.write("segment 0 code\nsegment 1 code\nmodule bridgeb.o 1\n")
    image = os.path.join(work, "bridge.exe")
    run([LD, "-T", recipe, "-f", "image", "-S", "0x18", "-l", "0x10000",
         "-o", image, os.path.join(work, "bridgea.o"),
         os.path.join(work, "bridgeb.o")], cwd=work)
    runner = os.path.join(RUN, "run286.py")
    bad = 0
    for asm in (None, AS):
        cmd = [sys.executable, "-I", runner, "-t", "10"]
        if asm:
            cmd += ["--as", asm]
        cmd += ["--image", image]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 127 or r.stdout != "I":
            print("FAIL bridge boot%s: status %d, output %r, error %r"
                  % (" with as" if asm else "", r.returncode,
                     r.stdout, r.stderr))
            bad += 1
    return bad


def icall_boot(work):
    """Code in segment 1, assembled with -m, calls through a pointer in a
    table to a function in segment 2, by way of ___icall in segment 0: the
    arguments, the result and the callee-saved registers come through, with
    the pointer in a register or in memory, and the shadow stack empties."""
    parts = {
        "icalla": "\tsection\t.text\n\tglobal\t_start,___icall\n"
                  "\textern\t_f,_xcall_depth\n"
                  "_start:\n\tmov\tsi,0x1234\n\tpush\t7\n\tcall\t_f\n"
                  "\tadd\tsp,2\n\tcmp\tax,29\n\tjne\t.fail\n"
                  "\tcmp\tsi,0x1234\n\tjne\t.fail\n"
                  "\tcmp\tword [_xcall_depth],0\n\tjne\t.fail\n"
                  "\tmov\tal,'I'\n\tout\t0xe9,al\n\tmov\tal,0x7f\n"
                  "\tout\t0xf4,al\n"
                  ".done:\tcli\n\thlt\n\tjmp\t.done\n"
                  ".fail:\tmov\tal,'F'\n\tout\t0xe9,al\n\tmov\tal,0x7e\n"
                  "\tout\t0xf4,al\n\tjmp\t.fail\n"
                  "___icall:\tjmp\tbx\n"
                  "\tsection\t.data\n\tglobal\t_xcall_depth,_xcall_frames\n"
                  "_xcall_depth:\tdw\t0\n_xcall_frames:\ttimes\t320 db 0\n",
        # f(n) is h(n) twice, through ax and through the table, plus 1
        "icallb": "\tsection\t.text\n\tglobal\t_f\n\textern\t_h\n"
                  "_f:\n\tpush\tbp\n\tmov\tbp,sp\n\tpush\tdi\n"
                  "\tpush\tword [bp+4]\n\tmov\tax,_h\n\tcall\tax\n"
                  "\tmov\tdi,ax\n\tmov\tbx,tab\n\tcall\t[bx+2]\n"
                  "\tadd\tsp,2\n\tadd\tax,di\n\tinc\tax\n"
                  "\tpop\tdi\n\tpop\tbp\n\tret\n"
                  "\tsection\t.data\ntab:\tdw\t0,_h\n",
        "icallc": "\tsection\t.text\n\tglobal\t_h\n"
                  "_h:\n\tpush\tbp\n\tmov\tbp,sp\n\tmov\tax,[bp+4]\n"
                  "\tadd\tax,ax\n\tpop\tbp\n\tret\n",
    }
    objects = []
    for name in sorted(parts):
        src = os.path.join(work, name + ".s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n" + parts[name])
        obj = os.path.join(work, name + ".o")
        run([AS] + (["-m"] if name == "icallb" else []) + ["-o", obj, src])
        objects.append(obj)
    recipe = os.path.join(work, "icall.recipe")
    with open(recipe, "w") as f:
        f.write("segment 0 code\nsegment 1 code\nsegment 2 code\n"
                "module icallb.o 1\nmodule icallc.o 2\n")
    image = os.path.join(work, "icall.exe")
    run([LD, "-T", recipe, "-f", "image", "-S", "0x18", "-l", "0x10000",
         "-o", image] + objects, cwd=work)
    r = subprocess.run([sys.executable, "-I", os.path.join(RUN, "run286.py"),
                        "-t", "10", "--image", image],
                       capture_output=True, text=True)
    if r.returncode != 127 or r.stdout != "I":
        print("FAIL icall boot: status %d, output %r, error %r"
              % (r.returncode, r.stdout, r.stderr))
        return 1
    return 0


def deep_boot(work):
    """Recursion that crosses on every call, through the shadow stack ld
    makes for a program: 256 levels, and int 3 past them."""
    # f(n) = g(n-1) + 1 and g(n) = f(n-1) + 1, in different segments
    side = ("\tsection\t.text\n\tglobal\t_%(me)s\n\textern\t_%(it)s\n"
            "_%(me)s:\tpush\tbp\n\tmov\tbp,sp\n\txor\tax,ax\n"
            "\tcmp\tword [bp+4],0\n\tje\t.done\n"
            "\tmov\tax,[bp+4]\n\tdec\tax\n\tpush\tax\n"
            "\tcall\t_%(it)s\n\tadd\tsp,2\n\tinc\tax\n"
            ".done:\tpop\tbp\n\tret\n")
    bad = 0
    # a recursion of n makes n+1 calls, every second one crossing twice
    for n, status in ((200, 127), (600, 126)):
        main = os.path.join(work, "deepa.s")
        with open(main, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                    "\tglobal\t_start\n\textern\t_g,_xcall_depth\n"
                    "_start:\tpush\t%d\n\tcall\t_f\n\tadd\tsp,2\n"
                    "\tcmp\tax,%d\n\tjne\t.bad\n"
                    "\tcmp\tword [_xcall_depth],0\n\tjne\t.bad\n"
                    "\tmov\tal,'R'\n\tout\t0xe9,al\n"
                    "\tmov\tal,0x7f\n\tout\t0xf4,al\n"
                    ".halt:\tcli\n\thlt\n\tjmp\t.halt\n"
                    ".bad:\tmov\tal,0x7e\n\tout\t0xf4,al\n"
                    "\tjmp\t.halt\n" % (n, n) +
                    side.split("\n", 1)[1] % {"me": "f", "it": "g"})
        other = os.path.join(work, "deepb.s")
        with open(other, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n" +
                    side % {"me": "g", "it": "f"})
        objects = [os.path.join(work, x + ".o") for x in ("deepa", "deepb")]
        run([AS, "-o", objects[0], main])
        run([AS, "-o", objects[1], other])
        recipe = os.path.join(work, "deep.recipe")
        with open(recipe, "w") as f:
            f.write("segment 0 code\nsegment 1 code\nmodule deepb.o 1\n")
        image = os.path.join(work, "deep.exe")
        run([LD, "-T", recipe, "-f", "image", "-S", "0x18", "-l", "0x10000",
             "-o", image] + objects, cwd=work)
        r = subprocess.run([sys.executable, "-I",
                            os.path.join(RUN, "run286.py"), "-t", "10",
                            "--image", image], capture_output=True, text=True)
        ok = r.returncode == 127 and r.stdout == "R" if status == 127 \
            else r.returncode != 127
        if not ok:
            print("FAIL deep boot %d: status %d, output %r, error %r"
                  % (n, r.returncode, r.stdout, r.stderr))
            bad += 1
        elif verbose:
            print("ok   deep boot %d: status %d" % (n, r.returncode))
    return bad


def aout_segments(work):
    """-f aout with two code segments: 0431, struct ovlhdr, the texts in
    order and the program's own selectors in the stubs."""
    for n, body in (("a", "\textern\t_f\n\tglobal\t_start\n"
                          "_start:\tcall\t_f\n\tmov\tax,seg _f\n\tret\n"),
                    ("b", "\tglobal\t_f\n_f:\tret\n"
                          "\tsection\t.data\n\tdw\t0x1234\n")):
        src = os.path.join(work, "ao%s.s" % n)
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n" + body)
        run([AS, "-o", src[:-1] + "o", src])
    recipe = os.path.join(work, "ao.recipe")
    with open(recipe, "w") as f:
        f.write("segment 0 code\nsegment 1 code\nmodule aob.o 1\n")
    out = os.path.join(work, "ao")
    bad = 0
    for args, magic in ((["-T", recipe], 0o431), ([], 0o411)):
        run([LD, "-f", "aout", "-o", out] + args +
            [os.path.join(work, "ao%s.o" % n) for n in "ab"])
        d = open(out, "rb").read()
        w = [int.from_bytes(d[i:i + 2], "little") for i in range(0, 48, 2)]
        head = 48 if magic == 0o431 else 16
        text = [w[1]] + (w[9:12] if magic == 0o431 else [])
        ok = w[0] == magic and head + sum(text) + w[2] == len(d)
        if magic == 0o431:
            ok = ok and w[8] == w[9] > 0 and w[10] == 0
            seg0 = d[48:48 + w[1]]
            # the thunk pushes segment 0's selector; seg _f is segment 1's
            ok = ok and b"\x68\x0b\x00\x68" in seg0 and \
                b"\xb8\x7b\x00" in seg0 and \
                (0x7b).to_bytes(2, "little") in d[48 + w[1] + w[9]:]
        if not ok:
            print("FAIL aout segments (%o): header %s, %d bytes"
                  % (magic, w[:12], len(d)))
            bad += 1
    return bad


def common_definition(work):
    """A common symbol in one object may be satisfied by a real definition."""
    common = os.path.join(work, "common.s")
    definition = os.path.join(work, "definition.s")
    with open(common, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n"
                "\tsection\t.text\n\textern\t_x\n\tglobal\t_start\n"
                "_start:\tmov\tax,[_x]\n\tret\n"
                "\tsection\t.bss\n\tcommon\t_x 2:2\n")
    with open(definition, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.data\n"
                "\tglobal\t_x\n_x:\tdw\t42\n")
    objects = [os.path.join(work, n + ".o")
               for n in ("common", "definition")]
    run([AS, "-o", objects[0], common])
    run([AS, "-o", objects[1], definition])
    r = subprocess.run([LD, "-f", "flat", "-o",
                        os.path.join(work, "common-def")] + objects,
                       capture_output=True, text=True)
    if r.returncode:
        print("FAIL common definition: %s" % r.stderr.strip())
        return 1
    return 0


def common_over_code(work):
    """A common may not be satisfied by code, whichever comes first."""
    common = os.path.join(work, "cover.s")
    code = os.path.join(work, "ccode.s")
    with open(common, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n"
                "\tsection\t.text\n\textern\t_x\n\tglobal\t_start\n"
                "_start:\tmov\tax,[_x]\n\tret\n"
                "\tsection\t.bss\n\tcommon\t_x 2:2\n")
    with open(code, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                "\tglobal\t_x\n_x:\tret\n")
    objects = [os.path.join(work, n + ".o") for n in ("cover", "ccode")]
    run([AS, "-o", objects[0], common])
    run([AS, "-o", objects[1], code])
    bad = 0
    for order in (objects, objects[::-1]):
        r = subprocess.run([LD, "-f", "flat", "-o",
                            os.path.join(work, "common-code")] + order,
                           capture_output=True, text=True)
        if r.returncode == 0 or "_x is a common" not in r.stderr:
            print("FAIL common over code: status %d, %r"
                  % (r.returncode, r.stderr))
            bad += 1
    return bad


def too_big(work):
    """A segment over 64K has no 16-bit offsets: ld must refuse it, not
    write sizes that have wrapped. Code, and initialized data with bss."""
    bad = 0
    cases = {
        "code": "\tsection\t.text\n\tglobal\t_start\n_start:\tret\n"
                "\ttimes\t40000 nop\n",
        "data": "\tsection\t.text\n\tglobal\t_start\n_start:\tret\n"
                "\tsection\t.data\n\ttimes\t30000 db 0\n"
                "\tsection\t.bss\n\tresb\t30000\n",
    }
    for name, body in cases.items():
        objects = []
        for n in ("first", "second"):
            src = os.path.join(work, "big_%s_%s.s" % (name, n))
            with open(src, "w") as f:
                f.write("\tcpu\t286\n\tbits\t16\n" +
                        (body if n == "first"
                         else body.replace("\tglobal\t_start\n_start:", "")))
            objects.append(src[:-1] + "o")
            run([AS, "-o", objects[-1], src])
        for inputs, ok in ((objects[:1], True), (objects, False)):
            r = subprocess.run([LD, "-f", "aout", "-o",
                                os.path.join(work, "big")] + inputs,
                               capture_output=True, text=True)
            if (r.returncode == 0) != ok or \
                    (not ok and "more than" not in r.stderr):
                print("FAIL too big (%s, %d objects): status %d, %r"
                      % (name, len(inputs), r.returncode, r.stderr))
                bad += 1
    return bad


def archives(work):
    """Archive members are linked when, and only when, something wants them:
    a member another pulled-in member needs (a chain), one that defines a
    common (as upstream's ld did), whatever order the files come in, and
    not one nothing refers to. ld's map says which were linked."""
    srcs = {
        "main": "\textern\t_a\n\tglobal\t_start\n"
                "_start:\tcall\t_a\n\tret\n",
        "a": "\textern\t_b, _cv\n\tglobal\t_a\n"
             "_a:\tcall\t_b\n\tmov\tax,[_cv]\n\tret\n",
        "b": "\tglobal\t_b\n_b:\tret\n",
        "c": "\tglobal\t_c\n_c:\tret\n",
        "d": "\tglobal\t_d\n_d:\tret\n"
             "\tsection\t.bss\n\tcommon\t_cv 2:2\n",
    }
    objs = {}
    for n, body in srcs.items():
        src = os.path.join(work, "ar_%s.s" % n)
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n" + body)
        objs[n] = os.path.join(work, "ar_%s.o" % n)
        run([AS, "-o", objs[n], src])
    lib = os.path.join(work, "lib.a")
    if os.path.exists(lib):
        os.unlink(lib)
    run(["ar", "rcS", lib, objs["d"], objs["c"], objs["b"], objs["a"]])
    bad = 0
    for order in ([lib, objs["main"]], [objs["main"], lib]):
        out = os.path.join(work, "ar_prog")
        mapf = os.path.join(work, "ar_prog.map")
        r = subprocess.run([LD, "-f", "flat", "-o", out, "-m", mapf] + order,
                           capture_output=True, text=True)
        if r.returncode:
            print("FAIL archives: %s" % r.stderr.strip())
            bad += 1
            continue
        syms = set(l.split()[-1] for l in open(mapf) if ":" in l.split()[0])
        want = {"_a", "_b", "_d"}
        if not want <= syms or "_c" in syms:
            print("FAIL archives (%s first): linked %s"
                  % ("archive" if order[0] == lib else "object",
                     sorted(syms & {"_a", "_b", "_c", "_d"})))
            bad += 1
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
        bad += bridge_boot(work)
        bad += icall_boot(work)
        bad += deep_boot(work)
        bad += aout_segments(work)
        bad += common_definition(work)
        bad += common_over_code(work)
        bad += archives(work)
        bad += too_big(work)
        print("%d failures" % bad)
        return 1 if bad else 0
    finally:
        if not keep:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
