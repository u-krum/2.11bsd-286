#!/usr/bin/env python3
"""Check unzip against the host's zlib, on this machine and on the 286.

usage: unziptest.py [-n FUZZ] [-s SEED]
       unziptest.py --image KERNEL --hda DISK

The first builds unzip for this machine and gives it archives made here:
data that reaches the corners of deflate, compressed by zlib in each of
its ways; archives that lie, or try to write where they should not; and
thousands of damaged ones, which it must refuse or accept without fault.

The second boots the 286 system, hands it an archive on the second floppy
drive, and has the guest's unzip test and extract it.  The disk is
written to.
"""
import argparse
import os
import random
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(HERE)
TOP = os.path.abspath(os.path.join(SRC, "..", ".."))


def deflate(data, level=6, strategy=zlib.Z_DEFAULT_STRATEGY, mem=8,
            flush_every=0):
    c = zlib.compressobj(level, zlib.DEFLATED, -15, mem, strategy)
    out = []
    step = flush_every or max(1, len(data))
    for i in range(0, len(data), step):
        out.append(c.compress(data[i:i + step]))
        if flush_every:
            out.append(c.flush(zlib.Z_FULL_FLUSH))
    out.append(c.flush())
    return b"".join(out)


class Entry:
    """One file of an archive; what is not given is made right."""

    def __init__(self, name, data=b"", method=8, packed=None, crc=None,
                 size=None, flags=0, mode=None, mtime=None, **how):
        self.name = name.encode() if isinstance(name, str) else name
        self.data, self.method, self.flags = data, method, flags
        if packed is None:
            packed = deflate(data, **how) if method == 8 else data
        self.packed = packed
        self.crc = zlib.crc32(data) if crc is None else crc
        self.size = len(data) if size is None else size
        self.mode, self.mtime = mode, mtime


def archive(entries, comment=b"", before=b""):
    out, directory = bytearray(), bytearray()
    for e in entries:
        offset = len(out)
        date, time = (2026 - 1980) << 9 | 11 << 5 | 28, 12 << 11 | 34 << 5
        extra = b""
        if e.mtime is not None:
            extra = struct.pack("<HHBI", 0x5455, 5, 1, e.mtime)
        system = 0 if e.mode is None else 3
        attr = 0 if e.mode is None else e.mode << 16
        out += struct.pack("<IHHHHHIIIHH", 0x04034b50, 20, e.flags, e.method,
                           time, date, e.crc, len(e.packed), e.size,
                           len(e.name), len(extra))
        out += e.name + extra + e.packed
        directory += struct.pack(
            "<IHHHHHHIIIHHHHHII", 0x02014b50, system << 8 | 20, 20, e.flags,
            e.method, time, date, e.crc, len(e.packed), e.size, len(e.name),
            len(extra), 0, 0, 0, attr, offset)
        directory += e.name + extra
    end = struct.pack("<IHHHHIIH", 0x06054b50, 0, 0, len(entries),
                      len(entries), len(directory), len(out), len(comment))
    return before + bytes(out) + bytes(directory) + end + comment


def samples(r):
    """Data by name: the sizes and shapes at deflate's and unzip's edges."""
    words = [bytes(r.randrange(97, 123) for _ in range(r.randint(1, 9)))
             for _ in range(200)]
    text = b" ".join(r.choice(words) for _ in range(30000))
    far = r.randbytes(32768)
    near = r.randbytes(32767)
    skew = bytes(min(255, int(r.expovariate(0.4))) for _ in range(60000))
    out = {"empty": b"", "one": b"x", "zeros": bytes(200000),
           "random": r.randbytes(100000), "text": text, "skew": skew,
           "far": far * 4, "near": near * 4}
    for n in (1023, 1024, 1025, 16384, 16385, 32767, 32768, 32769, 65536,
              65537):
        out["text%d" % n] = text[:n]
    return out


def ways():
    for level in (1, 9):
        yield "level%d" % level, {"level": level}
    yield "nothing", {"level": 0}
    for name in ("Z_FILTERED", "Z_HUFFMAN_ONLY", "Z_RLE", "Z_FIXED"):
        yield name[2:].lower(), {"strategy": getattr(zlib, name)}
    yield "blocks", {"mem": 1}
    yield "flushed", {"flush_every": 997}


