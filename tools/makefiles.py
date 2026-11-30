#!/usr/bin/env python3
"""The Makefile test: 2.11BSD's own Makefiles, run by the 286's make, build
the programs and the libraries.

usage: makefiles.py --image KERNEL --hda DISK OUTDIR [UNIT...]

Serves the working tree as selfbuild.py does, boots DISK with a network card
and gets the tree with getsrc.  Then several machines at once, each with a
copy of that disk, go through the directories: in each, `make -k` (in the
directories of many programs, `make -k NAME` for one), after which every
program user/Makefile builds from there must be an executable identical to
the one on the root, and each of LIBRARIES' must have the host's members,
byte for byte.  KNOWN lists the programs that do not build yet.
OUTDIR/UNIT.log keeps what each printed.  Nothing leaves this machine.
"""
import argparse
import functools
import http.server
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(TOP, 'tools'), os.path.join(TOP, 'tools/run286')]
import run286  # noqa: E402
import selfbuild  # noqa: E402
import session  # noqa: E402

SRC = '/usr/src/' + selfbuild.TREE
# what does not build or compare yet (docs/TODO.md, 6.4)
KNOWN_MISSING = set()
KNOWN_DIFFERING = {'hack'}
# a program a Makefile leaves under another name, for its install to rename
BUILT_AS = {'ex': 'a.out', 'mille': 'a.out', 'ntalkd': 'talkd',
            'install': 'xinstall'}
# Programs whose first source does not name their upstream Makefile's
# directory.  They are still part of the comparison.
PROGRAM_DIRECTORY = {'awk': 'bin/awk', 'ex': 'ucb/ex', 'egrep': 'usr.bin',
                     'expr': 'bin', 'ranlib': 'usr.bin/ranlib'}
# A directory is given up when it says nothing for QUIET seconds, or has run
# for UNIT_SECONDS.  Most take a few seconds; with several machines at once
# the host may run one of them many times slower than the rest.
QUIET = 60
UNIT_SECONDS = 400
MACHINES = 6
# the libraries: {directory: (what make leaves there, the installed one, which
# cc286 built on the host)}.  Each member must be the same.
LIBRARIES = {
    'lib/libc': ('libc.a', '/lib/libc.a'),
    'usr.lib/libcurses': ('libcurses', '/usr/lib/libcurses.a'),
    'usr.lib/liberrlst': ('liberrlst.a', '/usr/lib/liberrlst.a'),
    'usr.lib/libln': ('libln.a', '/usr/lib/libl.a'),
    'usr.lib/libom': ('libom.a', '/usr/lib/libm.a'),
    'usr.lib/libtermlib': ('termcap.a', '/usr/lib/libtermcap.a'),
    'usr.lib/libutil': ('libutil.a', '/usr/lib/libutil.a'),
}


# Members known to differ (docs/TODO.md, 6.5): the 286's atof() is a unit in
# the last place off for some of libm's long constants, so its c0 compiles
# them differently.
KNOWN_MEMBERS = {
    'usr.lib/libom': set('atan erf exp gamma j0 j1 jn log sin sinh tan'.split()),
}


def compare_library(m, name, directory):
    """What differs between the library made in directory and the host's."""
    built, installed = LIBRARIES[directory]
    at = '/tmp/' + name
    m.run('mkdir %s %s/b %s/h' % (at, at, at))
    m.run('cd %s/b && ar x %s/%s/%s; cd %s/h && ar x %s' %
          (at, SRC, directory, built, at, installed), wait=60)
    m.run('echo >../b/__.SYMDEF; cp ../b/__.SYMDEF .')   # not a member
    begun = m.console.pos
    m.run('n=0; for f in *; do cmp $f ../b/$f >/dev/null 2>&1 || '
          '{ echo differs $f; n=`expr $n + 1`; }; done', wait=60)
    differing = set(re.findall(r'\ndiffers +(\S+)\.o', m.console.buf[begun:]))
    start = m.console.pos
    m.run('echo @@lib $n `ls | wc -l` `ls ../b | wc -l`',
          r'\n@@lib +\d+ +\d+ +\d+ *\n# $')
    n, host, made = re.findall(r'\n@@lib +(\d+) +(\d+) +(\d+)',
                               m.console.buf[start:])[-1]
    if directory == 'lib/libc':
        m.run('cmp %s/lib/libc/i286/csu/crt0.o /lib/crt0.o && echo @@crt0' %
              SRC, r'\n@@crt0\n# $')
        # and ld takes the archive as make's ar left it, in its order
        m.run('cd %s; cc -c %s/user/hello.c' % (at, SRC), wait=30)
        m.run('ld -f aout -o p %s/lib/libc/i286/csu/crt0.o hello.o '
              '%s/lib/libc/libc.a' % (SRC, SRC), wait=60)
        # what it prints says it ran: its status is not its own
        m.run('./p', r'\nhello: 700000 is 700 thousand\n# $')
    unexpected = differing - KNOWN_MEMBERS.get(directory, set())
    if (int(n) != len(differing) or unexpected or host != made or
            host == '0'):
        return ['%s of %s members differ (%s made): %s' %
                (n, host, made, ' '.join(sorted(unexpected)))]
    return []


