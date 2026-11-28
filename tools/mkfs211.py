#!/usr/bin/env python3
"""mkfs211.py - make a 2.11BSD file system image for the 286 port, and fill it.

usage: python3 tools/mkfs211.py <image> <blocks> <inodes> <proto>

  <image>   written; <blocks> 1K blocks long
  <blocks>  the file system's size, fs_fsize
  <inodes>  how many inodes the i-list holds (rounded up to a block)
  <proto>   what goes in it, one entry per line:

      <path> d <mode> <uid> <gid>                  a directory
      <path> f <mode> <uid> <gid> <host file>      a file, from the host
      <path> l <mode> <uid> <gid> <target>         a symbolic link
      <path> c <mode> <uid> <gid> <major> <minor>  a character device
      <path> b <mode> <uid> <gid> <major> <minor>  a block device
      <path> h <existing path>                     a hard link

  The mode is octal permission bits. A directory's parent must come first;
  / is made whatever the proto says. # starts a comment.

This is what 2.11BSD's mkfs(8) and a proto file did on the PDP-11, run on
the host instead, because nothing runs on the target yet (docs/PORT.md 3.6).
The layout is the 2.11BSD (4.1-derived) file system the kernel reads -
sys/h/fs.h, inode.h and dir.h as the port has them - in the port's byte
order: little-endian, and a long's low word first, which is the 286's and
not the PDP-11's (PORT.md 3.2). A PDP-11 image is not readable as is.

  block 0      boot block (zero)
  block 1      super block: struct fs
  blocks 2..   the i-list: 16 64-byte dinodes a block, inode 1 first
  then         data, and the free list: up to NICFREE free block numbers in
               the super block, the first of them naming a block that holds
               the next NICFREE (struct fblk), and 0 ending the chain
"""

import os
import struct
import sys
import time

BSIZE = 1024
INOPB = 16
NICFREE = 50
NICINOD = 100
NDADDR = 4
NINDIR = BSIZE // 4
DIRBLKSIZ = 512
MAXNAMLEN = 63
ROOTINO = 2

IFDIR = 0o040000
IFCHR = 0o020000
IFBLK = 0o060000
IFREG = 0o100000
IFLNK = 0o120000


def die(msg):
    sys.stderr.write("mkfs211: %s\n" % msg)
    sys.exit(1)


