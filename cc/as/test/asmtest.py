#!/usr/bin/env python3
"""Differential test: the port's assembler against nasm.

For every source the port assembles -- the runtime in cc/lib286, the
loader in tools/run286, and what c0 and c1 emit for the 286 tests -- this
assembles the same text with both assemblers and compares the bytes of
each section.  A relocation's field is masked on both sides, because nasm
keeps the addend in the field and this assembler keeps it in the
relocation (docs/OBJECT.md section 2): the encodings and the layout are
what is being compared, not that convention.

It also assembles a list of single instructions with both, so that the
encodings no test program happens to use are still compared.

usage: asmtest.py [-v] [FILE.s...]
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
AS = os.path.join(HERE, "..", "as")
TOP = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
NASM = "nasm"
OBJCOPY = "x86_64-elf-objcopy"
CC = "clang"

verbose = False


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        raise RuntimeError("%s failed:\n%s%s" % (cmd[0], r.stdout, r.stderr))
    return r


def ours_sections(src, work):
    """{name: bytes}, the relocations, and the section sizes."""
    dump = os.path.join(work, "dump")
    os.makedirs(dump, exist_ok=True)
    obj = os.path.join(work, "x.o")
    env = dict(os.environ)
    env["AS_SECTIONS"] = dump
    run([AS, "-o", obj, src], env=env)
    out = {}
    for name in os.listdir(dump):
        out[name] = open(os.path.join(dump, name), "rb").read()
        os.unlink(os.path.join(dump, name))
    b = open(obj, "rb").read()
    nsec, nsym, nrel, nstr = struct.unpack_from("<HHHH", b, 8)
    symoff, reloff, stroff, secoff = struct.unpack_from("<IIII", b, 16)
    st = b[stroff:stroff + nstr]
    names = []
    secsize = {}
    for i in range(nsec):
        no, fl, sz, off, al, _ = struct.unpack_from("<HHIIHH", b, 32 + 16 * i)
        e = st.find(b"\0", no)
        names.append(st[no:e].decode())
        secsize[names[-1]] = sz
    relocs = []
    for i in range(nrel):
        off, sym, add, typ, sec, _ = struct.unpack_from("<HHiBBH",
                                                       b, reloff + 12 * i)
        relocs.append((names[sec - 1], off,
                       1 if typ in (2, 5) else 2, typ))
    return out, relocs, secsize


def nasm_sections(src, work):
    obj = os.path.join(work, "n.o")
    run([NASM, "-f", "elf32", "-w+all", "-w-reloc-abs-word",
         "-w-reloc-rel-word", "-o", obj, src])
    out = {}
    for name in (".text", ".data"):
        bin_ = os.path.join(work, "n" + name)
        try:
            run([OBJCOPY, "-O", "binary", "--only-section=" + name, obj, bin_])
        except RuntimeError:
            continue
        out[name[1:]] = open(bin_, "rb").read()
    secsize = {}
    size = run(["x86_64-elf-size", "-A", obj]).stdout
    for line in size.splitlines():
        f = line.split()
        if len(f) >= 2 and f[0].startswith("."):
            secsize[f[0][1:]] = int(f[1])
    return out, secsize


def compare(src, work):
    ours, relocs, osecsize = ours_sections(src, work)
    theirs, nsecsize = nasm_sections(src, work)
    masked = set()
    for sec, off, size, typ in relocs:
        for k in range(size):
            masked.add((sec[1:] if sec.startswith(".") else sec, off + k))
    bad = []
    for name in sorted(set(list(ours) + list(theirs) +
                           list(osecsize) + list(nsecsize))):
        a = ours.get(name, b"")
        b = theirs.get(name, b"")
        if len(a) != len(b):
            bad.append("%s: size %d, nasm %d" % (name, len(a), len(b)))
            continue
        for i in range(len(a)):
            if a[i] != b[i] and (name, i) not in masked:
                bad.append("%s: byte %d is 0x%02x, nasm 0x%02x"
                           % (name, i, a[i], b[i]))
                break
    return bad


SNIPPETS = r"""
call [es:si]
mov ax,[es:bx+4]
mov [cs:bx],ax
add word [ss:bp],1
mov al,[ds:di]
push word [es:bx+si-2]
inc byte [es:100]
jmp [es:bx]
add ax,1
add word [bx],1
add ax,200
add word [bx],200
add ax,bx
add al,bl
adc dx,0
sbb si,-3
and byte [di],0x7f
or word [bp+2],0x1234
or al,2
and al,0xfe
sub sp,4
xor ax,ax
cmp ax,1
cmp byte [bx],0
cmp word [bp+6],-1
test ax,bx
test byte [si],1
test word [di],0x800
test dx,word [bp-12]
test word [bx+4],cx
test al,byte [si]
inc ax
inc byte [bx]
dec word [di]
neg ax
not word [si]
mul bx
imul word [bp+4]
imul ax,ax,3
imul dx,word [bp+6],300
div cx
idiv word [bx+2]
shl ax,1
shr word [di],1
sar dx,1
rcl byte [bx],1
rcr word [bp],1
rol ax,3
ror word [si],cl
mov ax,1
mov al,0x41
mov bx,0x1234
mov [di],ax
mov [di],al
mov ax,[di]
mov al,[di]
mov word [di],1
mov byte [si],7
mov bp,sp
mov ax,bx
mov ds,ax
mov es,bx
push ax
push ds
push 1
push 200
pop bx
pop es
lea bx,[bp+4]
lea si,[bx+si+8]
lds si,[bx]
les di,[bp+2]
call _f
call ax
call word [bx]
jmp _f
jmp ax
jmp word [di]
loop _f
jcxz _f
je _f
jne _f
jl _f
jle _f
ja _f
jae _f
js _f
jns _f
ret
ret 4
retf
cbw
cwd
xchg ax,bx
xchg bx,ax
xchg bx,cx
xchg al,bl
xchg dx,word [bx]
int 0x13
in al,0x60
in ax,dx
out 0xe9,al
out dx,ax
cli
sti
cld
hlt
nop
pushf
popf
pusha
popa
enter 4,0
leave
xlat
stosb
lodsw
movsb
movsw
scasw
cmpsb
rep stosw
rep movsb
repne scasb
lock or word [bx],1
lgdt [bx]
lidt [si]
sgdt [di]
sidt [bp]
lldt ax
ltr bx
lmsw ax
smsw bx
lar ax,bx
lsl dx,word [si]
verr cx
verw dx
bound ax,[bx]
arpl word [di],ax
"""

SEGMENT_SNIPPETS = [
    ("dw seg _f", b"\0\0", 0),
    ("mov ax,seg _f", b"\xb8\0\0", 1),
    ("push word seg _f", b"\x68\0\0", 1),
]

NEWER_CPU_SNIPPETS = (
    "mov eax,ebx",
    "movsx ax,al",
    "movzx ax,al",
    "setz al",
    "pushad",
    "popad",
    "mov dword [bx],1",
    "push dword 1",
    "o16 push 1",
)


def snippets(work):
    """Every snippet, assembled both ways with the symbols defined."""
    bad = []
    for line in [l.strip() for l in SNIPPETS.strip().splitlines()]:
        if not line or line.startswith(";"):
            continue
        src = os.path.join(work, "s.s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\torg\t0\n")
            f.write("\t%s\n_f:\thlt\n" % line)
        a = os.path.join(work, "s.mine")
        b = os.path.join(work, "s.nasm")
        try:
            run([AS, "-f", "bin", "-o", a, src])
        except RuntimeError:
            bad.append("%s: our assembler failed" % line)
            continue
        try:
            run([NASM, "-f", "bin", "-o", b, src])
        except RuntimeError:
            bad.append("%s: nasm failed" % line)
            continue
        x = open(a, "rb").read()
        y = open(b, "rb").read()
        if x != y:
            bad.append("%s: %s, nasm %s" % (line, x.hex(), y.hex()))
        elif verbose:
            print("ok   %-28s %s" % (line, x.hex()))
    return bad


def newer_cpu_rejections(work):
    """The assembler must not reinterpret 386 syntax as 286 output."""
    bad = []
    for line in NEWER_CPU_SNIPPETS:
        src = os.path.join(work, "newcpu.s")
        out = os.path.join(work, "newcpu.bin")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\t%s\n" % line)
        r = subprocess.run([AS, "-f", "bin", "-o", out, src],
                           capture_output=True, text=True)
        if r.returncode == 0:
            bad.append("%s: accepted a newer-CPU instruction" % line)
    return bad


def cpu8086_mode(work):
    """-8 lowers 186 conveniences and rejects later CPU instructions."""
    src = os.path.join(work, "cpu8086.s")
    out = os.path.join(work, "cpu8086.bin")
    with open(src, "w") as f:
        f.write("\tcpu\t286\n\tbits\t16\n\torg\t0\n"
                "\tpush\tword 0x1234\n\tshl\tax,4\n\tpush\tdx\n")
    run([AS, "-8", "-f", "bin", "-o", out, src])
    bad = []
    expected = b"\xb8\x34\x12\x50" + b"\xd1\xe0" * 4 + b"\x52"
    got = open(out, "rb").read()
    if got != expected:
        bad.append("8086 lowering encoded %s, expected %s" %
                   (got.hex(), expected.hex()))
    for line in ("pusha", "leave", "imul ax,bx,3", "enter 4,0", "lgdt [bx]"):
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\t%s\n" % line)
        r = subprocess.run([AS, "-8", "-f", "bin", "-o", out, src],
                           capture_output=True, text=True)
        if r.returncode == 0:
            bad.append("%s: accepted in 8086 mode" % line)
    return bad


def segment_snippets(work):
    """seg SYMBOL uses R_SEG16 in each supported immediate context."""
    bad = []
    for line, expected, expected_off in SEGMENT_SNIPPETS:
        src = os.path.join(work, "seg.s")
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n")
            f.write("\textern\t_f\n\tglobal\t_start\n_start:\n")
            f.write("\t%s\n" % line)
        try:
            sections, relocs, sizes = ours_sections(src, work)
            if sections.get("text") != expected:
                bad.append("%s: encoded %s, expected %s" %
                           (line, sections.get("text", b"").hex(),
                            expected.hex()))
            if relocs != [(".text", expected_off, 2, 4)]:
                bad.append("%s: relocations are %r, expected R_SEG16"
                           % (line, relocs))
        except RuntimeError as e:
            bad.append("%s: %s" % (line, e))
    return bad


def icall_snippets(work):
    """-m: a call through a register or memory loads bx and calls ___icall;
    a direct call is as without it."""
    bad = []
    for line, expected in (("call ax", "8bd8e8"), ("call bx", "e8"),
                           ("call [bx+4]", "8b5f04e8"),
                           ("call word [_f]", "8b1e0000e8"),
                           ("call [bp-2]", "8b5efee8")):
        src = os.path.join(work, "icall.s")
        obj = os.path.join(work, "icall.o")
        dump = os.path.join(work, "icalldump")
        os.makedirs(dump, exist_ok=True)
        with open(src, "w") as f:
            f.write("\tcpu\t286\n\tbits\t16\n\tsection\t.text\n"
                    "\textern\t_f\n\t%s\n" % line)
        try:
            run([AS, "-m", "-o", obj, src],
                env=dict(os.environ, AS_SECTIONS=dump))
            got = open(os.path.join(dump, "text"), "rb").read().hex()
            if got != expected + "0000":
                bad.append("-m %s: encoded %s" % (line, got))
        except (RuntimeError, OSError) as e:
            bad.append("-m %s: %s" % (line, e))
    return bad


def corpus(work):
    """The sources the port assembles: runtime, loader and c1 output."""
    files = []
    files += [os.path.join(TOP, "cc", "lib286", f)
              for f in ("long.s", "float.s")]
    files += [os.path.join(TOP, "tools", "run286", "rt.asm")]
    tests = os.path.join(TOP, "cc", "tests286")
    if not os.path.isdir(tests):
        return files
    c0 = os.path.join(TOP, "cc", "c0", "c0")
    c1 = os.path.join(TOP, "cc", "c1", "c1")
    if not (os.path.exists(c0) and os.path.exists(c1)):
        return files
    # the hand-written tests, and the operator tests genops.py makes,
    # which are every operator, type and operand shape c1 has a table for
    gen = os.path.join(work, "gen")
    os.makedirs(gen, exist_ok=True)
    run([sys.executable, "-I", os.path.join(tests, "genops.py"), "-o", gen])
    srcs = [os.path.join(tests, n) for n in sorted(os.listdir(tests))
            if n.endswith(".c")]
    srcs += [os.path.join(gen, n) for n in sorted(os.listdir(gen))
             if n.endswith(".c")]
    for path in srcs:
        name = os.path.basename(path)
        base = os.path.join(work, name[:-2])
        run([CC, "-E", "-P", "-traditional-cpp", "-nostdinc", "-x", "c",
             path, "-o", base + ".i"])
        run([c0, base + ".i", base + ".1", base + ".2"])
        run([c1, base + ".1", base + ".2", base + ".s"])
        files.append(base + ".s")
    return files


def image_loaders(work):
    """Both halves of the B286EXE loader must build identically with as."""
    bad = []
    for name in ("imageboot.asm", "imageload.asm"):
        src = os.path.join(TOP, "tools", "run286", name)
        ours = os.path.join(work, name + ".ours")
        theirs = os.path.join(work, name + ".nasm")
        run([AS, "-f", "bin", "-o", ours, src])
        run([NASM, "-f", "bin", "-o", theirs, src])
        a, b = open(ours, "rb").read(), open(theirs, "rb").read()
        if a != b:
            bad.append("%s: port assembler output differs from nasm"
                       % name)
    return bad


def main():
    global verbose
    verbose = "-v" in sys.argv[1:]
    args = [a for a in sys.argv[1:] if a != "-v"]
    work = tempfile.mkdtemp(prefix="asmtest.")
    try:
        bad = snippets(work)
        bad += segment_snippets(work)
        bad += icall_snippets(work)
        bad += cpu8086_mode(work)
        bad += image_loaders(work)
        bad += newer_cpu_rejections(work)
        for src in (args if args else corpus(work)):
            bad += ["%s: %s" % (os.path.basename(src), x)
                    for x in compare(src, work)]
        for x in bad:
            print("FAIL", x)
        print("%d failures" % len(bad))
        return 1 if bad else 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
