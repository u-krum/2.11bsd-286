"""Drive a SIMH simulator through a pseudo-terminal, expect-style.

The simulated console is SIMH's stdin/stdout, so running it under a pty
and matching on its output is enough to script an install or a session.
Everything the simulator prints is copied to a transcript file.
"""
import os
import pty
import re
import select
import signal
import sys
import time


class Timeout(Exception):
    pass


class Sim:
    def __init__(self, argv, cwd, transcript, echo=False):
        self.transcript = open(transcript, "wb")
        self.echo = echo
        self.buf = b""
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.chdir(cwd)
            os.execvp(argv[0], argv)

    def _read(self, timeout):
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r:
            return False
        try:
            data = os.read(self.fd, 4096)
        except OSError:
            raise EOFError("simulator exited")
        if not data:
            raise EOFError("simulator exited")
        self.transcript.write(data)
        self.transcript.flush()
        if self.echo:
            sys.stdout.buffer.write(data)
            sys.stdout.flush()
        # 2.11BSD pads newlines with NUL/DEL for slow terminals; match on
        # the text without padding or carriage returns
        self.buf += data.translate(None, b"\0\177\r")
        return True

    def expect(self, pattern, timeout=60):
        """Wait for regex pattern (str); return the match, consuming through it."""
        rx = re.compile(pattern.encode() if isinstance(pattern, str) else pattern)
        deadline = time.time() + timeout
        while True:
            m = rx.search(self.buf)
            if m:
                self.last_before = self.buf[:m.start()].decode("latin-1")
                self.buf = self.buf[m.end():]
                return m
            left = deadline - time.time()
            if left <= 0:
                tail = self.buf[-600:].decode("latin-1")
                raise Timeout(f"waiting for {pattern!r}; last output:\n{tail}")
            self._read(left)

    def send(self, text, slow=False):
        """Type text.  The simulated console takes characters at serial
        speed, so long lines are fed a character at a time when slow."""
        data = text.encode()
        if slow:
            for b in data:
                os.write(self.fd, bytes([b]))
                time.sleep(0.01)
        else:
            os.write(self.fd, data)

    def line(self, text):
        self.send(text + "\r", slow=True)

    def drain(self, seconds):
        end = time.time() + seconds
        while time.time() < end:
            self._read(end - time.time())
        out, self.buf = self.buf, b""
        return out.decode("latin-1")

    def close(self):
        try:
            os.kill(self.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        os.waitpid(self.pid, 0)
        self.transcript.close()
