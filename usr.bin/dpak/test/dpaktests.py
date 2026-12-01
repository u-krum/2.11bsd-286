#!/usr/bin/env python3
"""Check dpak on the host and in the 286 system.

usage: dpaktests.py
       dpaktests.py --image KERNEL --hda DISK

The first builds a signed test catalog here and checks crypto.c against
the host's SHA-256 (hashlib) and openssl: catalog verification, a
tampered catalog, and messages at SHA-256's padding edges.

The second boots the system with the same catalog on the second floppy
drive.  There dpak refreshes the catalog, searches and shows it,
installs a package and its dependency, lists, prints files, verifies,
notices a modified file, refuses to remove a needed package, removes in
order, selects with a pattern, and rejects a catalog whose signature no
longer matches while keeping the one it verified.  The catalog is a
local directory, so the test needs no network.

The signing key is made for the test and left in the temporary
directory; nothing is committed.
"""
import argparse
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(HERE)
TOP = os.path.abspath(os.path.join(SRC, "..", ".."))
BLOCK = 18 * 1024
FLOPPY = 1474560

TPKG = [("bin/tpkg", b"#!/bin/sh\necho tpkg\n", 0o755),
        ("share/tpkg/data", b"hello from tpkg\n", 0o644),
        ("man/cat1/tpkg.0", b"TPKG(1)\n", 0o644)]
TDEP = [("bin/tdep", b"#!/bin/sh\necho tdep\n", 0o755)]


def openssl(args, **kw):
    return subprocess.run(["openssl"] + args, check=True,
                          capture_output=True, **kw).stdout


def archive(path, members):
    with tarfile.open(path, "w", format=tarfile.USTAR_FORMAT) as t:
        for name, data, mode in members:
            ti = tarfile.TarInfo(name)
            ti.size, ti.mode, ti.mtime = len(data), mode, 1700000000
            ti.uid = ti.gid = 0
            t.addfile(ti, io.BytesIO(data))