class FS(object):
    def __init__(self, nblocks, ninodes):
        self.nblocks = nblocks
        self.ilist_blocks = (ninodes + INOPB - 1) // INOPB
        self.isize = 2 + self.ilist_blocks
        self.ninodes = self.ilist_blocks * INOPB
        if self.isize + 16 > nblocks:
            die("%d blocks is too small for %d inodes" % (nblocks, ninodes))
        self.img = bytearray(nblocks * BSIZE)
        self.next_block = self.isize
        self.next_ino = ROOTINO + 1     # / is ROOTINO; the rest follow it
        self.inodes = {}        # ino -> dict
        self.now = int(os.environ.get("SOURCE_DATE_EPOCH", time.time()))

    # ------------------------------------------------------------ blocks
    def balloc(self):
        if self.next_block >= self.nblocks:
            die("file system full")
        b = self.next_block
        self.next_block += 1
        return b

    def put(self, bno, data, off=0):
        a = bno * BSIZE + off
        self.img[a:a + len(data)] = data

    def write_data(self, data):
        """Lay data out in blocks; return the 7 block addresses."""
        nblk = (len(data) + BSIZE - 1) // BSIZE
        blocks = []
        for i in range(nblk):
            b = self.balloc()
            self.put(b, data[i * BSIZE:(i + 1) * BSIZE])
            blocks.append(b)
        addr = [0] * 7
        for i in range(min(NDADDR, nblk)):
            addr[i] = blocks[i]
        rest = blocks[NDADDR:]
        if rest:
            addr[NDADDR] = self.indirect(rest[:NINDIR])
            rest = rest[NINDIR:]
        if rest:
            firsts = []
            while rest:
                firsts.append(self.indirect(rest[:NINDIR]))
                rest = rest[NINDIR:]
            if len(firsts) > NINDIR:
                die("file too large (triple indirect)")
            addr[NDADDR + 1] = self.indirect(firsts)
        return addr

    def indirect(self, blocks):
        b = self.balloc()
        self.put(b, struct.pack("<%dI" % len(blocks), *blocks))
        return b

    # ------------------------------------------------------------ inodes
    def ialloc(self):
        if self.next_ino > self.ninodes:
            die("out of inodes")
        i = self.next_ino
        self.next_ino += 1
        return i

    def write_inode(self, ino, mode, nlink, uid, gid, size, addr, rdev=None):
        d = struct.pack("<HHHHI", mode, nlink, uid, gid, size)
        if rdev is not None:
            # i_dummy, then i_rdev: the second word of di_addr[0]
            a = struct.pack("<HH", 0, rdev) + b"\0" * 24
        else:
            a = struct.pack("<7I", *addr)
        d += a
        d += b"\0" * 10                         # di_reserved
        d += struct.pack("<H", 0)               # di_flags
        d += struct.pack("<III", self.now, self.now, self.now)
        assert len(d) == 64
        blk = 2 + (ino - 1) // INOPB
        off = ((ino - 1) % INOPB) * 64
        self.put(blk, d, off)

    # ------------------------------------------------------------ the free list
    def freelist(self):
        """Free every block not used, high to low, the way the kernel's
        free() would, so that allocation hands out the low ones first."""
        nfree = 1
        free = [0] * NICFREE        # free[0] == 0 ends the chain
        tfree = 0
        for b in range(self.nblocks - 1, self.next_block - 1, -1):
            if nfree >= NICFREE:
                self.put(b, struct.pack("<h%dI" % NICFREE, nfree, *free))
                nfree = 0
            free[nfree] = b
            nfree += 1
            tfree += 1
        return nfree, free, tfree

    def superblock(self, nfree, free, tfree, used_inodes):
        free_inodes = [i for i in range(self.next_ino, self.ninodes + 1)]
        tinode = len(free_inodes)
        cache = free_inodes[:NICINOD]
        ninode = len(cache)
        cache = cache + [0] * (NICINOD - ninode)
        sb = struct.pack("<HIh", self.isize, self.nblocks, nfree)
        sb += struct.pack("<%dI" % NICFREE, *free)
        sb += struct.pack("<h", ninode)
        # the kernel takes from the end of fs_inode: hand out the lowest last
        sb += struct.pack("<%dH" % NICINOD, *reversed(cache[:ninode]),
                          *cache[ninode:])
        sb += struct.pack("<bbbb", 0, 0, 0, 0)   # flock fmod ilock ronly
        sb += struct.pack("<IIH", self.now, tfree, tinode)
        sb += struct.pack("<hh", 1, 1)           # fs_step, fs_cyl
        sb += b"/".ljust(12, b"\0")               # fs_fsmnt
        sb += struct.pack("<HHH", self.next_ino - 1, 0, 0)
        assert len(sb) == 446, len(sb)
        self.put(1, sb)


def direntries(entries):
    """A directory's contents, in DIRBLKSIZ chunks that no entry crosses,
    the last entry of each stretched to the chunk's end."""
    chunks = []
    cur = []
    used = 0
    for name, ino in entries:
        nb = name.encode()
        if len(nb) > MAXNAMLEN:
            die("name too long: %s" % name)
        size = (6 + len(nb) + 1 + 3) & ~3
        if used + size > DIRBLKSIZ:
            chunks.append(cur)
            cur = []
            used = 0
        cur.append([ino, size, nb])
        used += size
    chunks.append(cur)
    out = bytearray()
    for ch in chunks:
        c = bytearray()
        for i, (ino, size, nb) in enumerate(ch):
            if i == len(ch) - 1:
                size = DIRBLKSIZ - len(c)
            rec = struct.pack("<HHH", ino, size, len(nb)) + nb
            rec += b"\0" * (size - len(rec))
            c += rec
        out += c
    return bytes(out)


