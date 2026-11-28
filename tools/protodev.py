#!/usr/bin/env python3
"""The lines of the root's proto that cc needs on the 286: /usr/include, as
the userland's build made it, and the libraries.

usage: protodev.py USERBUILD > lines

2.11BSD's places: libc.a and crt0.o in /lib, the others in /usr/lib.
"""
import os
import sys


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    build = sys.argv[1]
    inc = os.path.join(build, 'include')
    print('/usr/include		d 755 3 20')
    # the tree is made of links into the source: follow them
    for top, dirs, files in os.walk(inc, followlinks=True):
        dirs.sort()
        at = '/usr/include' + top[len(inc):]
        for d in dirs:
            print('%s/%s d 755 3 20' % (at, d))
        for name in sorted(files):
            if name.endswith('.h'):
                print('%s/%s f 444 3 20 %s' %
                      (at, name, os.path.join(top, name)))
    print('/usr/lib		d 755 3 20')
    lib = os.path.join(build, 'lib')
    for name in sorted(os.listdir(lib)):
        at = '/lib' if name in ('libc.a', 'crt0.o') else '/usr/lib'
        print('%s/%s f 444 3 20 %s' % (at, name, os.path.join(lib, name)))


if __name__ == '__main__':
    main()
