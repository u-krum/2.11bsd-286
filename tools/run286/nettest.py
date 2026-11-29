#!/usr/bin/env python3
"""The network test: boot the system with a network card and play the
host's part in the session.

usage: nettest.py --image KERNEL --hda DISK -s SCRIPT

SCRIPT is session.py's.  @ECHO@ in it becomes the port of an echo server
run here, which the guest reaches at 10.0.2.2, and @UDP@ that of one for
datagrams.  Ports here are
forwarded to the guest's telnet, ftp and datagram echo servers, and once
the console has printed "ready-for-the-host" at the start of a line, the
echo server is flooded, and must answer afterwards, and the others are
connected to and must greet.  Everything stays on this machine: QEMU's user network,
and sockets on 127.0.0.1.

The exit status is 0 if the session ran to a clean halt and both servers
answered.
"""
import argparse
import io
import os
import socket
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run286  # noqa: E402
import session  # noqa: E402


def echo_server():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    s.listen(4)

    def serve(c):
        with c:
            while True:
                data = c.recv(4096)
                if not data:
                    return
                c.sendall(data)

    def accept():
        while True:
            c, _ = s.accept()
            threading.Thread(target=serve, args=(c,), daemon=True).start()

    threading.Thread(target=accept, daemon=True).start()
    return s.getsockname()[1]


def udp_echo_server():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(('127.0.0.1', 0))

    def serve():
        while True:
            data, who = s.recvfrom(65536)
            s.sendto(data, who)

    threading.Thread(target=serve, daemon=True).start()
    return s.getsockname()[1]


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def greeting(port, want, telnet=False, echo=True, timeout=15):
    """What the server at port says, up to want. For telnet, with echo the
    options are answered as a terminal would, letting the server echo and
    suppress go-ahead; without, all are refused, which has telnetd change
    the pty's modes while login is writing its prompt."""
    got = b''
    end = time.time() + timeout
    with socket.create_connection(('127.0.0.1', port), timeout=5) as c:
        c.settimeout(2)
        while want not in got and time.time() < end:
            try:
                data = c.recv(512)
            except socket.timeout:
                continue
            if not data:
                break
            i = 0
            while telnet and i < len(data):
                if data[i] == 255 and i + 2 < len(data):
                    verb, option = data[i + 1], data[i + 2]
                    if verb == 253:             # DO: WONT
                        c.sendall(bytes((255, 252, option)))
                    elif verb == 251:           # WILL: DO echo, SGA
                        answer = 253 if echo and option in (1, 3) else 254
                        c.sendall(bytes((255, answer, option)))
                    i += 3
                else:
                    got += data[i:i + 1]
                    i += 1
            if not telnet:
                got += data
    return got


def flood(port, packets=3000, timeout=30):
    """Datagrams to the guest's echo port as fast as they go, long and
    short, and then one that must come back: the card's driver and the
    mbufs came through."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        for i in range(packets):
            s.sendto(b'x' * (1400 if i % 3 else 20), ('127.0.0.1', port))
        end = time.time() + timeout
        s.settimeout(1)
        n = 0
        while time.time() < end:
            n += 1
            probe = b'after the flood %d' % n
            s.sendto(probe, ('127.0.0.1', port))
            try:
                while s.recv(2048) != probe:
                    pass
                return True
            except socket.timeout:
                pass
    return 'no echo after the flood'


class Tee(io.TextIOBase):
    """The console's output, passed on and watched."""

    def __init__(self, out, ready):
        self.out, self.ready, self.seen = out, ready, ''

    def write(self, text):
        self.seen = (self.seen + text)[-200:]
        if '\nready-for-the-host' in self.seen:
            self.ready.set()
        return self.out.write(text)

    def flush(self):
        self.out.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', required=True)
    ap.add_argument('--hda', required=True)
    ap.add_argument('-s', required=True)
    a = ap.parse_args()
    echo = echo_server()
    udp = udp_echo_server()
    telnet, ftp, echo7 = free_port(), free_port(), free_port()
    ready = threading.Event()
    results = {}

    # the refusing client again and again: the prompt it could lose was
    # lost now and then
    tries = [('telnet', telnet, b'login:', True, True)]
    tries += [('telnet, echo refused %d' % n, telnet, b'login:', True, False)
              for n in range(1, 7)]
    tries += [('ftp', ftp, b'FTP server', False, False)]

    def connect_in():
        if not ready.wait(300):
            return
        try:
            results['flood'] = flood(echo7)
        except OSError as e:
            results['flood'] = str(e)
        for name, port, want, is_telnet, echo in tries:
            try:
                got = greeting(port, want, is_telnet, echo)
                results[name] = want in got or repr(got)
            except OSError as e:
                results[name] = str(e)

    thread = threading.Thread(target=connect_in, daemon=True)
    thread.start()
    with tempfile.TemporaryDirectory(prefix='nettest.') as work:
        script = os.path.join(work, 'script')
        with open(a.s) as f, open(script, 'w') as g:
            g.write(f.read().replace('@ECHO@', str(echo))
                    .replace('@UDP@', str(udp)))
        image = run286.build_image(os.path.abspath(a.image), work)
        cmd = session.qemu_cmd(
            image, a.hda, None, os.path.join(work, 'debug'), True,
            ['tcp:127.0.0.1:%d-:23' % telnet, 'tcp:127.0.0.1:%d-:21' % ftp,
             'udp:127.0.0.1:%d-:7' % echo7])
        out = sys.stdout
        sys.stdout = Tee(out, ready)
        try:
            status = session.scripted(cmd, session.parse(script), 400, 60)
        finally:
            sys.stdout = out
    thread.join(30)
    for name in ['flood'] + [t[0] for t in tries]:
        got = results.get(name, 'not tried')
        print('\nnettest.py: the host to %s: %s' %
              (name, 'ok' if got is True else 'FAILED, ' + got))
        if got is not True:
            status = status or 1
    return status


if __name__ == '__main__':
    sys.exit(main())