def main():
    if len(sys.argv) != 5:
        sys.stderr.write(__doc__)
        return 2
    image, nblocks, ninodes, proto = sys.argv[1:]
    fs = FS(int(nblocks), int(ninodes))

    # Parse the proto into a tree first: a directory's contents are only
    # known once everything in it has been read.
    nodes = {}          # path -> dict
    order = []
    with open(proto) as f:
        for lineno, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            w = line.split()
            path = os.path.normpath(w[0])
            if path in nodes and path != "/":
                die("%s:%d: %s twice" % (proto, lineno, path))
            kind = w[1]
            n = dict(kind=kind, path=path, children=[])
            if kind == "h":
                n["target"] = os.path.normpath(w[2])
            else:
                n["mode"] = int(w[2], 8)
                n["uid"] = int(w[3])
                n["gid"] = int(w[4])
                n["args"] = w[5:]
            nodes[path] = n
            order.append(path)
            if path != "/":
                parent = os.path.dirname(path)
                if parent not in nodes or nodes[parent]["kind"] != "d":
                    die("%s:%d: %s has no directory %s before it"
                        % (proto, lineno, path, parent))
                nodes[parent]["children"].append(path)
    if "/" not in nodes:
        die("the proto has no /")

    # Inode numbers: / is ROOTINO, then in proto order. Inode 1 is the
    # PDP-11's bad block file: allocated, so the kernel never hands it out.
    fs.write_inode(1, IFREG, 0, 0, 0, 0, [0] * 7)
    ino = {}
    for p in order:
        if nodes[p]["kind"] == "h":
            continue
        ino[p] = ROOTINO if p == "/" else fs.ialloc()
    for p in order:
        if nodes[p]["kind"] == "h":
            t = nodes[p]["target"]
            if t not in ino or nodes[t]["kind"] == "d":
                die("hard link %s to %s, which is not a file" % (p, t))
            ino[p] = ino[t]
    links = {}
    for p in order:
        links[ino[p]] = links.get(ino[p], 0) + 1

    for p in order:
        n = nodes[p]
        k = n["kind"]
        if k == "h":
            continue
        i = ino[p]
        if k == "d":
            parent = "/" if p == "/" else os.path.dirname(p)
            ents = [(".", i), ("..", ino[parent])]
            ents += [(os.path.basename(c), ino[c]) for c in n["children"]]
            data = direntries(ents)
            subdirs = sum(1 for c in n["children"]
                          if nodes[c]["kind"] == "d")
            addr = fs.write_data(data)
            fs.write_inode(i, IFDIR | n["mode"], 2 + subdirs, n["uid"],
                           n["gid"], len(data), addr)
        elif k == "f":
            with open(n["args"][0], "rb") as f:
                data = f.read()
            addr = fs.write_data(data)
            fs.write_inode(i, IFREG | n["mode"], links[i], n["uid"],
                           n["gid"], len(data), addr)
        elif k == "l":
            data = n["args"][0].encode()
            addr = fs.write_data(data)
            fs.write_inode(i, IFLNK | n["mode"], 1, n["uid"], n["gid"],
                           len(data), addr)
        elif k in "cb":
            dev = (int(n["args"][0]) << 8) | int(n["args"][1])
            t = IFCHR if k == "c" else IFBLK
            fs.write_inode(i, t | n["mode"], 1, n["uid"], n["gid"], 0,
                           None, rdev=dev)
        else:
            die("%s: unknown kind %s" % (p, k))

    nfree, free, tfree = fs.freelist()
    fs.superblock(nfree, free, tfree, fs.next_ino - 1)
    with open(image, "wb") as f:
        f.write(fs.img)
    print("mkfs211: %s: %d blocks, %d inodes (%d used), %d blocks free"
          % (image, fs.nblocks, fs.ninodes, fs.next_ino - 1, tfree))
    return 0


if __name__ == "__main__":
    sys.exit(main())
