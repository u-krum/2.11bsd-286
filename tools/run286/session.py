"""Boot the 286 kernel in QEMU, either for use or, with its console on a
serial line, to drive it from a script.

usage: session.py --image KERNEL --hda DISK [--fdb FLOPPY] [-t SECONDS]
                  [-k DIR] [-s SCRIPT] [--debug FILE]
       session.py --image KERNEL --hda DISK -i [--display KIND | --serial]
   with --net [--hostfwd tcp::HOSTPORT-:PORT] [--pcap FILE], a network
   with --pcjs, the machine is PCjs's PC AT (../pcjs/pc286.mjs) and not
   QEMU's: a script, or -i --serial, and no network

The kernel (B286EXE) is booted from a floppy that run286.py's loader
makes; DISK is the IDE disk holding the root file system, and FLOPPY, a
1.44MB image, goes in the second floppy drive.

-i is interactive.  The console is the system's own, its VGA screen and
keyboard, in the window QEMU opens, or as --display says (curses puts the
screen on this terminal; there Esc 2 is QEMU's monitor, whose quit leaves,
and Esc 1 the screen again).  With --serial the console is this terminal,
by way of the first serial port (QEMU's -serial mon:stdio); Ctrl-A x
leaves QEMU, Ctrl-A c its monitor.

Otherwise SCRIPT says what to type and what to wait for, one step a
line:

    ? REGEX     wait until the console's output matches REGEX, searching
                from the end of the last match
    > TEXT      type TEXT and a carriage return
    < TEXT      type TEXT alone
    ^ X         type control-X alone (^ D is end of file, ^ ? is DEL)
    ! NAME      have the caller do its part NAME (nettest.py)
    # ...       a comment

What the console printed is copied to stdout as it comes, with carriage
returns removed. The exit status is the kernel's (isa-debug-exit: 0 after
a clean halt), 1 if a wait timed out, or 124 if the whole run took more
than -t seconds (default 60). --debug keeps what the kernel wrote to
QEMU's debug console in FILE.
"""
import argparse
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run286  # noqa: E402


def qemu_cmd(img, hda, fdb, debug, net=False, forwards=(), pcap=None,
             screen=None):
    """screen is None for a machine with no display adapter, or the
    -display its VGA is shown with, "window" being QEMU's own choice."""
    if screen is None:
        shown = ["-display", "none"]
    else:
        shown = ["-vga", "std"]
        if screen != "window":
            shown += ["-display", screen]
        if screen != "none":
            shown += ["-monitor", "vc"]
    cmd = ["qemu-system-i386", "-nodefaults"] + shown + [
            # 16MB, all a 286 can address
            "-machine", "pc", "-m", "16", "-fda", img, "-boot", "a",
            "-no-reboot", "-device", "isa-debug-exit,iobase=0xf4,iosize=0x01",
            "-debugcon", "file:" + debug,
            "-drive", "file=%s,format=raw,if=ide" % os.path.abspath(hda)]
    if fdb:
        cmd += ["-drive", "file=%s,format=raw,if=floppy,index=1" %
                os.path.abspath(fdb)]
    if net:
        # the NE2000 the kernel drives (sys/ia16/if_ne.c), on QEMU's own
        # network: the guest is 10.0.2.15, the host 10.0.2.2, a name
        # server 10.0.2.3
        user = "user,id=n0" + "".join(",hostfwd=" + f for f in forwards)
        cmd += ["-netdev", user,
                "-device", "ne2k_isa,iobase=0x300,irq=9,netdev=n0"]
        if pcap:
            cmd += ["-object", "filter-dump,id=dump0,netdev=n0,file=" +
                    os.path.abspath(pcap)]
    return cmd


def pcjs_cmd(img, hda, fdb, debug):
    """PCjs's PC AT, its first serial port on stdin and stdout."""
    cmd = ["node", os.path.join(HERE, "..", "pcjs", "pc286.mjs"),
           "--floppy", img, "--hda", os.path.abspath(hda), "--debug", debug]
    if fdb:
        cmd += ["--fdb", os.path.abspath(fdb)]
    return cmd


def parse(path):
    steps = []
    for n, line in enumerate(open(path), 1):
        line = line.rstrip("\n")
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if line.startswith("! "):
            steps.append(("call", line[2:], n))
        elif line.startswith("? "):
            steps.append(("expect", re.compile(line[2:]), n))
        elif line.startswith("> "):
            steps.append(("send", line[2:], n))
        elif line == ">":
            steps.append(("send", "", n))
        elif line.startswith("< "):
            steps.append(("ctrl", line[2:], n))
        elif line == "^ ?":
            steps.append(("ctrl", "\177", n))
        elif line.startswith("^ ") and len(line) == 3:
            steps.append(("ctrl", chr(ord(line[2].upper()) & 0x1f), n))
        else:
            sys.exit("session: %s:%d: not ? or >" % (path, n))
    return steps


