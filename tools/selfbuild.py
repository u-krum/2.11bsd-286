#!/usr/bin/env python3
"""The self-build test: the 286 fetches the source tree, unpacks it, builds
from it, and what it makes is what the host made.

usage: selfbuild.py --image KERNEL --hda DISK OUTDIR

Writes OUTDIR/src.zip, the tree as git has it with what is changed here (as
GitHub serves a branch: one directory with the tree in it), and
OUTDIR/expect.zip, what the host made of the files tools/selfbuild.sh's
helpers write.  It serves both over HTTP, boots DISK, a root with no
sources on it, with a network card, and there gets them with getsrc, which
fetches and unzips, and runs selfbuild.sh -c on the tree.  Nothing leaves
this machine.  The userland and the kernel must have been built.
"""
import argparse
import functools
import http.server
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
import zipfile

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(TOP, 'tools/run286'))
import run286  # noqa: E402
import session  # noqa: E402

TREE = '2.11bsd-286-test'

# what selfbuild.sh says, in its order
STEPS = ('yacc lex cpp c0 c1 as ld cc mkstr bsmkstr awkproc sm strfile '
         'initdeck errlst mksys mkconf scanner').split()


def tree_zip(path):
    """The files git has or would add, as they are now."""
    names = subprocess.run(
        ['git', '-C', TOP, 'ls-files', '-z', '-c', '-o', '--exclude-standard'],
        check=True, capture_output=True).stdout.decode().split('\0')
    # not strict: a ZIP's dates begin in 1980, and upstream's files may be
    # older; they are given 1980's first day
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED,
                         strict_timestamps=False) as z:
        for name in sorted(set(names) - {''}):
            source = os.path.join(TOP, name)
            if not os.path.lexists(source):
                continue            # removed, and not yet committed
            if os.path.islink(source):
                info = zipfile.ZipInfo('%s/%s' % (TREE, name))
                info.create_system = 3                  # Unix
                info.external_attr = (stat.S_IFLNK | 0o777) << 16
                z.writestr(info, os.readlink(source))
            else:
                z.write(source, '%s/%s' % (TREE, name))


def expected():
    """{name under expect/: the host's file}."""
    files = {}

    def add(step, source, *names):
        for n in names:
            files['%s/%s' % (step, n)] = os.path.join(TOP, source, n)

    makefile = open(os.path.join(TOP, 'user/Makefile')).read()
    listed = re.search(r'^EXSRC = ((?:.*\\\n)*.*)', makefile, re.M).group(1)
    ex = [f + '.c' for f in listed.replace('\\', ' ').split()]
    add('mkstr', 'user/build/gen/ex', 'exstrings', *['x/' + f for f in ex])
    add('bsmkstr', 'user/build/gen/battlestar', 'battle_strings',
        'xxglobals.c', 'xxdayfile.c', 'xxnightfile.c')
    files['awkproc/awk.h'] = os.path.join(TOP, 'user/build/gen/awk.d/awk.h')
    add('awkproc', 'user/build/gen', 'proctab.c')
    add('sm', 'user/build/gamedata', *['smap.%d' % n for n in range(8)])
    add('strfile', 'user/build/gamedata', 'fortunes.dat')
    add('initdeck', 'user/build/gamedata', 'cards.pck')
    add('errlst', 'user/build/root/etc', 'syserrlst')
    stubs = os.path.join(TOP, 'user/build/libc/gensys')
    for f in os.listdir(stubs):
        if f.endswith('.s'):
            files['mksys/out/' + f] = os.path.join(stubs, f)
    for f in ['param.c', 'ioconf.c'] + [
            '%s.h' % d for d in
            'fd hd bk ingres pty sl tb ne loop ether imp hy'.split()]:
        files['mkconf/gen/' + f] = os.path.join(TOP, 'sys/build/gen', f)
    add('scanner', 'user/build/gen', 'awk.lx.c')
    return files


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', required=True)
    ap.add_argument('--hda', required=True)
    ap.add_argument('out')
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    www = os.path.join(out, 'www')
    shutil.rmtree(www, ignore_errors=True)
    os.makedirs(www)
    tree_zip(os.path.join(www, 'src.zip'))
    with zipfile.ZipFile(os.path.join(www, 'expect.zip'), 'w',
                         zipfile.ZIP_DEFLATED, strict_timestamps=False) as z:
        for name, source in sorted(expected().items()):
            z.write(source, 'expect/' + name)

    server = http.server.ThreadingHTTPServer(
        ('127.0.0.1', 0), functools.partial(Quiet, directory=www))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    host = 'http://10.0.2.2:%d' % server.server_address[1]

    # multi-user, for the network
    steps = [r'? \n# $', '^ D', '? login: $', '> root', r'? \n# $',
             '> getsrc %s/src.zip && cd /usr/src/%s && echo got it' %
             (host, TREE),
             r'? \ngot it\n# $',
             '> fetch -q -o /tmp/e.zip %s/expect.zip && '
             'unzip -q -d /tmp /tmp/e.zip && echo expecting' % host,
             r'? \nexpecting\n# $',
             '> sh tools/selfbuild.sh -c /tmp/expect']
    # no newline before: the one that ends the line before is taken
    steps += [r'? %s same\n' % name for name in STEPS]
    steps += [r'? built all, in /usr/obj\n# $', '> halt', '? halted']
    with tempfile.TemporaryDirectory(prefix='selfbuild.') as work:
        script = os.path.join(work, 'session')
        with open(script, 'w') as f:
            f.write('\n'.join(steps) + '\n')
        image = run286.build_image(os.path.abspath(a.image), work,
                                   serial=True)
        cmd = session.qemu_cmd(image, a.hda, None,
                               os.path.join(out, 'debug'), True)
        status = session.scripted(cmd, session.parse(script), 180, 30)
    server.shutdown()
    return status


if __name__ == '__main__':
    sys.exit(main())
