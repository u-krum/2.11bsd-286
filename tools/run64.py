#!/usr/bin/env python3
"""run64.py - boot the amd64 kernel multiuser to a shell on serial.

Drives QEMU's serial port over a unix socket: waits for getty's
login prompt, logs in as root (empty password), runs commands in
the shell, and checks the transcript for the default probes.
Exit status 0 iff the shell answered both default probes.
"""
import os
import re
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ISO = os.path.join(ROOT, "sys/build64/kernel64.iso")
DISK = os.path.join(ROOT, "sys/build64/hd64.raw")
SOCK = "/tmp/run64-ser.sock"


def ensure_built():
    subprocess.run(
        ["make", "-C", os.path.join(ROOT, "sys"), "-f", "Makefile64",
         "build64/kernel64.iso", "build64/hd64.raw"],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )


def boot():
    if os.path.exists(SOCK):
        os.unlink(SOCK)
    proc = subprocess.Popen(
        [
            "qemu-system-x86_64", "-machine", "q35", "-m", "512M",
            "-boot", "d", "-cdrom", ISO,
            "-device", "ahci,id=sata0",
            "-drive", "if=none,id=drv,format=raw,file=" + DISK,
            "-device", "ide-hd,drive=drv,bus=sata0.0",
            "-display", "none",
            "-serial", "unix:%s,server,nowait" % SOCK,
        ],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    for _ in range(100):
        if os.path.exists(SOCK):
            break
        time.sleep(0.2)
    s = socket.socket(socket.AF_UNIX)
    for _ in range(50):
        try:
            s.connect(SOCK)
            break
        except (FileNotFoundError, ConnectionRefusedError):
            time.sleep(0.2)
    else:
        raise RuntimeError("serial socket never appeared")
    s.settimeout(0.5)
    return proc, s


class Console:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""

    def pump(self, seconds):
        end = time.time() + seconds
        while time.time() < end:
            try:
                data = self.sock.recv(4096)
                if data:
                    self.buf += data
            except socket.timeout:
                pass

    def wait_for(self, pattern, timeout=30):
        end = time.time() + timeout
        rx = re.compile(pattern.encode())
        while time.time() < end:
            if rx.search(self.buf):
                return True
            self.pump(1)
        return False

    def send(self, line):
        self.sock.sendall(line.encode())

    def text(self):
        return self.buf.decode("utf-8", "replace")


def main():
    cmds = sys.argv[1:] or ["WAIT:login:", "root", "", "echo hello-amd64",
        "x=amd64; echo val=$x", "ls /", "who"]
    ensure_built()
    proc, sock = boot()
    try:
        con = Console(sock)
        scripted = cmds and (cmds[0].startswith("WAIT:") or "^D" in cmds)
        if not scripted:
            # Real init/getty/login: log in as root (empty password in
            # user/amd64/passwd) before running the caller's commands.
            ok = con.wait_for(r"login:", 120)
            print("login prompt:", "ok" if ok else "MISSING")
            con.pump(1)
            con.send("root\n"); con.pump(4)
            con.send("\n"); con.pump(4)
            ok = con.wait_for(r"(^|\n)# ", 30) and ok
            print("shell prompt (#):", "ok" if ok else "MISSING")
        for c in cmds:
            if c.startswith("WAIT:"):
                con.wait_for(c[5:], 120)
                con.pump(1)  # let the reader settle (getty flushes on SETP)
                continue
            if c == "^D":
                con.send("\x04")
            elif c == "^C":
                con.send("\x03")
            else:
                con.send(c + "\n")
            con.pump(4)
        con.pump(6)
        out = con.text()
        print("--- transcript ---")
        print(out)
        print("--- end ---")
        good = "hello-amd64" in out and "val=amd64" in out
        print("SHELL PASS" if good else "SHELL FAIL")
        return 0 if good else 1
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except Exception:
            proc.kill()


if __name__ == "__main__":
    sys.exit(main())