class Console:
    def __init__(self, proc, deadline):
        self.p = proc
        self.deadline = deadline
        self.buf = ""
        self.pos = 0

    def pump(self, wait):
        """Read what there is, waiting up to wait seconds; False at EOF."""
        r, _, _ = select.select([self.p.stdout], [], [], wait)
        if not r:
            return True
        data = os.read(self.p.stdout.fileno(), 4096)
        if not data:
            return False
        text = data.decode("latin-1").replace("\r", "")
        sys.stdout.write(text)
        sys.stdout.flush()
        self.buf += text
        return True

    def expect(self, rx, timeout):
        end = min(time.time() + timeout, self.deadline)
        while True:
            m = rx.search(self.buf, self.pos)
            if m:
                self.pos = m.end()
                return True
            left = end - time.time()
            if left <= 0 or not self.pump(min(left, 0.5)):
                m = rx.search(self.buf, self.pos)
                if m:
                    self.pos = m.end()
                    return True
                return False

    def send(self, text, cr=True):
        # a character at a time, as a person types: the console's line
        # discipline echoes each one
        for c in text + ("\r" if cr else ""):
            self.p.stdin.write(c.encode("latin-1"))
            self.p.stdin.flush()
            time.sleep(0.002)
            self.pump(0)


def scripted(cmd, steps, total, step_timeout, calls={},
             serial=("-serial", "stdio"), errors=subprocess.DEVNULL):
    """serial is what is added to cmd to put the console on its stdin and
    stdout, and errors where its stderr goes."""
    deadline = time.time() + total
    p = subprocess.Popen(cmd + list(serial), stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=errors)
    con = Console(p, deadline)
    status = 0
    try:
        for kind, arg, n in steps:
            if kind == "call":
                # the console must go on being read meanwhile, or the
                # emulator waits for it to be
                part = threading.Thread(target=calls[arg], daemon=True)
                part.start()
                while part.is_alive() and time.time() < deadline:
                    if not con.pump(0.1):
                        break
            elif kind == "send":
                con.send(arg)
            elif kind == "ctrl":
                con.send(arg, cr=False)
            elif not con.expect(arg, step_timeout):
                sys.stdout.write("\nsession: line %d: timed out waiting "
                                 "for /%s/\n" % (n, arg.pattern))
                status = 1
                break
        if status == 0:
            # the script has run: let the system finish, halting
            while time.time() < deadline and p.poll() is None:
                if not con.pump(0.2):
                    break
            try:
                p.wait(timeout=max(1, deadline - time.time()))
            except subprocess.TimeoutExpired:
                pass
            if p.poll() is None:
                sys.stdout.write("\nsession: timed out\n")
                return 124
            rc = p.returncode
            if rc % 2 == 0:
                sys.stdout.write("\nsession: qemu exited %d\n" % rc)
                return 125
            return rc >> 1
        return status
    finally:
        if p.poll() is None:
            # PCjs puts its disks in their files when asked to leave
            p.terminate()
            try:
                p.wait(timeout=20)
            except subprocess.TimeoutExpired:
                p.kill()
        p.wait()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--hda", required=True)
    ap.add_argument("--fdb")
    ap.add_argument("-t", type=float, default=60)
    ap.add_argument("-w", type=float, default=30,
                    help="seconds a single wait may take")
    ap.add_argument("-k")
    ap.add_argument("-s")
    ap.add_argument("-i", action="store_true")
    ap.add_argument("--serial", action="store_true",
                    help="with -i, the console on this terminal")
    ap.add_argument("--display", default="window",
                    help="with -i, how QEMU shows the screen: curses, ...")
    ap.add_argument("--debug")
    ap.add_argument("--net", action="store_true",
                    help="give it a network card")
    ap.add_argument("--hostfwd", action="append", default=[],
                    help="tcp::2323-:23, a host port to one of its own")
    ap.add_argument("--pcap", help="write the packets to this file")
    ap.add_argument("--pcjs", action="store_true",
                    help="run on PCjs rather than QEMU")
    a = ap.parse_args()
    if a.i == bool(a.s):
        ap.error("one of -i and -s")
    if a.pcjs and ((a.i and not a.serial) or a.net or a.hostfwd or a.pcap):
        ap.error("--pcjs takes -s or -i --serial, and no network")
    work = a.k or tempfile.mkdtemp(prefix="session.")
    os.makedirs(work, exist_ok=True)
    try:
        serial = bool(a.s) or a.serial
        img = run286.build_image(os.path.abspath(a.image), work,
                                 serial=serial)
        debug = os.path.abspath(a.debug) if a.debug else \
            os.path.join(work, "debug.txt")
        if a.pcjs:
            cmd = pcjs_cmd(img, a.hda, a.fdb, debug)
            if a.i:
                rc = subprocess.call(cmd)
                return rc >> 1 if rc % 2 else rc
            return scripted(cmd, parse(a.s), a.t, a.w, serial=(),
                            errors=None)
        cmd = qemu_cmd(img, a.hda, a.fdb, debug, a.net or bool(a.hostfwd),
                       a.hostfwd, a.pcap,
                       None if serial else a.display)
        if a.i and serial:
            print("session: Ctrl-A x leaves QEMU", file=sys.stderr)
            return subprocess.call(cmd + ["-serial", "mon:stdio"])
        if a.i:
            # 2*code+1 from isa-debug-exit, as in scripted()
            rc = subprocess.call(cmd)
            return rc >> 1 if rc % 2 else rc
        return scripted(cmd, parse(a.s), a.t, a.w)
    finally:
        if not a.k:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
