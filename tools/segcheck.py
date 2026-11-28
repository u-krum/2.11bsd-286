#!/usr/bin/env python3
"""Check the kernel's code segments against their limit, and say what room
each has left.

usage: segcheck.py MAP

MAP is ld -m's. A code segment must not pass 0xf000 bytes, as
tools/ldplace.py holds the programs' to.
"""
import re
import sys

LIMIT = 0xf000


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    bad = 0
    for line in open(sys.argv[1]):
        m = re.match(r'segment (\d+) code size 0x([0-9a-f]+)', line)
        if m:
            left = LIMIT - int(m.group(2), 16)
            print('segment %s: %d bytes of room' % (m.group(1), left))
            if left < 0:
                bad = 1
    if bad:
        sys.exit('segcheck: a code segment is past 0x%x' % LIMIT)


if __name__ == '__main__':
    main()