def compare_programs(m, programs):
    """Program names whose upstream-Makefile build differs from the root."""
    differing = []
    for name, installed in programs:
        built = BUILT_AS.get(name, name)
        start = m.console.pos
        m.run('cmp %s %s >/dev/null 2>&1 && echo @@same %s || '
              'echo @@differs %s' % (built, installed, name, name),
              r'\n@@(same|differs) %s\n# $' % re.escape(name))
        if re.search(r'\n@@differs %s\n' % re.escape(name),
                     m.console.buf[start:m.console.pos]):
            differing.append(name)
            m.run('cmp -l %s %s 2>&1 | sed -n "1,12p"; size %s %s' %
                  (built, installed, built, installed))
    return differing


class Machine:
    def __init__(self, image, disk, net=False):
        self.work = tempfile.mkdtemp(prefix='makefiles.')
        boot = run286.build_image(os.path.abspath(image), self.work,
                                  serial=True)
        cmd = session.qemu_cmd(boot, disk, None,
                               os.path.join(self.work, 'debug'), net)
        self.proc = subprocess.Popen(cmd + ['-serial', 'stdio'],
                                     stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL)
        self.console = session.Console(self.proc, time.time() + 1800)
        self.need(r'\n# $', 30)

    def need(self, rx, wait):
        if not self.console.expect(re.compile(rx), wait):
            raise TimeoutError(rx)

    def run(self, text, rx=r'\n# $', wait=20):
        self.console.send(text)
        self.need(rx, wait)

    def work_through(self, text, rx):
        """run() for what takes as long as it keeps printing."""
        self.console.send(text)
        end = time.time() + UNIT_SECONDS
        pattern = re.compile(rx)
        heard, length = time.time(), 0
        while not self.console.expect(pattern, 2):
            if len(self.console.buf) != length:
                heard, length = time.time(), len(self.console.buf)
            if time.time() - heard > QUIET or time.time() > end:
                raise TimeoutError(rx)

    def close(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        shutil.rmtree(self.work, ignore_errors=True)


def get_sources(image, disk, out):
    """The tree, onto disk, by way of getsrc."""
    www = os.path.join(out, 'www')
    os.makedirs(www, exist_ok=True)
    selfbuild.tree_zip(os.path.join(www, 'src.zip'))
    server = http.server.ThreadingHTTPServer(
        ('127.0.0.1', 0),
        functools.partial(selfbuild.Quiet, directory=www))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    m = Machine(image, disk, True)
    m.console.send('\x04', cr=False)            # multi-user, for the network
    m.need('login: $', 30)
    m.run('root')
    m.run('getsrc http://10.0.2.2:%d/src.zip && echo got it' %
          server.server_address[1], r'\ngot it\n# $', 60)
    m.console.send('halt')
    m.need('halted', 30)
    m.proc.wait(timeout=20)
    m.close()
    server.shutdown()


def programs():
    """{directory: (program, installed path) from its upstream Makefile}"""
    text = ''.join(open(os.path.join(TOP, f)).read()
                   for f in ('user/Makefile', 'user/games.mk'))
    found = {}
    for name, destination, sources in re.findall(
            r'(?<![\w.$(])([a-zA-Z0-9_.\[\]-]+):((?:bin|sbin|lib|usr/[\w/]+)):'
            r'([^\s\\:]+)', text):
        first = sources.split(',')[0]
        directory = PROGRAM_DIRECTORY.get(name)
        if not directory and not first.startswith('user/'):
            directory = os.path.dirname(first)
        if directory:
            found.setdefault(directory, []).append(
                (name, '/' + destination + '/' + name))
    return found


def units():
    """(unit's name, directory, make's target, programs expected)"""
    progs = programs()
    found = [('lib_libc', 'lib/libc', '', [])]
    for top in ('bin', 'sbin', 'ucb', 'usr.bin', 'usr.sbin', 'libexec',
                'games', 'usr.lib'):
        for sub in sorted(os.listdir(os.path.join(TOP, top))):
            d = top + '/' + sub
            if os.path.exists(os.path.join(TOP, d, 'Makefile')):
                found.append((d.replace('/', '_'), d, '', progs.get(d, [])))
        if os.path.exists(os.path.join(TOP, top, 'Makefile')):
            for n, installed in progs.get(top, []):
                found.append((top + '-' + n, top, n, [(n, installed)]))
    return found


def worker(k, a, todo, failed, lock):
    disk = os.path.join(a.out, 'machine%d.raw' % k)
    m = None
    while True:
        try:
            name, directory, target, progs = todo.get_nowait()
        except queue.Empty:
            break
        if m is None:
            shutil.copy(os.path.join(a.out, 'source.raw'), disk)
            m = Machine(a.image, disk)
        start, began = m.console.pos, time.time()
        missing, differing, hung = [], [], False
        try:
            m.run('cd %s/%s' % (SRC, directory))
            m.work_through('make -k %s </dev/null 2>&1; echo @@made $?' %
                           target, r'\n@@made \d+\n# $')
            for p, _ in progs:
                m.run('size %s >/dev/null 2>&1 && echo @@yes || echo @@no' %
                      BUILT_AS.get(p, p), r'\n@@(yes|no)\n# $')
                if m.console.buf[:m.console.pos].rstrip(' #\n').endswith('no'):
                    missing.append(p)
            differing = compare_programs(
                m, [(p, path) for p, path in progs if p not in missing])
            if directory in LIBRARIES:
                missing += compare_library(m, name, directory)
        except TimeoutError:
            missing = [p for p, _ in progs] or [name]
            differing, hung = [], True
        with open(os.path.join(a.out, name + '.log'), 'w') as f:
            f.write(m.console.buf[start:])
        unexpected = [p for p in missing if p not in KNOWN_MISSING]
        unexpected += [p for p in differing if p not in KNOWN_DIFFERING]
        with lock:
            if hung or unexpected:
                failed.append(name)
            problems = []
            if missing:
                problems.append('missing: ' + ' '.join(missing))
            if differing:
                problems.append('different: ' + ' '.join(differing))
            print('%-28s %3.0fs %s%s' % (
                name, time.time() - began, 'HUNG ' if hung else '',
                ' '.join(problems) if problems else 'ok'),
                flush=True)
        if hung:
            m.close()
            m = None
    if m:
        m.close()
    if os.path.exists(disk):
        os.remove(disk)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', required=True)
    ap.add_argument('--hda', required=True)
    ap.add_argument('out')
    ap.add_argument('unit', nargs='*')
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    os.makedirs(a.out, exist_ok=True)
    source = os.path.join(a.out, 'source.raw')
    shutil.copy(a.hda, source)
    # the machines' consoles are for the logs, not the terminal
    screen, sys.stdout = sys.stdout, open(os.devnull, 'w')
    get_sources(a.image, source, a.out)
    todo = queue.Queue()
    chosen = [u for u in units() if not a.unit or u[0] in a.unit]
    for u in chosen:
        todo.put(u)
    failed, lock = [], threading.Lock()
    # print() below goes to the real terminal; Console writes to sys.stdout
    global print
    real = print
    print = functools.partial(real, file=screen)
    threads = [threading.Thread(target=worker,
                                args=(k, a, todo, failed, lock))
               for k in range(min(MACHINES, os.cpu_count() or 1, len(chosen)))]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    os.remove(source)
    print('%d directories and programs, %d failed%s' %
          (len(chosen), len(failed),
           ': ' + ' '.join(sorted(failed)) if failed else ''))
    return 1 if failed or not chosen else 0


if __name__ == '__main__':
    sys.exit(main())
