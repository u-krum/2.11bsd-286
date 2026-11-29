#!/usr/bin/env python3
"""Check the kernel's code segments against their limit, and say what room
each has left.

usage: segcheck.py MAP

MAP is ld -m's. A code segment must not pass 0xf000 bytes, as
tools/ldplace.py holds the programs' to.  The segments, the data segment
with its whole 64K, must also end below where the boot loader reads the
image, 0x60000 (tools/run286/imageload.asm), from which it copies them.
"""
import re
import sys

LIMIT = 0xf000
IMAGE = 0x60000


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    bad = []
    end = 0
    for line in open(sys.argv[1]):
        m = re.match(r'segment (\d+) (code|data) size 0x([0-9a-f]+) '
                     r'load 0x([0-9a-f]+)', line)
        if not m:
            continue
        size, load = int(m.group(3), 16), int(m.group(4), 16)
        if m.group(2) == 'data':
            end = max(end, load + 0x10000)
            print('segment %s: %d bytes of data room'
                  % (m.group(1), 0x10000 - size))
            continue
        end = max(end, load + size)
        print('segment %s: %d bytes of room' % (m.group(1), LIMIT - size))
        if size > LIMIT:
            bad.append('a code segment is past 0x%x' % LIMIT)
    if end > IMAGE:
        bad.append('the segments end at 0x%x, past 0x%x' % (end, IMAGE))
    if bad:
        sys.exit('segcheck: ' + '; '.join(bad))


if __name__ == '__main__':
    main()
