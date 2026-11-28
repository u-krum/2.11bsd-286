#!/usr/bin/env python3
"""disklabel.py - write a 2.11BSD disk label on a disk image.

usage: disklabel.py [--if-none] IMAGE PARTITION...

Each PARTITION is  LETTER:SIZE:OFFSET:TYPE  with the size and offset in
512-byte sectors and the type unused, swap or 2.11BSD:
    disklabel.py hd.raw a:8192:0:2.11BSD b:8192:8192:swap c:24576:0:unused d:8192:16384:2.11BSD
The label goes in sector 1, the second half of the boot block of the file
system in partition a (sys/h/disklabel.h); nothing else is touched.
--if-none leaves a disk that has a good label as it is.

This is what disklabel(8) does on a running system, done on the host for a
disk that has not been booted.  The layout is struct disklabel as the 286
compiler lays it out (sys/header-smoke.c checks the same offsets):
little-endian, a long's low word first, on 2-byte boundaries.
"""
import argparse
import os
import struct
import sys

SECTOR = 512
LABELSECTOR = 1
MAGIC = 0x82564557
MAXPARTITIONS = 8
FSTYPES = {"unused": 0, "swap": 1, "2.11BSD": 5}
# d_magic .. d_sbsize, then MAXPARTITIONS partitions
HEAD = "<IBB16s16sHHHHHIHHHHBBBBHH5I5IIHHHH"
PART = "<IIHBB"
SIZE = struct.calcsize(HEAD) + MAXPARTITIONS * struct.calcsize(PART)
assert struct.calcsize(HEAD) == 120 and SIZE == 216


def checksum(label):
    """dkcksum(): the xor of the words up to the last partition's end."""
    npart = struct.unpack_from("<H", label, 114)[0]
    end = 120 + npart * struct.calcsize(PART)
    s = 0
    for (w,) in struct.iter_unpack("<H", bytes(label[:end])):
        s ^= w
    return s


def good(label):
    magic, = struct.unpack_from("<I", label, 0)
    magic2, = struct.unpack_from("<I", label, 108)
    npart, = struct.unpack_from("<H", label, 114)
    return (magic == MAGIC and magic2 == MAGIC and
            npart <= MAXPARTITIONS and checksum(label) == 0)


def make(total, parts):
    npart = max(parts) + 1
    nsect, ntrk = 63, 16
    f = [MAGIC, 6, 0, b"IDE", b"2.11BSD",       # DTYPE_ST506
         SECTOR, nsect, ntrk, total // (nsect * ntrk), nsect * ntrk,
         total, 0, 0, 0,
         3600, 1, 0, 0, 0, 0, 0] + [0] * 5 + [0] * 5 + [
         MAGIC, 0, npart, 1024, 1024]
    label = bytearray(struct.pack(HEAD, *f))
    for i in range(MAXPARTITIONS):
        size, offset, fstype = parts.get(i, (0, 0, 0))
        fsize, frag = (1024, 1) if fstype == FSTYPES["2.11BSD"] else (0, 0)
        label += struct.pack(PART, size, offset, fsize, fstype, frag)
    struct.pack_into("<H", label, 112, checksum(label))
    assert good(label)
    return bytes(label)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--if-none", action="store_true")
    ap.add_argument("image")
    ap.add_argument("partition", nargs="+")
    a = ap.parse_args()
    total = os.path.getsize(a.image) // SECTOR
    parts = {}
    for spec in a.partition:
        try:
            letter, size, offset, fstype = spec.split(":")
            i = "abcdefgh".index(letter)
            parts[i] = (int(size), int(offset), FSTYPES[fstype])
        except (ValueError, KeyError):
            sys.exit("disklabel: bad partition %r" % spec)
        if parts[i][0] + parts[i][1] > total:
            sys.exit("disklabel: partition %s is off the disk" % letter)
    if 0 not in parts or parts[0][1] != 0:
        sys.exit("disklabel: partition a must start at sector 0")
    with open(a.image, "r+b") as f:
        f.seek(LABELSECTOR * SECTOR)
        if a.if_none and good(f.read(SIZE)):
            return
        f.seek(LABELSECTOR * SECTOR)
        f.write(make(total, parts).ljust(SECTOR, b"\0"))


if __name__ == "__main__":
    main()
