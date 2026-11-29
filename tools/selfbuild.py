#!/usr/bin/env python3
"""Prepare the self-build test: the 286 builds its own toolchain.

usage: selfbuild.py OUTDIR

Writes OUTDIR/proto, the root's proto with the toolchain's sources added in
/usr/src and a script, /usr/src/run.sh, that builds each tool there with
the system's yacc and cc and compares it with the one installed, which
cc286 built on the host, and compares what the system's lex makes of awk's
scanner with what the host's made; and OUTDIR/session, which runs that
script (tools/run286/session.py).  The userland must have been built.
"""
import os
import sys

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name, directory, sources, cc's flags (user/Makefile's), the installed one.
# A grammar among the sources, FILE.y:NAME.c, is made into NAME.c there.
TOOLS = [
    # yacc first: the grammars below are its work
    ('yacc', 'usr.bin/yacc', ['y1.c', 'y2.c', 'y3.c', 'y4.c'], '',
     '/usr/bin/yacc'),
    ('lex', 'usr.bin/lex',
     ['lmain.c', 'parser.y:lexgram.c', 'sub1.c', 'sub2.c', 'header.c'],
     '-Dunix -I.', '/usr/bin/lex'),
    ('cpp', 'cc/cpp', ['cpp.c', 'cpy.y:cpy.c'],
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
        grammars = [s.split(':') for s in sources if ':' in s]
        files = [s.split(':')[0] for s in sources]
        paths = [os.path.join(TOP, directory, f) for f in files]
        # and what the sources include
        extra = []
        if directory != 'bin':
            extra = [os.path.join(TOP, directory, f)
                     for f in sorted(os.listdir(os.path.join(TOP, directory)))
                     if f.endswith('.h') or f == 'files' or
                     f in ('dextern', 'ldefs.c', 'once.c', 'yylex.c') and
                     f not in files]
        for path in paths + extra:
            add.append('%s/%s f 644 0 0 %s' %
                       (at, os.path.basename(path), path))
        # build in /tmp: the sources stay as they are
        run.append('mkdir /tmp/%s; cp %s/* /tmp/%s; cd /tmp/%s' %
                   (name, at, name, name))
        for grammar, made in grammars:
            run.append('yacc %s; mv y.tab.c %s' % (grammar, made))
        run.append('cc %s -o %s %s' % (flags, name, ' '.join(
            s.split(':')[-1] for s in sources)))
        run.append('if cmp %s %s; then echo %s same; '
                   'else echo %s DIFFERS; fi' %
                   (name, installed, name, name))
        run.append('cd /; rm -r /tmp/%s' % name)
    # lex's work: awk's scanner, as the host's lex made it
    add.append('/usr/src/awk.lx.l f 644 0 0 ' +
               os.path.join(TOP, 'bin/awk/awk.lx.l'))
    add.append('/usr/src/awk.lx.c f 644 0 0 ' +
               os.path.join(TOP, 'user/build/gen/awk.lx.c'))
    run.append('lex -t /usr/src/awk.lx.l >/tmp/awk.lx.c')
    run.append('if cmp /tmp/awk.lx.c /usr/src/awk.lx.c; then echo scanner '
               'same; else echo scanner DIFFERS; fi')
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
    steps += [r'? scanner same\n', r'? built all\n# $', '> halt', '? halted']
    with open(os.path.join(out, 'session'), 'w') as f:
        f.write('\n'.join(steps) + '\n')


if __name__ == '__main__':
    main()
