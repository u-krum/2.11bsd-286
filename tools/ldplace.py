#!/usr/bin/env python3
"""Propose a placement of a program's modules in code segments.

usage: ldplace.py [-n SEGMENTS] [-t TRIES] RECIPE obj|archive...

The objects and archives are ld's inputs, crt0.o first.  Modules start in
segment 0 or wherever they can go, and a random search moves them between
segments, relinking each time, until every segment fits with the most room
to spare in the fullest; RECIPE gets the result (docs/OBJECT.md section 5).

What pins a module to segment 0 (docs/MEDIUM.md): it calls through a
pointer; it takes the address of its own static function; it is crt0.o; or
it is cerror, or jumps to it.  The search knows nothing of how often a call
is made, so a crossing may land in a busy path.
"""
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

# What a segment may hold here: not the format's 65535.  QEMU has been seen
# to fetch from 64K below when execution passes about 0xf500 in a code
# segment that does not start on a page boundary (docs/MEDIUM.md).
MOST = 0xf000
TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LD = os.path.join(TOP, 'cc', 'ld', 'ld')


def parse(name, d):
    """An object (docs/OBJECT.md): what it defines, wants and pins."""
    nsec, nsym, nrel = struct.unpack('<3H', d[8:14])
    symoff, reloff, stroff = struct.unpack('<3I', d[16:28])
    strings = d[stroff:]
    secs = [struct.unpack('<HHIIHH', d[32 + 16 * i:48 + 16 * i])
            for i in range(nsec)]
    syms = []
    for i in range(nsym):
        off, _, sec, _, bind, _, _ = struct.unpack(
            '<HHhBBHH', d[symoff + 12 * i:symoff + 12 * i + 12])
        text = strings[off:strings.index(b'\0', off)].decode()
        syms.append((text, sec, bind))
    code = sum(s[2] for s in secs if s[1] & 2)
    pinned = any(s[1] & 16 for s in secs if s[1] & 2)     # icall
    for i in range(nrel):
        _, si, _, kind, _, _ = struct.unpack(
            '<HHiBBH', d[reloff + 12 * i:reloff + 12 * i + 12])
        text, sec, bind = syms[si]
        if kind in (1, 5) and not bind and sec > 0 and \
                secs[sec - 1][1] & 2 and text.startswith('_'):
            pinned = True
    defs = {n for n, sec, b in syms if b and (sec > 0 or sec == -2)}
    wants = {n for n, sec, b in syms if sec == 0}
    if 'cerror' in defs | wants or name.endswith('crt0.o'):
        pinned = True
    return dict(name=name, code=code, pinned=pinned, defs=defs, wants=wants)


def members(path):
    d = open(path, 'rb').read()
    p = 8
    while p + 60 <= len(d):
        name = d[p:p + 16].decode().strip()
        size = int(d[p + 48:p + 58])
        body = d[p + 60:p + 60 + size]
        if name.startswith('#1/'):
            k = int(name[3:])
            name = body[:k].rstrip(b'\0').decode()
            body = body[k:]
        if body[:4] == b'B286':
            yield '%s(%s)' % (path, name.rstrip('/')), body
        p += 60 + size + (size & 1)


def suffix(name):
    """The end of ld's name for a module, as a recipe gives it."""
    if name.endswith(')'):
        lib, member = name.split('(', 1)
        return '%s(%s' % (os.path.basename(lib), member)
    return '/'.join(name.split('/')[-2:])


def main():
    args = sys.argv[1:]
    nseg, tries = 2, 1500
    while args and args[0] in ('-n', '-t'):
        if args[0] == '-n':
            nseg = int(args[1])
        else:
            tries = int(args[1])
        args = args[2:]
    if len(args) < 2:
        sys.exit(__doc__)
    recipe, files = args[0], args[1:]
    mods = [parse(f, open(f, 'rb').read()) for f in files
            if f.endswith('.o')]
    pool = [parse(n, b) for f in files if f.endswith('.a')
            for n, b in members(f)]
    while True:         # the members ld would take
        have = set().union(*(m['defs'] for m in mods))
        need = set().union(*(m['wants'] for m in mods)) - have
        more = next((m for m in pool if m not in mods and m['defs'] & need),
                    None)
        if more is None:
            break
        mods.append(more)
    free = [m for m in mods if not m['pinned'] and m['code']]

    scratch = tempfile.TemporaryDirectory()
    work = scratch.name
    trial = os.path.join(work, 'recipe')
    mapfile = os.path.join(work, 'map')

    def write(path, place, head):
        with open(path, 'w') as f:
            f.write(head)
            for i in range(nseg):
                f.write('segment %d code\n' % i)
            for m, s in zip(free, place):
                if s:
                    f.write('module %s %d\n' % (suffix(m['name']), s))

    def link(place):
        write(trial, place, '')
        if os.path.exists(mapfile):
            os.unlink(mapfile)
        # flat output does not check the sizes, so an overfull try has a map
        subprocess.run([LD, '-f', 'flat', '-T', trial, '-e', 'start',
                        '-o', os.path.join(work, 'out'), '-m', mapfile]
                       + files, capture_output=True)
        if not os.path.exists(mapfile):
            return [10 ** 6] * nseg
        text = open(mapfile).read()
        return [int(x, 16) for x in
                re.findall(r'segment \d+ code size 0x(\w+)', text)][:nseg]

    def cost(z):
        z = z + [0] * (nseg - len(z))
        return (sum(max(0, n - MOST) for n in z), max(z), sum(z))

    random.seed(1)
    best = [1] * len(free)
    sizes = link(best)
    for _ in range(tries):
        place = list(best)
        for _ in range(random.choice((1, 1, 1, 2, 3))):
            place[random.randrange(len(free))] = random.randrange(nseg)
        z = link(place)
        if cost(z) <= cost(sizes):
            best, sizes = place, z
    scratch.cleanup()
    if cost(sizes)[0]:
        sys.exit('ldplace: no placement fits: segments %s' % sizes)
    program = os.path.basename(os.path.splitext(recipe)[0])
    write(recipe, best,
          '# %s: where its modules go (docs/OBJECT.md section 5).\n'
          '# Made by tools/ldplace.py; segments of %s bytes when made.\n'
          % (program, ', '.join(str(n) for n in sizes)))
    print('segments', sizes)


if __name__ == '__main__':
    main()
