#!/usr/bin/env python3
"""checkfs64.py - Phase 1 gate: read an i286-made filesystem image with
nothing but the amd64 (LP64) on-disk constants asserted in
sys/header-smoke64.c. If the constants and mkfs211.py disagree, this
fails before any amd64 kernel code exists to corrupt the filesystem.

usage: python3 tools/checkfs64.py [workdir]
exit 0 = image reads correctly by the amd64 layout.
"""
import os, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr); sys.exit(1)
    return r.stdout

def main():
    work = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="checkfs64-")
    os.makedirs(work, exist_ok=True)
    proto = os.path.join(work, "proto.txt")
    hello = os.path.join(work, "hello.txt")
    open(hello, "w").write("hello from i286-made image\n")
    open(proto, "w").write(
        "/ d 755 0 0\n"
        "/hello.txt f 644 0 0 %s\n" % hello)
    img = os.path.join(work, "root.fs")
    run(["python3", os.path.join(ROOT, "tools/mkfs211.py"), img, "204800", "8192", proto])
    data = open(img, "rb").read()
    # superblock at block 1 (offset 1024), smoke64 offsets:
    sb = 1024
    isize, fsize, nfree = struct.unpack_from("<HIh", data, sb)          # 0,2,6
    free0, = struct.unpack_from("<I", data, sb + 8)                     # fs_free[0]
    ninode, = struct.unpack_from("<h", data, sb + 208)                  # fs_ninode
    now, tfree = struct.unpack_from("<II", data, sb + 414)              # fs_time, fs_tfree
    flags, = struct.unpack_from("<H", data, sb + 444)                   # fs_flags
    assert fsize == 204800, fsize
    assert isize == 2 + (8192 + 15) // 16, isize
    assert nfree >= 1 and free0 != 0
    assert now > 0 and tfree > 0
    # root dinode (inode 2) at block 2, slot 1: mode@0 size@8 addr@12
    dino = 2 * 1024 + 64
    mode, nlink, uid, gid, size = struct.unpack_from("<HHHHI", data, dino)
    addr = struct.unpack_from("<7I", data, dino + 12)
    atime, = struct.unpack_from("<I", data, dino + 52)
    assert mode & 0o170000 == 0o040000, oct(mode)      # IFDIR
    assert size > 0 and addr[0] != 0, (size, addr)
    # first directory block: "." -> inode 2, ".." -> 2, "hello.txt" -> 3
    dblk = data[addr[0] * 1024:(addr[0] + 1) * 1024]
    ino0, reclen0, name0 = struct.unpack_from("<HHH", dblk, 0)
    assert ino0 == 2 and dblk[6:7] == b".", (ino0, name0)
    ino1, _, _ = struct.unpack_from("<HHH", dblk, reclen0)
    assert ino1 == 2
    # hello.txt dinode (inode 3): slot 2, its block holds the text
    hdino = 2 * 1024 + 2 * 64
    hmode, _, _, _, hsize = struct.unpack_from("<HHHHI", data, hdino)
    haddr, = struct.unpack_from("<I", data, hdino + 12)
    assert hmode & 0o170000 == 0o100000, oct(hmode)    # IFREG
    body = data[haddr * 1024:haddr * 1024 + hsize]
    assert body == b"hello from i286-made image\n", body
    # disklabel on a copy, read back at smoke64 offsets
    disk = os.path.join(work, "hd.raw")
    # disklabel.py needs the target file to exist with the right size:
    with open(disk, "wb") as f: f.truncate(245760 * 512)
    run(["python3", os.path.join(ROOT, "tools/disklabel.py"), disk,
         "a:204800:0:2.11BSD", "b:8192:204800:swap", "c:245760:0:unused",
         "d:32768:212992:2.11BSD"])
    lab = open(disk, "rb").read()[512:512 + 216]
    magic, = struct.unpack_from("<I", lab, 0)
    secperunit, = struct.unpack_from("<I", lab, 48)
    magic2, = struct.unpack_from("<I", lab, 108)
    npart, = struct.unpack_from("<H", lab, 114)
    psize, poff = struct.unpack_from("<II", lab, 120)
    assert magic == 0x82564557 and magic2 == 0x82564557, hex(magic)
    assert secperunit == 245760, secperunit
    assert npart == 4 and (psize, poff) == (204800, 0), (npart, psize, poff)
    print("checkfs64: PASS (superblock, dinodes, directory, file body, disklabel @ smoke64 offsets)")
    return 0

if __name__ == "__main__":
    sys.exit(main())
