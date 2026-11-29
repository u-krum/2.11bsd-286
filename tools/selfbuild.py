#!/usr/bin/env python3
"""Prepare the self-build test: the 286 builds its own toolchain, and runs
what else a build runs.

usage: selfbuild.py OUTDIR

Writes OUTDIR/proto, the root's proto with sources added in /usr/src and a
script, /usr/src/run.sh; and OUTDIR/session, which runs that script
(tools/run286/session.py).  The script

  - builds each tool of TOOLS with the system's yacc and cc, and compares it
    with the one installed, which cc286 built on the host;
  - builds and runs each program or script of helpers(), which make sources
    and data files during a build, and compares what each makes with what
    the host made;
  - has lex make awk's scanner, and compares that too.

The userland and the kernel must have been built.
"""
import os
import re
import sys

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# What a tool needs made before it is compiled: more sources, the commands,
# and which of its sources they write.
BEFORE = {
    # c1's tables, from optable, by the program that does that
    'c1': (['cvopt.c', 'optable'],
           ['cc -o cvopt cvopt.c', './cvopt optable table.c'], ['table.c']),
}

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


def helpers():
    """What else a build runs, each as (name, inputs, commands, made):
    inputs are {name in the directory it runs in: source in the tree}, and
    made is {a file the commands write: the host's, in the tree}."""
    def flat(directory, *names):
        return dict((n, '%s/%s' % (directory, n)) for n in names)

    # ex's error messages, taken out of its sources by mkstr
    makefile = open(os.path.join(TOP, 'user/Makefile')).read()
    listed = re.search(r'^EXSRC = ((?:.*\\\n)*.*)', makefile, re.M).group(1)
    ex = [f + '.c' for f in listed.replace('\\', ' ').split()]
    inputs = flat('ucb/ex', *ex)
    inputs['mkstr.c'] = 'ucb/mkstr.c'
    made = {'exstrings': 'user/build/gen/ex/exstrings'}
    made.update(('x/' + f, 'user/build/gen/ex/x/' + f) for f in ex)
    yield ('mkstr', inputs,
           ['cc -o mkstr mkstr.c', './mkstr exstrings x/ ' + ' '.join(ex)],
           made)

    # battlestar's descriptions, by its own mkstr
    bs = ['globals', 'dayfile', 'nightfile']
    made = flat('user/build/gen/battlestar', 'battle_strings',
                *['xx%s.c' % f for f in bs])
    yield ('bsmkstr',
           flat('games/battlestar', 'mkstr.c', *[f + '.c' for f in bs]),
           ['cc -o mkstr mkstr.c'] +
           ['./mkstr - battle_strings xx %s.c' % f for f in bs], made)

    # awk's table of procedures
    names = ['awk.g.y', 'proc.c', 'token.c'] + sorted(
        f for f in os.listdir(os.path.join(TOP, 'bin/awk'))
        if f.endswith('.def') or f.endswith('.h'))
    yield ('awkproc', flat('bin/awk', *names),
           ['yacc -d awk.g.y', 'cp y.tab.h awk.h',
            'cc -I. -o proc proc.c token.c', './proc >proctab.c'],
           {'awk.h': 'user/build/gen/awk.d/awk.h',
            'proctab.c': 'user/build/gen/proctab.c'})

    # warp's star maps
    maps = range(8)
    yield ('sm', flat('games/warp', 'sm.c', 'config.h',
                      *['smp.%d' % n for n in maps]),
           ['cc -I. -o sm sm.c'] +
           ['./sm <smp.%d >smap.%d' % (n, n) for n in maps],
           dict(('smap.%d' % n, 'user/build/gamedata/smap.%d' % n)
                for n in maps))

    # the games' data files, by their own programs, which the host does
    # with gamedata.py instead
    yield ('strfile', flat('games/fortune', 'strfile.c', 'strfile.h', 'rnd.c',
                           'scene', 'obscene'),
           ['cp scene fortunes', 'echo "%-" >>fortunes',
            'cat obscene >>fortunes', 'cc -I. -o strfile strfile.c rnd.c',
            './strfile -s fortunes fortunes.dat'],
           {'fortunes.dat': 'user/build/gamedata/fortunes.dat'})
    yield ('initdeck', flat('games/monop', 'initdeck.c', 'deck.h',
                            'cards.inp'),
           ['cc -I. -o initdeck initdeck.c', './initdeck'],
           {'cards.pck': 'user/build/gamedata/cards.pck'})

    # the error messages, by mkerrlst
    yield ('errlst', {}, ['mkerrlst -o syserrlst'],
           {'syserrlst': 'user/build/root/etc/syserrlst'})

    # libc's system call stubs
    stubs = os.path.join(TOP, 'user/build/libc/gensys')
    yield ('mksys', {'mksys.sh': 'lib/libc/i286/sys/mksys.sh',
                     'syscall.h': 'include/syscall.h'},
           ['mkdir out', 'sh mksys.sh syscall.h out'],
           dict(('out/' + f, 'user/build/libc/gensys/' + f)
                for f in sorted(os.listdir(stubs)) if f.endswith('.s')))

    # the kernel's configured sources, and its version, which has the date
    # in it and is only looked at
    inputs = flat('sys', 'tools/mkconf.sh', 'tools/confread.sh',
                  'tools/newvers.sh', 'conf/I286', 'conf/param.c',
                  'conf/ioconf.c')
    gen = ['param.c', 'ioconf.c'] + ['%s.h' % d for d in
           'fd hd bk ingres pty sl tb ne loop ether imp hy'.split()]
    yield ('mkconf', inputs,
           ['sh tools/mkconf.sh conf/I286 conf gen',
            'sh tools/newvers.sh conf/I286 count vers.c'],
           dict(('gen/' + f, 'sys/build/gen/' + f) for f in gen))


