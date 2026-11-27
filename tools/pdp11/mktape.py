#!/usr/bin/env python3
"""Build a SIMH .tap image of the 2.11BSD boot tape.

usage: mktape.py DISTDIR OUT.tap

Follows the distribution's own maketape.data: each line names a file
and its blocking factor (records of factor*512 bytes, the last one
padded with zeros, as maketape.c does), and '*' writes a tape mark.

SIMH tape format: each record is a 32-bit little-endian byte count,
the data, and the count again; a tape mark is a zero count.
"""
import os
import struct
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.strip().splitlines()[2])
    dist, out = sys.argv[1], sys.argv[2]
    with open(os.path.join(dist, "maketape.data")) as f:
        layout = [line.split() for line in f if line.strip()]

    with open(out, "wb") as tap:
        for name, factor in layout:
            recsz = int(factor) * 512
            if name == "*":
                tap.write(struct.pack("<I", 0))
                continue
            with open(os.path.join(dist, name), "rb") as f:
                data = f.read()
            for off in range(0, len(data), recsz):
                rec = data[off:off + recsz].ljust(recsz, b"\0")
                hdr = struct.pack("<I", recsz)
                tap.write(hdr + rec + hdr)
            print(f"{name}: {len(data)} bytes, {-(-len(data) // recsz)} records of {recsz}")
        # end of tape: two tape marks
        tap.write(struct.pack("<I", 0) * 2)


if __name__ == "__main__":
    main()
