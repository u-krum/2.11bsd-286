#!/usr/bin/env python3
"""fdcheck.py - check the floppy the boot test wrote, from outside.

usage: fdcheck.py IMAGE

"systest floppy" (user/systest.c) writes runs of NBIG sectors at FDAT of a
blank 1.44MB disk in the second drive, each byte j of sector s being
7s + (s >> 8) + j.  Those sectors must hold that, and every other one must
still be zero: a driver that put a sector in the wrong place would read it
back from the same wrong place, and only the image shows it.
"""
import sys

NBIG = 9
SECTORS = 2880
FDAT = (0, 16, 34, 1439, SECTORS - NBIG)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    img = open(sys.argv[1], "rb").read()
    if len(img) != SECTORS * 512:
        sys.exit("fdcheck: %d bytes, not a 1.44MB disk" % len(img))
    written = {s for at in FDAT for s in range(at, at + NBIG)}
    bad = []
    for s in range(SECTORS):
        want = bytes((7 * s + (s >> 8) + j) & 0xff for j in range(512)) \
            if s in written else bytes(512)
        if img[s * 512:(s + 1) * 512] != want:
            bad.append(s)
    if bad:
        sys.exit("fdcheck: FAIL: %d sectors wrong, the first %s" %
                 (len(bad), bad[:8]))
    print("fdcheck: %d sectors written where they should be" % len(written))


if __name__ == "__main__":
    main()