# a further condition a helper's output must meet
ALSO = {'mkconf': "grep '(I286) #1: ' vers.c"}

# What is compared otherwise than byte for byte, as {name: commands}, each of
# which fails if the two differ; $E is the directory of what the host made.
# initdeck writes its two DECKs whole, and with them where in its memory it
# had their offsets (bytes 7, 8, 15 and 16, which monop overwrites);
# gamedata.py has zeros there.
COMPARE = {
    'initdeck': [
        'test `wc -c <cards.pck` -eq `wc -c <$E/cards.pck`',
        "test -z \"`cmp -l cards.pck $E/cards.pck | awk "
        "'$1 != 7 && $1 != 8 && $1 != 15 && $1 != 16'`\"",
    ],
}


def directories(at, names):
    """The proto's lines for at and what is above the names below it."""
    dirs = set([''])
    for n in names:
        parts = n.split('/')[:-1]
        dirs.update('/'.join(parts[:i + 1]) for i in range(len(parts)))
    return ['%s d 755 0 0' % (at + ('/' + d if d else ''))
            for d in sorted(dirs)]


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
        more, commands, written = BEFORE.get(name, ([], [], []))
        files = [s.split(':')[0] for s in sources if s not in written] + more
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
        run.extend(commands)
        for grammar, output in grammars:
            run.append('yacc %s; mv y.tab.c %s' % (grammar, output))
        run.append('cc %s -o %s %s' % (flags, name, ' '.join(
            s.split(':')[-1] for s in sources)))
        run.append('if cmp %s %s; then echo %s same; '
                   'else echo %s DIFFERS; fi' %
                   (name, installed, name, name))
        run.append('cd /; rm -r /tmp/%s' % name)
    add.append('/usr/src/expect d 755 0 0')
    names = []
    for name, inputs, commands, made in helpers():
        names.append(name)
        at, expect = '/usr/src/' + name, '/usr/src/expect/' + name
        for base, files in ((at, inputs), (expect, made)):
            add.extend(directories(base, files))
            add.extend('%s/%s f 644 0 0 %s' %
                       (base, f, os.path.join(TOP, source))
                       for f, source in sorted(files.items()))
        # the directories the commands copy into or write in
        subdirs = sorted(set(f.split('/')[0] for f in inputs if '/' in f))
        run.append('mkdir /tmp/%s; cd /tmp/%s' % (name, name))
        if name == 'mkstr':
            subdirs.append('x')
        for d in subdirs:
            run.append('mkdir ' + d)
        here = ['%s/%s' % (at, f) for f in sorted(inputs) if '/' not in f]
        if here:
            run.append('cp %s .' % ' '.join(here))
        for d in subdirs:
            if any(f.startswith(d + '/') for f in inputs):
                run.append('cp %s/%s/* %s' % (at, d, d))
        run.extend(commands)
        run.append('ok=same')
        if name in COMPARE:
            run.append('E=' + expect)
            run.extend('%s || ok=DIFFERS' % c for c in COMPARE[name])
        else:
            run.append('for f in %s; do cmp $f %s/$f || ok=DIFFERS; done' %
                       (' '.join(sorted(made)), expect))
        if name in ALSO:
            run.append('%s || ok=DIFFERS' % ALSO[name])
        run.append('echo %s $ok' % name)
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
    steps += [r'? %s same\n' % name for name in names]
    steps += [r'? scanner same\n', r'? built all\n# $', '> halt', '? halted']
    with open(os.path.join(out, 'session'), 'w') as f:
        f.write('\n'.join(steps) + '\n')


if __name__ == '__main__':
    main()
