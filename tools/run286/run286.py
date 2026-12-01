#!/usr/bin/env python3
"""Run 16-bit small-model code, such as the 286 c1's output, in QEMU.

usage: run286.py [-t SECONDS] [-k DIR] [--as AS --ld LD] FILE.s...
       run286.py [-t SECONDS] [-k DIR] [--as AS] --image FILE.exe

Each FILE.s is assembled with nasm into an ELF object, linked after
rt.asm with link.ld (GNU ld's elf_i386 emulation, which handles 16-bit
relocations), split into a code image and a data image, and put on a
floppy behind boot.asm.  QEMU boots it headless.  What the program
writes with out(c) is copied to stdout, and run286.py exits with the
status the program passed to exit(), or that main returned.

--as and --ld use cc/as and cc/ld instead, so the same test exercises
the port's own tools; boot.asm is then assembled by them too, which is
the check that they can build the loader's own code.

-k DIR keeps the intermediate files there.  A run that does not finish
in -t seconds (default 20) is killed and exits 124.

Needs nasm, x86_64-elf-ld and x86_64-elf-objcopy (Homebrew's
x86_64-elf-binutils), and qemu-system-i386.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
LD = "x86_64-elf-ld"
OBJCOPY = "x86_64-elf-objcopy"
FLOPPY = 1474560
SECTOR = 512
MAXDATA = 0xF000        # data + bss must leave room for the stack


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        sys.exit(f"run286: {cmd[0]} failed")
    return r


def sectors(data):
    return data + b"\0" * (-len(data) % SECTOR)


def build(files, work, asm=None, linker=None):
    if asm:
        return build_ours(files, work, asm, linker)
    objs = []
    run(["nasm", "-f", "elf32", "-o", os.path.join(work, "rt.o"),
         os.path.join(HERE, "rt.asm")])
    for i, f in enumerate(files):
        o = os.path.join(work, f"m{i}.o")
        # references between .text and .data are 16-bit relocations that
        # cross sections, which is what the two warnings turned off warn of
        run(["nasm", "-f", "elf32", "-w+all", "-w-reloc-abs-word",
             "-w-reloc-rel-word", "-o", o, f])
        objs.append(o)
    elf = os.path.join(work, "prog.elf")
    run([LD, "-m", "elf_i386", "--no-check-sections", "-T",
         os.path.join(HERE, "link.ld"), "-Map", os.path.join(work, "prog.map"),
         "-o", elf, "rt.o"] + [os.path.basename(o) for o in objs], cwd=work)
    text, data = os.path.join(work, "text.bin"), os.path.join(work, "data.bin")
    run([OBJCOPY, "-O", "binary", "--only-section=.text", elf, text])
    run([OBJCOPY, "-O", "binary", "--only-section=.data", elf, data])
    size = run(["x86_64-elf-size", "-A", elf]).stdout
    seg = {l.split()[0]: int(l.split()[1]) for l in size.splitlines()
           if l.startswith(".")}
    if seg.get(".text", 0) > 0x10000:
        sys.exit("run286: code over 64K")
    if seg.get(".data", 0) + seg.get(".bss", 0) > MAXDATA:
        sys.exit("run286: data and bss leave no room for the stack")

    run(["nasm", "-f", "bin", "-o", os.path.join(work, "boot.bin"),
         os.path.join(HERE, "boot.asm")])
    boot = bytearray(open(os.path.join(work, "boot.bin"), "rb").read())
    t = sectors(open(text, "rb").read())
    d = sectors(open(data, "rb").read())
    boot[0x1fa:0x1fc] = (len(t) // SECTOR).to_bytes(2, "little")
    boot[0x1fc:0x1fe] = (len(d) // SECTOR).to_bytes(2, "little")
    img = bytes(boot) + t + d
    img += b"\0" * (FLOPPY - len(img))
    path = os.path.join(work, "floppy.img")
    open(path, "wb").write(img)
    return path


def build_ours(files, work, asm, linker):
    """The same image, through the port's own assembler and linker."""
    def o(name):
        return os.path.join(work, name)
    run([asm, "-o", o("rt.o"), os.path.join(HERE, "rt.asm")])
    objs = ["rt.o"]
    for i, f in enumerate(files):
        run([asm, "-o", o(f"m{i}.o"), f])
        objs.append(f"m{i}.o")
    run([linker, "-f", "flat", "-o", o("prog"), "-m", o("prog.map")]
        + objs, cwd=work)
    text, data = o("prog.text"), o("prog.data")
    seg = {}
    for line in open(o("prog.map")):
        f = line.split()
        if f and f[0] == "segment":
            seg[f[2]] = int(f[4], 0)
    if seg.get("code", 0) > 0x10000:
        sys.exit("run286: code over 64K")
    if seg.get("data", 0) > MAXDATA:
        sys.exit("run286: data and bss leave no room for the stack")

    run([asm, "-f", "bin", "-o", o("boot.bin"),
         os.path.join(HERE, "boot.asm")])
    boot = bytearray(open(o("boot.bin"), "rb").read())
    t = sectors(open(text, "rb").read())
    d = sectors(open(data, "rb").read())
    boot[0x1fa:0x1fc] = (len(t) // SECTOR).to_bytes(2, "little")
    boot[0x1fc:0x1fe] = (len(d) // SECTOR).to_bytes(2, "little")
    img = bytes(boot) + t + d
    img += b"\0" * (FLOPPY - len(img))
    path = o("floppy.img")
    open(path, "wb").write(img)
    return path


def assemble_bin(asm, source, output):
    if asm:
        run([asm, "-f", "bin", "-o", output, source])
    else:
        run(["nasm", "-f", "bin", "-o", output, source])


def build_image(image, work, asm=None, serial=False, cpu8086=False):
    """A boot floppy for a B286EXE image; serial says the kernel's console
    is the first serial port, rather than the screen and keyboard."""
    boot_bin = os.path.join(work, "imageboot.bin")
    loader_bin = os.path.join(work, "imageload.bin")
    if cpu8086:
        mach = os.path.normpath(os.path.join(HERE, "..", "..", "sys", "ia16"))
        bootsrc = os.path.join(mach, "imageboot8086.asm")
        loadersrc = os.path.join(mach, "imageload8086.asm")
    else:
        bootsrc = os.path.join(HERE, "imageboot.asm")
        loadersrc = os.path.join(HERE, "imageload.asm")
    assemble_bin(asm, bootsrc, boot_bin)
    assemble_bin(asm, loadersrc, loader_bin)
    boot = bytearray(open(boot_bin, "rb").read())
    loader = sectors(open(loader_bin, "rb").read())
    payload = sectors(open(image, "rb").read())
    if len(loader) > 0xffff * SECTOR or len(payload) > 0xffff * SECTOR:
        sys.exit("run286: image loader input is too large")
    boot[0x1fa:0x1fc] = (len(loader) // SECTOR).to_bytes(2, "little")
    boot[0x1fc:0x1fe] = (len(payload) // SECTOR).to_bytes(2, "little")
    boot[0x1f9] = 1 if serial else 0
    disk = bytes(boot) + loader + payload
    if len(disk) > FLOPPY:
        sys.exit("run286: boot image does not fit on a floppy")
    path = os.path.join(work, "image.img")
    open(path, "wb").write(disk + b"\0" * (FLOPPY - len(disk)))
    return path


def main():
    ap = argparse.ArgumentParser(add_help=True)
    ap.add_argument("-t", type=float, default=20)
    ap.add_argument("-k")
    ap.add_argument("--as", dest="asm")
    ap.add_argument("--ld")
    ap.add_argument("--image", action="store_true")
    ap.add_argument("--hda")
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    if a.image and len(a.files) != 1:
        ap.error("--image takes one B286EXE file")
    if not a.image and not a.files:
        ap.error("at least one assembly file is required")
    if a.image and a.ld:
        ap.error("--image uses --as only to build its loader")
    if not a.image and (a.asm is None) != (a.ld is None):
        ap.error("--as and --ld go together")
    files = [os.path.abspath(f) for f in a.files]
    work = a.k or tempfile.mkdtemp(prefix="run286.")
    os.makedirs(work, exist_ok=True)
    try:
        img = build_image(files[0], work, a.asm) if a.image else \
            build(files, work, a.asm, a.ld)
        out = os.path.join(work, "out.txt")
        if os.path.exists(out):
            os.unlink(out)
        try:
            qemu = \
                ["qemu-system-i386", "-nodefaults", "-display", "none",
                 "-machine", "pc", "-m", "16",
                 "-fda", img, "-boot", "a", "-no-reboot",
                 "-device", "isa-debug-exit,iobase=0xf4,iosize=0x01",
                 "-debugcon", f"file:{out}"]
            if a.hda:
                qemu += ["-drive",
                         f"file={os.path.abspath(a.hda)},format=raw,if=ide"]
            r = subprocess.run(qemu,
                capture_output=True, timeout=a.t)
            status = r.returncode
        except subprocess.TimeoutExpired:
            status = None
        if os.path.exists(out):
            sys.stdout.buffer.write(open(out, "rb").read())
            sys.stdout.flush()
        if status is None:
            sys.stderr.write("run286: timed out\n")
            return 124
        if status % 2 == 0:            # QEMU itself, not isa-debug-exit
            sys.stderr.write(f"run286: qemu exited {status}\n")
            return 125
        return status >> 1
    finally:
        if not a.k:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
