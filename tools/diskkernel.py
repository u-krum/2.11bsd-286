#!/usr/bin/env python3
"""diskkernel.py - keep a disk's /unix the kernel that is booted.

usage: diskkernel.py --check KERNEL DISK
       diskkernel.py --install KERNEL DISK

The system is booted from a floppy made of the kernel just built, but a disk
keeps the /unix it was made with, and ps, w, netstat and dmesg find the
kernel's variables by /unix's symbols: with another kernel's they read the
wrong places ("ps: not enough memory for saving info").

--check says so if DISK's /unix is not KERNEL; it only reads.  --install
makes it KERNEL, changing nothing else but ps's list of the symbols
(/var/run/psdatabase): it boots KERNEL on DISK with the file on the second
floppy drive, copies it with the system's own tar and mv, runs "ps -U" and
halts.  The disk must not be in use, and should have been left by halt.
"""
import argparse
import io
import os
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "run286"))
import run286  # noqa: E402
import session  # noqa: E402

# the file system in partition a, at the disk's start, as mkfs211.py has it
BSIZE = 1024
INOPB = 16
NDADDR = 4
NINDIR = BSIZE // 4
ROOTINO = 2
IFMT = 0o170000
IFREG = 0o100000
FLOPPY = 1474560

STEPS = r"""? \n# $
> umask 22; cd /tmp && rm -f unix && tar xf /dev/rfd1a && mv unix /unix && echo moved
? \nmoved\n# $
> ps -U && ps > /dev/null && echo listed
? \nlisted\n# $
> halt
? halted
"""


class Disk:
    def __init__(self, f):
        self.f = f

    def block(self, n):
        self.f.seek(n * BSIZE)
        return self.f.read(BSIZE)

    def indirect(self, n, depth):
        """The data blocks that indirect block n names."""
        if n == 0:
            return [0] * NINDIR ** depth
        found = []
        for b in struct.unpack("<%dI" % NINDIR, self.block(n)):
            found += [b] if depth == 1 else self.indirect(b, depth - 1)
        return found

    def contents(self, ino):
        """The mode and the contents of inode ino."""
        d = self.block(2 + (ino - 1) // INOPB)[(ino - 1) % INOPB * 64:][:64]
        mode, size = struct.unpack("<H6xI", d[:12])
        addr = struct.unpack("<7I", d[12:40])
        count = (size + BSIZE - 1) // BSIZE
        blocks = list(addr[:NDADDR])
        for depth in (1, 2):
            if len(blocks) < count:
                blocks += self.indirect(addr[NDADDR + depth - 1], depth)
        data = b"".join(self.block(b) if b else bytes(BSIZE)
                        for b in blocks[:count])
        return mode, data[:size]

    def root_file(self, name):
        """What /name holds, or None if it is no file."""
        directory = self.contents(ROOTINO)[1]
        at = 0
        while at + 6 <= len(directory):
            ino, reclen, namlen = struct.unpack_from("<HHH", directory, at)
            if reclen == 0:
                break
            if ino and directory[at + 6:at + 6 + namlen] == name:
                mode, data = self.contents(ino)
                return data if mode & IFMT == IFREG else None
            at += reclen
        return None


def matches(kernel, disk):
    with open(kernel, "rb") as k, open(disk, "rb") as f:
        return Disk(f).root_file(b"unix") == k.read()


def in_use(disk):
    """Whether a process has the disk open, as far as lsof can say."""
    if not shutil.which("lsof"):
        return False
    return subprocess.run(["lsof", "-t", "--", disk],
                          capture_output=True).stdout.strip() != b""


def install(kernel, disk):
    with open(kernel, "rb") as f:
        data = f.read()
    archive = io.BytesIO()
    with tarfile.open(fileobj=archive, mode="w",
                      format=tarfile.USTAR_FORMAT) as tar:
        info = tarfile.TarInfo("unix")
        info.size = len(data)
        info.mode = 0o644
        info.mtime = int(os.path.getmtime(kernel))
        tar.addfile(info, io.BytesIO(data))
    if len(archive.getvalue()) > FLOPPY:
        sys.exit("diskkernel: the kernel does not fit on a floppy")
    with tempfile.TemporaryDirectory(prefix="diskkernel.") as work:
        floppy = os.path.join(work, "unix.fd")
        with open(floppy, "wb") as f:
            f.write(archive.getvalue().ljust(FLOPPY, b"\0"))
        script = os.path.join(work, "script")
        with open(script, "w") as f:
            f.write(STEPS)
        image = run286.build_image(os.path.abspath(kernel), work, serial=True)
        cmd = session.qemu_cmd(image, disk, floppy,
                               os.path.join(work, "debug"))
        status = session.scripted(cmd, session.parse(script), 120, 60)
    if status:
        sys.exit("diskkernel: the system did not finish, status %d" % status)
    if not matches(kernel, disk):
        sys.exit("diskkernel: /unix is still not the kernel")
    print("diskkernel: %s's /unix is now %s" % (disk, kernel))


def main():
    ap = argparse.ArgumentParser()
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--check", action="store_true")
    what.add_argument("--install", action="store_true")
    ap.add_argument("--target", default="install-kernel",
                    help="the make target --check says to run")
    ap.add_argument("kernel")
    ap.add_argument("disk")
    a = ap.parse_args()
    if a.install and in_use(a.disk):
        sys.exit("diskkernel: %s is in use; halt the system first" % a.disk)
    try:
        same = matches(a.kernel, a.disk)
    except (OSError, struct.error) as e:
        sys.exit("diskkernel: %s: %s" % (a.disk, e))
    if a.check:
        if not same:
            print("diskkernel: warning: %s's /unix is not the kernel being "
                  "booted, so ps,\nw, netstat and dmesg will fail. Halt the "
                  "system, then: make -C sys %s" % (a.disk, a.target),
                  file=sys.stderr)
    elif same:
        print("diskkernel: %s's /unix is already %s" % (a.disk, a.kernel))
    else:
        install(a.kernel, a.disk)
    return 0


if __name__ == "__main__":
    sys.exit(main())
