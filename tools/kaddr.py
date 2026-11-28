#!/usr/bin/env python3
"""kaddr.py - name the kernel functions that code addresses fall in.

usage: python3 tools/kaddr.py MAP SEG ADDR...

MAP is ld's -m map of the kernel (sys/build/I286.map), SEG the code
segment, and each ADDR a hexadecimal offset in it, such as a return
address from a kernel trap's stack dump.
"""
import sys


def main():
    if len(sys.argv) < 4:
        sys.stderr.write(__doc__)
        return 2
    seg = sys.argv[2]
    syms = []
    for line in open(sys.argv[1]):
        w = line.split()
        if len(w) >= 2 and w[0].startswith(seg + ":0x"):
            syms.append((int(w[0].split(":")[1], 16), " ".join(w[1:])))
    syms.sort()
    for a in sys.argv[3:]:
        v = int(a, 16)
        best = None
        for addr, name in syms:
            if addr <= v:
                best = (addr, name)
        if best:
            print("%s:%04x  %s+0x%x" % (seg, v, best[1], v - best[0]))
        else:
            print("%s:%04x  ?" % (seg, v))
    return 0


if __name__ == "__main__":
    sys.exit(main())