def make_repo(work):
    """A catalog, its signature, the packages and the key a prefix uses."""
    repo = os.path.join(work, "repo")
    os.makedirs(repo)
    packages = [("tdep", "2.0", TDEP, "tpkg", "Test package that depends"),
                ("tpkg", "1.0", TPKG, "-", "Test package")]
    rows = []
    for name, version, members, deps, desc in packages:
        path = os.path.join(repo, "%s-%s.tar" % (name, version))
        archive(path, members)
        with open(path, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        rows.append("%s\t%s\t%s-%s.tar\t%d\t%s\t%s\t%s\n" %
                    (name, version, name, version, os.path.getsize(path),
                     digest, deps, desc))
    index = os.path.join(repo, "INDEX")
    with open(index, "w") as f:
        f.writelines(rows)
    key = os.path.join(work, "key.pem")
    openssl(["genrsa", "-out", key, "2048"])
    openssl(["dgst", "-sha256", "-sign", key, "-out",
             os.path.join(repo, "INDEX.sig"), index])
    mod = openssl(["rsa", "-in", key, "-noout", "-modulus"])
    mod = mod.decode().strip().split("=", 1)[1].lower()
    if len(mod) != 512:
        sys.exit("dpaktests: the test key is not 2048 bits")
    with open(os.path.join(repo, "pub"), "w") as f:
        f.write(mod + "\n")
    return repo


def host(work):
    repo = make_repo(work)
    ctest = os.path.join(work, "ctest")
    subprocess.run(["clang", "-std=gnu89", "-w", "-fsigned-char",
                    "-Wno-implicit-function-declaration", "-Wno-implicit-int",
                    "-Wno-int-conversion", "-Wno-return-mismatch",
                    "-Wno-incompatible-function-pointer-types",
                    "-I", SRC, "-o", ctest, os.path.join(HERE, "ctest.c"),
                    os.path.join(SRC, "crypto.c")], check=True)
    failures = checks = 0

    def check(what, ok, detail=""):
        nonlocal failures, checks
        checks += 1
        if not ok:
            failures += 1
            print("FAIL: %s %s" % (what, detail))

    data = bytes((i * 7 + 3) % 256 for i in range(100000))
    for n in (0, 1, 54, 55, 56, 57, 63, 64, 65, 127, 128, 129, 4096, 100000):
        path = os.path.join(work, "sha.%d" % n)
        with open(path, "wb") as f:
            f.write(data[:n])
        got = subprocess.run([ctest, "sha", path], capture_output=True,
                             text=True).stdout.strip()
        check("sha %d" % n, got == hashlib.sha256(data[:n]).hexdigest(), got)

    index = os.path.join(repo, "INDEX")
    sig = os.path.join(repo, "INDEX.sig")
    pub = os.path.join(repo, "pub")
    p = subprocess.run([ctest, "verify", index, sig, pub],
                       capture_output=True)
    check("signed catalog", p.returncode == 0, p.stdout)
    bad = os.path.join(work, "bad")
    with open(index, "rb") as f:
        body = bytearray(f.read())
    body[0] ^= 1
    with open(bad, "wb") as f:
        f.write(body)
    p = subprocess.run([ctest, "verify", bad, sig, pub], capture_output=True)
    check("tampered catalog", p.returncode == 1)

    print("dpak's crypto on the host: %d checks, %d failed" %
          (checks, failures))
    return 1 if failures else 0


def guest(image, hda, work):
    repo = make_repo(work)
    blob = os.path.join(work, "repo.tar")
    with tarfile.open(blob, "w", format=tarfile.USTAR_FORMAT) as t:
        ti = tarfile.TarInfo("repo")
        ti.type, ti.mode, ti.mtime = tarfile.DIRTYPE, 0o755, 1700000000
        t.addfile(ti)
        for name in sorted(os.listdir(repo)):
            with open(os.path.join(repo, name), "rb") as f:
                data = f.read()
            ti = tarfile.TarInfo("repo/" + name)
            ti.size, ti.mtime = len(data), 1700000000
            ti.mode = 0o644
            t.addfile(ti, io.BytesIO(data))
    with open(blob, "rb") as f:
        size = len(f.read())
    count = (size + BLOCK - 1) // BLOCK
    fd = os.path.join(work, "fd.img")
    with open(fd, "wb") as f, open(blob, "rb") as b:
        f.write(b.read())
        f.write(bytes(FLOPPY - min(FLOPPY, size)))

    script = [
        r"? \n# $",
        r"> dd if=/dev/rfd1a of=/tmp/dpak.tar bs=18k count=%d" % count,
        r"? records out\n# $",
        r"> mkdir -p /tmp/d; cd /tmp/d; tar xf /tmp/dpak.tar; cd /",
        r"? \n# $",
        r"> mkdir -p /tmp/p/etc; cp /tmp/d/repo/pub /tmp/p/etc/dpak.pub;"
        r" echo /tmp/d/repo > /tmp/p/etc/dpak.conf",
        r"? \n# $",
        r"> DPAK_PREFIX=/tmp/p dpak --version",
        r"? \n1\.6\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak update",
        r"? \nPackage index updated\.\n# $",
        # a catalog changed after it was signed: refused, and the copy
        # already verified is the one search still reads
        r"> cp /tmp/d/repo/INDEX /tmp/INDEX.good;"
        r" echo x >> /tmp/d/repo/INDEX;"
        r" DPAK_PREFIX=/tmp/p dpak update; echo status $?",
        r"? could not retrieve and authenticate index: /tmp/d/repo"
        r"\nstatus 1\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak search tpkg",
        r"? \ntpkg\s+1\.0\s+Test package\n# $",
        r"> cp /tmp/INDEX.good /tmp/d/repo/INDEX;"
        r" DPAK_PREFIX=/tmp/p dpak update",
        r"? \nPackage index updated\.\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak search 'tp*'",
        r"? \ntpkg\s+1\.0\s+Test package\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak info tdep",
        r"? \nPackage: tdep\nAvailable: 2\.0\nInstalled: -\nDepends: tpkg"
        r"\nSize: [0-9]+ bytes\nTest package that depends\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak install tdep",
        r"? Installed tpkg 1\.0[\s\S]*Installed tdep 2\.0[\s\S]*\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak list | sort",
        r"? \ntdep\s+2\.0\ntpkg\s+1\.0\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak files tpkg",
        r"? \n/tmp/p/bin/tpkg\n/tmp/p/share/tpkg/data"
        r"\n/tmp/p/man/cat1/tpkg\.0\n# $",
        r"> cat /tmp/p/share/tpkg/data",
        r"? hello from tpkg\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak verify tpkg",
        r"? \nVerified tpkg\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak install tdep",
        r"? \ntdep 2\.0 is current\.\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak upgrade | sort",
        r"? \nPackage index updated\.\ntdep 2\.0 is current\."
        r"\ntpkg 1\.0 is current\.\n# $",
        r"> echo changed > /tmp/p/bin/tdep;"
        r" DPAK_PREFIX=/tmp/p dpak verify tdep; echo status $?",
        r"? missing or modified: /tmp/p/bin/tdep\nstatus 1\n# $",
        r"> cd /tmp/p; tar xf /tmp/d/repo/tdep-2.0.tar bin/tdep; cd /",
        r"? \n# $",
        r"> DPAK_PREFIX=/tmp/p dpak verify tdep",
        r"? \nVerified tdep\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak remove tpkg; echo status $?",
        r"? is required by installed package tdep\nstatus 1\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak remove tdep",
        r"? \nRemoved tdep\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak remove tpkg",
        r"? \nRemoved tpkg\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak list",
        r"? \n# $",
        r"> DPAK_PREFIX=/tmp/p dpak files tpkg; echo status $?",
        r"? package is not installed: tpkg\nstatus 1\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak install 't*'",
        r"? Matched t\*: tdep[\s\S]*Installed tpkg 1\.0"
        r"[\s\S]*Installed tdep 2\.0[\s\S]*\n# $",
        r"> DPAK_PREFIX=/tmp/p dpak remove 't*'",
        r"? [\s\S]*Removed tdep\nRemoved tpkg\n# $",
        r"> halt",
        r"? halted",
    ]
    path = os.path.join(work, "script")
    with open(path, "w") as f:
        f.write("\n".join(script) + "\n")
    sys.path.insert(0, os.path.join(TOP, "tools", "run286"))
    import run286
    import session
    boot = run286.build_image(os.path.abspath(image), work, serial=True)
    cmd = session.qemu_cmd(boot, hda, fd, os.path.join(work, "debug"))
    return session.scripted(cmd, session.parse(path), 240, 30, {})


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image")
    ap.add_argument("--hda")
    a = ap.parse_args()
    work = tempfile.mkdtemp(prefix="dpaktests.")
    try:
        if a.image:
            return guest(os.path.abspath(a.image), os.path.abspath(a.hda),
                         work)
        return host(work)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
