#!/usr/bin/env python3
"""The Makefile test: 2.11BSD's own Makefiles, run by the 286's make, build
the programs.

usage: makefiles.py --image KERNEL --hda DISK OUTDIR [UNIT...]

Serves the working tree as selfbuild.py does, boots DISK with a network card
and gets the tree with getsrc.  Then several machines at once, each with a
copy of that disk, go through the directories: in each, `make -k` (in the
directories of many programs, `make -k NAME` for one), after which every
program user/Makefile builds from there must be an executable.  KNOWN lists
those that do not build yet.  OUTDIR/UNIT.log keeps what each printed.
Nothing leaves this machine.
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
# what does not build yet (docs/TODO.md, 6.4)
KNOWN = {'hack'}
# a program a Makefile leaves under another name, for its install to rename
BUILT_AS = {'ex': 'a.out', 'mille': 'a.out', 'ntalkd': 'talkd',
            'install': 'xinstall'}
# A directory is given up when it says nothing for QUIET seconds, or has run
# for UNIT_SECONDS.  Most take a few seconds; with several machines at once
# the host may run one of them many times slower than the rest.
QUIET = 60
UNIT_SECONDS = 400
MACHINES = 6


class Machine:
    def __init__(self, image, disk, net=False):
        self.work = tempfile.mkdtemp(prefix='makefiles.')
        boot = run286.build_image(os.path.abspath(image), self.work)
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
    """{directory: the programs user/Makefile builds from sources there}"""
    text = ''.join(open(os.path.join(TOP, f)).read()
                   for f in ('user/Makefile', 'user/games.mk'))
    found = {}
    for name, _, sources in re.findall(
            r'(?<![\w.$(])([a-zA-Z0-9_.\[\]-]+):((?:bin|sbin|lib|usr/[\w/]+)):'
            r'([^\s\\:]+)', text):
        first = sources.split(',')[0]
        if not first.startswith('user/'):
            found.setdefault(os.path.dirname(first), []).append(name)
    return found


def units():
    """(unit's name, directory, make's target, programs expected)"""
    progs = programs()
    found = []
    for top in ('bin', 'sbin', 'ucb', 'usr.bin', 'usr.sbin', 'libexec',
                'games', 'usr.lib'):
        for sub in sorted(os.listdir(os.path.join(TOP, top))):
            d = top + '/' + sub
            if os.path.exists(os.path.join(TOP, d, 'Makefile')):
                found.append((d.replace('/', '_'), d, '', progs.get(d, [])))
        if os.path.exists(os.path.join(TOP, top, 'Makefile')):
            for n in progs.get(top, []):
                found.append((top + '-' + n, top, n, [n]))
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
        missing, hung = [], False
        try:
            m.run('cd %s/%s' % (SRC, directory))
            m.work_through('make -k %s </dev/null 2>&1; echo @@made $?' %
                           target, r'\n@@made \d+\n# $')
            for p in progs:
                m.run('size %s >/dev/null 2>&1 && echo @@yes || echo @@no' %
                      BUILT_AS.get(p, p), r'\n@@(yes|no)\n# $')
                if m.console.buf[:m.console.pos].rstrip(' #\n').endswith('no'):
                    missing.append(p)
        except TimeoutError:
            missing, hung = progs or [name], True
        with open(os.path.join(a.out, name + '.log'), 'w') as f:
            f.write(m.console.buf[start:])
        unexpected = [p for p in missing if p not in KNOWN]
        with lock:
            if hung or unexpected:
                failed.append(name)
            print('%-28s %3.0fs %s%s' % (
                name, time.time() - began, 'HUNG ' if hung else '',
                'missing: ' + ' '.join(missing) if missing else 'ok'),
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
