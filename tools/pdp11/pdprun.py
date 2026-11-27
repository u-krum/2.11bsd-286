#!/usr/bin/env python3
"""Run a shell command on the PDP-11 over a directory of files.

usage: pdprun.py REFDIR INDIR OUTDIR COMMAND

INDIR is copied onto a tape as a tar archive.  On the PDP-11 (booted
single-user from REFDIR/211bsd.dsk) it is extracted into /tmp/work,
COMMAND runs there under sh, and whatever it leaves in /tmp/work/out is
written back to the tape and unpacked into OUTDIR.  COMMAND's console
output is printed.

The tape is SIMH format with 10240-byte records, tar's blocking factor
of 20.  2.11BSD's tar predates ustar, so file names must be short and
the archive holds plain files only.
"""
import io
import os
import struct
import subprocess
import sys
import tarfile
import tempfile

RECSZ = 10240


def tap_write(path, data):
    data = data.ljust(-(-len(data) // RECSZ) * RECSZ, b"\0")
    hdr = struct.pack("<I", RECSZ)
    with open(path, "wb") as f:
        for off in range(0, len(data), RECSZ):
            f.write(hdr + data[off:off + RECSZ] + hdr)
        f.write(struct.pack("<I", 0) * 2)


def tap_read(path):
    """Concatenated records of the first tape file."""
    out = bytearray()
    with open(path, "rb") as f:
        while True:
            h = f.read(4)
            if len(h) < 4:
                break
            n, = struct.unpack("<I", h)
            if n == 0 or n == 0xFFFFFFFF:
                break
            rec = f.read((n + 1) & ~1)   # SIMH pads odd records
            f.read(4)
            out += rec[:n]
    return bytes(out)


def main():
    ref, indir, outdir, command = sys.argv[1:5]
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for name in sorted(os.listdir(indir)):
            if len(name) > 90:
                sys.exit(f"{name}: name too long for 2.11BSD tar")
            info = tar.gettarinfo(os.path.join(indir, name), arcname=name)
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            with open(os.path.join(indir, name), "rb") as f:
                tar.addfile(info, f)
    with tempfile.TemporaryDirectory() as tmp:
        tape = os.path.join(tmp, "xfer.tap")
        tap_write(tape, buf.getvalue())
        here = os.path.dirname(os.path.abspath(__file__))
        r = subprocess.run([sys.executable, "-I", os.path.join(here, "session.py"),
                            ref, "-t", tape,
                            "rm -rf /tmp/work; mkdir /tmp/work /tmp/work/out",
                            "cd /tmp/work; tar xbf 20 /dev/rmt0",
                            f"cd /tmp/work; sh -c '{command}'",
                            "cd /tmp/work/out; tar cbf 20 /dev/rmt0 .",
                            "cd /; rm -rf /tmp/work"])
        if r.returncode:
            sys.exit(r.returncode)
        data = tap_read(tape)
    os.makedirs(outdir, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(outdir, filter="data")


if __name__ == "__main__":
    main()
