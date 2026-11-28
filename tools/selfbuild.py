#!/usr/bin/env python3
"""Prepare the self-build test: the 286 builds its own toolchain.

usage: selfbuild.py OUTDIR

Writes OUTDIR/proto, the root's proto with the toolchain's sources added in
/usr/src and a script, /usr/src/run.sh, that compiles each tool there with
the system's cc and compares it with the one installed, which cc286 built
on the host; and OUTDIR/session, which runs that script
(tools/run286/session.py).  The userland must have been built.
"""
import os
import sys

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name, directory, sources, cc's flags (user/Makefile's), the installed one
TOOLS = [
    ('cpp', 'cc/cpp', ['cpp.c', 'user/build/gen/cpy.c'],
     '-Dunix=1 -DFLEXNAMES -I.', '/lib/cpp'),
    ('c0', 'cc/c0', ['c0%d.c' % i for i in range(6)], '', '/lib/c0'),
    ('c1', 'cc/c1', ['c10.c', 'c11.c', 'c12.c', 'c13.c', 'table.c'], '-I.',
     '/lib/c1'),
    ('as', 'cc/as', ['as.c', 'ins.c', 'obj.c'], '', '/bin/as'),
    ('ld', 'cc/ld', ['ld.c'], '', '/bin/ld'),
    ('cc', 'bin', ['cc.c'], '', '/bin/cc'),
]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = os.path.abspath(sys.argv[1])
    os.makedirs(out, exist_ok=True)
    proto = open(os.path.join(TOP, 'user/proto.build')).read()
    add = ['/usr/src d 755 0 0']
    run = []
    for name, directory, sources, flags, installed in TOOLS:
        at = '/usr/src/' + name
        add.append('%s d 755 0 0' % at)
        # a source named with a path is from elsewhere in the tree
        paths = [os.path.join(TOP, s) if '/' in s else
                 os.path.join(TOP, directory, s) for s in sources]
        extra = []
        if directory != 'bin':
            extra = [os.path.join(TOP, directory, f)
                     for f in sorted(os.listdir(os.path.join(TOP, directory)))
                     if f.endswith('.h') or f == 'yylex.c']
        for path in paths + extra:
            add.append('%s/%s f 644 0 0 %s' %
                       (at, os.path.basename(path), path))
        # build in /tmp: the sources stay as they are
        run.append('mkdir /tmp/%s; cp %s/* /tmp/%s; cd /tmp/%s' %
                   (name, at, name, name))
        run.append('cc %s -o %s %s' % (flags, name, ' '.join(
            os.path.basename(p) for p in paths)))
        run.append('if cmp %s %s; then echo %s same; '
                   'else echo %s DIFFERS; fi' %
                   (name, installed, name, name))
        run.append('cd /; rm -r /tmp/%s' % name)
    run.append('echo built all')
    script = os.path.join(out, 'run.sh')
    with open(script, 'w') as f:
        f.write('\n'.join(run) + '\n')
    add.append('/usr/src/run.sh f 644 0 0 ' + script)
    with open(os.path.join(out, 'proto'), 'w') as f:
        f.write(proto + '\n'.join(add) + '\n')
    steps = [r'? \n# $', '> sh /usr/src/run.sh']
    for tool in TOOLS:
        # no newline before: the one that ends the line before is taken
        steps.append(r'? %s same\n' % tool[0])
    steps += [r'? built all\n# $', '> halt', '? halted']
    with open(os.path.join(out, 'session'), 'w') as f:
        f.write('\n'.join(steps) + '\n')


if __name__ == '__main__':
    main()