class Host:
    def __init__(self, work):
        self.work = work
        self.exe = os.path.join(work, "unzip")
        subprocess.run(
            ["clang", "-std=gnu89", "-w", "-fsigned-char",
             "-Wno-implicit-function-declaration", "-Wno-implicit-int",
             "-Wno-int-conversion", "-Wno-return-mismatch",
             "-Wno-incompatible-function-pointer-types",
             "-fsanitize=undefined", "-fno-sanitize=alignment",
             "-fno-sanitize-recover=all", "-o", self.exe,
             os.path.join(SRC, "unzip.c"), os.path.join(SRC, "inflate.c")],
            check=True)
        self.checks = self.failures = 0

    def check(self, what, ok, detail=""):
        self.checks += 1
        if not ok:
            self.failures += 1
            if self.failures <= 10:
                print("FAIL %s %s" % (what, detail))

    def zip(self, name, data):
        path = os.path.join(self.work, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def run(self, *args, cwd=None):
        return subprocess.run([self.exe] + list(args), capture_output=True,
                              cwd=cwd or self.work, timeout=30)


def good(h, r):
    entries = []
    for sname, data in samples(r).items():
        entries.append(Entry(sname + "/stored", data, method=0))
        for wname, how in ways():
            entries.append(Entry(sname + "/" + wname, data, **how))
    path = h.zip("good.zip", archive(entries, comment=b"c" * 3000))
    p = h.run("-t", path)
    h.check("test of good.zip", p.returncode == 0, p.stderr[:300])
    for e in entries:
        p = h.run("-p", path, e.name.decode())
        h.check("contents of " + e.name.decode(),
                p.returncode == 0 and p.stdout == e.data)
    out = os.path.join(h.work, "x")
    p = h.run("-q", "-d", out, path)
    h.check("extraction", p.returncode == 0, p.stderr[:300])
    for e in entries:
        with open(os.path.join(out, e.name.decode()), "rb") as f:
            h.check("file " + e.name.decode(), f.read() == e.data)

    # the longest comment, and bytes before the archive
    one = [Entry("a", b"hello\n" * 100)]
    for name, data in (("comment.zip", archive(one, comment=b"z" * 65535)),
                       ("before.zip", archive(one, before=b"#!/bin/sh\n" * 99))):
        p = h.run("-p", h.zip(name, data))
        h.check(name, p.returncode == 0 and p.stdout == one[0].data, p.stderr)
    p = h.run("-t", h.zip("none.zip", archive([])))
    h.check("an empty archive", p.returncode == 0, p.stderr)

    # times, modes, patterns
    entries = [Entry("d/", method=0), Entry("d/run", b"#!\n", mode=0o104755),
               Entry("d/when", b"w", mtime=1000000000),
               Entry("d/link", b"when", method=0, mode=0o120777)]
    path = h.zip("meta.zip", archive(entries))
    out = os.path.join(h.work, "meta")
    p = h.run("-d", out, path)
    h.check("meta.zip", p.returncode == 0, p.stderr)
    st = os.lstat(os.path.join(out, "d/run"))
    h.check("mode", st.st_mode & 0o111 and not st.st_mode & stat.S_ISUID,
            oct(st.st_mode))
    h.check("time", os.stat(os.path.join(out, "d/when")).st_mtime ==
            1000000000)
    link = os.path.join(out, "d/link")
    h.check("link", os.path.islink(link) and os.readlink(link) == "when")
    for pattern, names in (("d/w*", ["d/when"]), ("*n", ["d/run", "d/when"]),
                           ("d/[!w]un", ["d/run"]), ("d/?un", ["d/run"]),
                           ("*[k-n]", ["d/run", "d/when", "d/link"])):
        p = h.run("-l", path, pattern)
        got = [x.split()[-1] for x in p.stdout.decode().splitlines()[1:-1]]
        h.check("pattern " + pattern, got == names, got)
    p = h.run("-l", path, "nothing")
    h.check("a pattern with no file", p.returncode == 1)


def bad(h):
    data = b"some text, said twice; some text, said twice\n" * 40
    packed = deflate(data)
    lies = {
        "crc": Entry("f", data, crc=1),
        "stored crc": Entry("f", data, method=0, crc=1),
        "too short a size": Entry("f", data, size=len(data) - 1),
        "too long a size": Entry("f", data, size=len(data) + 1),
        "stored size": Entry("f", data, method=0, size=3),
        "cut data": Entry("f", data, packed=packed[:len(packed) // 2]),
        "no data": Entry("f", data, packed=b""),
        "block type 3": Entry("f", data, packed=b"\x07" + packed),
        "encrypted": Entry("f", data, flags=1),
        "method": Entry("f", data, method=12, packed=packed),
        # a fixed-code block whose first thing is a match
        "match before the start": Entry("f", b"aaa", packed=b"\x03\x02\x00"),
    }
    for what, e in lies.items():
        path = h.zip("bad.zip", archive([e, Entry("g", b"fine")]))
        out = os.path.join(h.work, "bad")
        shutil.rmtree(out, ignore_errors=True)
        p = h.run("-d", out, path)
        h.check(what, p.returncode == 1 and
                not os.path.exists(os.path.join(out, "f")) and
                os.path.exists(os.path.join(out, "g")),
                (p.returncode, p.stderr))

    # names that lead elsewhere: nothing may appear outside "in"
    top = os.path.join(h.work, "jail")
    out = os.path.join(top, "in")
    elsewhere = os.path.join(top, "else")
    os.makedirs(elsewhere)
    hostile = [
        Entry("../up", b"x"), Entry("a/../../up2", b"x"),
        Entry(os.path.join(elsewhere, "abs"), b"x"), Entry("..", b"x"),
        Entry("bell\a", b"x"),
        Entry("l", elsewhere.encode(), method=0, mode=0o120777),
        Entry("l/through", b"x"), Entry("l/dir/", method=0),
        Entry("./l/dot", b"x"),
        Entry("up", b"..", method=0, mode=0o120777), Entry("up/up3", b"x"),
        Entry("file", elsewhere.encode() + b"/f", method=0, mode=0o120777),
        Entry("file", b"x"),
        Entry("ok", b"fine"),
    ]
    path = h.zip("hostile.zip", archive(hostile))
    for flags in ([], ["-o"], ["-o"]):
        p = h.run(*flags, "-d", out, path)
        h.check("hostile names", p.returncode == 1, p.stderr)
        h.check("nothing outside", os.listdir(elsewhere) == [] and
                sorted(os.listdir(top)) == ["else", "in"],
                (os.listdir(elsewhere), os.listdir(top)))
    with open(os.path.join(out, "ok"), "rb") as f:
        h.check("the good one among them", f.read() == b"fine")

    # what is there already
    path = h.zip("again.zip", archive([Entry("ok", b"new")]))
    ok = os.path.join(out, "ok")
    for flags, status, want in (([], 1, b"fine"), (["-n"], 0, b"fine"),
                                (["-o"], 0, b"new")):
        p = h.run(*flags, "-d", out, path)
        with open(ok, "rb") as f:
            h.check("existing file %s" % flags,
                    p.returncode == status and f.read() == want, p.stderr)

    for what, junk in (("empty file", b""), ("text", b"not a zip\n" * 100),
                       ("end alone", b"PK\5\6" + bytes(17))):
        p = h.run("-t", h.zip("junk.zip", junk))
        h.check(what, p.returncode == 1, p.returncode)


def fuzz(h, r, n):
    """Damage, in the compressed data or anywhere: exit 0 or 1, never a
    fault, the sanitizer's included."""
    sets = list(ways())
    for i in range(n):
        data = (b"abcdefgh" * 50 + r.randbytes(50)) * r.randint(1, 4)
        packed = bytearray(deflate(data, **r.choice(sets)[1]))
        whole = r.random() < 0.3
        if not whole:
            for _ in range(r.randint(1, 8)):
                packed[r.randrange(min(len(packed), r.choice([8, 80, 9999])))] \
                    ^= 1 << r.randrange(8)
            if r.random() < 0.2:
                packed = packed[:r.randrange(len(packed))]
        z = bytearray(archive([Entry("f", data, packed=bytes(packed))]))
        if whole:
            for _ in range(r.randint(1, 6)):
                k = r.randrange(len(z))
                z[k] = r.choice([0, 0xff, z[k] ^ 1, r.randrange(256)])
        path = h.zip("fuzz.zip", bytes(z))
        try:
            p = h.run(r.choice(["-t", "-p", "-l"]), path)
            h.check("fuzz %d" % i, p.returncode in (0, 1),
                    (p.returncode, p.stderr[-300:]))
        except subprocess.TimeoutExpired:
            h.check("fuzz %d" % i, False, "does not finish")


def host(n, seed):
    r = random.Random(seed)
    with tempfile.TemporaryDirectory(prefix="unziptest.") as work:
        h = Host(work)
        good(h, r)
        bad(h)
        fuzz(h, r, n)
        print("unzip on the host: %d checks, %d failed" %
              (h.checks, h.failures))
        return 1 if h.failures else 0


def guest(image, hda):
    """The same program as the 286 runs it."""
    sys.path.insert(0, os.path.join(TOP, "tools", "run286"))
    import run286
    import session
    r = random.Random(2)
    with open(os.path.join(TOP, "share", "termcap", "termcap.src"), "rb") as f:
        termcap = f.read()
    all_samples = samples(r)
    entries = [Entry("termcap", termcap, level=9)]
    pairs = []
    for sname, wname in (("text65537", "level1"), ("far", "level9"),
                         ("near", "fixed"), ("skew", "huffman_only"),
                         ("random", "level9"), ("zeros", "rle"),
                         ("text32768", "flushed"), ("text16385", "blocks"),
                         ("text1025", "nothing"), ("empty", "level9")):
        data = all_samples[sname]
        entries.append(Entry("s/%s.0" % sname, data, method=0))
        entries.append(Entry("s/%s.8" % sname, data, **dict(ways())[wname]))
        pairs.append(sname)
    entries += [
        Entry("h/../../up", b"x"), Entry("/tmp/abs", b"x"),
        Entry("h/l", b"/tmp", method=0, mode=0o120777),
        Entry("h/l/through", b"x"), Entry("h/ok", b"fine\n"),
    ]
    good_zip = archive(entries)
    wrong = archive([Entry("w", b"text" * 99, crc=1)])
    block = 18 * 1024
    floppy = good_zip + bytes(-len(good_zip) % block)
    first = len(floppy) // block
    floppy += wrong + bytes(-len(wrong) % block)
    if len(floppy) > 1474560:
        sys.exit("unziptest: the archive does not fit a floppy")

    script = ["? \\n# $", "> cd /tmp", "? \\n# $",
              "> dd if=/dev/rfd1a of=t.zip bs=18k count=%d" % first,
              "? records out\\n# $",
              "> dd if=/dev/rfd1a of=w.zip bs=18k skip=%d count=1" % first,
              "? records out\\n# $",
              "> time unzip -tq t.zip; echo status $?",
              "? No errors in %d files[\\s\\S]*status 0\\n# $" % len(entries),
              "> unzip -p t.zip termcap | cmp - /usr/share/misc/termcap && echo same-pipe",
              "? \\nsame-pipe\\n# $",
              "> unzip -q -d x t.zip termcap 's/*'; echo status $?",
              "? \\nstatus 0\\n# $",
              "> cmp x/termcap /usr/share/misc/termcap && echo same-file",
              "? \\nsame-file\\n# $",
              # the stored copy of each against the deflated one
              "> for f in x/s/*.0; do n=`basename $f .0`; cmp $f x/s/$n.8 && echo same; done | grep -c same",
              "? \\n%d\\n# $" % len(pairs),
              "> ls x/s | wc -l", "? \\n +%d\\n# $" % (2 * len(pairs)),
              "> unzip -l t.zip 'h/ok'",
              "? 2026-11-28 12:34   h/ok\\n[^\\n]*1 file\\n# $",
              "> unzip -d y t.zip 'h/*' '/*'; echo status $?",
              "? status 1\\n# $",
              "> ls /tmp/abs /tmp/through /tmp/up /up; cat y/h/ok",
              "? abs not found[\\s\\S]*through not found[\\s\\S]*up not found[\\s\\S]*up not found[\\s\\S]*fine\\n# $",
              "> unzip -d z w.zip; echo status $?; ls z/w",
              "? the CRC is wrong\\nstatus 1\\n[^\\n]*not found\\n# $",
              "> halt", "? halted"]
    with tempfile.TemporaryDirectory(prefix="unziptest.") as work:
        fd = os.path.join(work, "fd.img")
        with open(fd, "wb") as f:
            f.write(floppy + bytes(1474560 - len(floppy)))
        path = os.path.join(work, "script")
        with open(path, "w") as f:
            f.write("\n".join(script) + "\n")
        boot = run286.build_image(os.path.abspath(image), work,
                                  serial=True)
        cmd = session.qemu_cmd(boot, hda, fd, os.path.join(work, "debug"))
        return session.scripted(cmd, session.parse(path), 120, 30, {})


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=1500)
    ap.add_argument("-s", type=int, default=1)
    ap.add_argument("--image")
    ap.add_argument("--hda")
    a = ap.parse_args()
    if a.image:
        return guest(a.image, a.hda)
    return host(a.n, a.s)


if __name__ == "__main__":
    sys.exit(main())
