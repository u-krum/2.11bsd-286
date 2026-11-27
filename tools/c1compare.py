#!/usr/bin/env python3
"""Compare host-built c1 against the real PDP-11 c1, file by file.

usage: c1compare.py HOSTC1 REFDIR C0WORK

C0WORK is a work directory c0compare.py has filled: for every file the
PDP-11 c0 compiled cleanly, its intermediate files C0WORK/pdp/NAME.1 and
NAME.2 are given to both code generators, HOSTC1 here and /lib/c1 on the
PDP-11 booted from REFDIR.  The assembly, the diagnostics and the exit
status must be identical.

Results go in C0WORK/c1host, C0WORK/c1pdp and C0WORK/c1report.txt; the
PDP-11 results are kept and reused, so a rerun after changing the host
c1 only recompiles on the host.

One difference is expected and is listed apart: c1 prints floating
constants as PDP-11 words, and the host converts its IEEE doubles, which
carry 53 bits where the target's atof gives 56.  A constant that is not
exact in binary can differ in its last word.  Files whose assembly
differs only in such words are reported as float-precision differences,
not failures.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BATCH_BYTES = 6 * 1024 * 1024
OUTPUTS = (".s", ".err", ".rc")


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except FileNotFoundError:
        return None


def clean_names(work):
    """Files the PDP-11 c0 compiled with exit 0 and no diagnostics."""
    names = []
    for f in sorted(os.listdir(os.path.join(work, "pdp"))):
        if f.endswith(".rc"):
            n = f[:-3]
            if (read(os.path.join(work, "pdp", n + ".rc")).strip() == b"0"
                    and not read(os.path.join(work, "pdp", n + ".err"))):
                names.append(n)
    return names


def run_host(c1, work, names):
    src, out = os.path.join(work, "pdp"), os.path.join(work, "c1host")
    os.makedirs(out, exist_ok=True)
    for n in names:
        o = os.path.join(out, n)
        with open(o + ".err", "wb") as err:
            r = subprocess.run([c1, os.path.join(src, n + ".1"),
                                os.path.join(src, n + ".2"), o + ".s"], stderr=err)
        with open(o + ".rc", "w") as f:
            f.write(f"{r.returncode}\n")


def run_pdp(ref, work, names):
    src, out = os.path.join(work, "pdp"), os.path.join(work, "c1pdp")
    todo = [n for n in names if not os.path.exists(os.path.join(out, n + ".rc"))]
    batches, cur, size = [], [], 0
    for n in todo:
        sz = sum(os.path.getsize(os.path.join(src, n + s)) for s in (".1", ".2"))
        if cur and size + sz > BATCH_BYTES:
            batches.append(cur)
            cur, size = [], 0
        cur.append(n)
        size += sz
    if cur:
        batches.append(cur)
    for k, batch in enumerate(batches):
        bdir = os.path.join(work, "c1batch")
        subprocess.run(["rm", "-rf", bdir], check=True)
        os.makedirs(bdir)
        with open(os.path.join(bdir, "run.sh"), "w") as f:
            for n in batch:
                for s in (".1", ".2"):
                    os.link(os.path.join(src, n + s), os.path.join(bdir, n + s))
                f.write(f"/lib/c1 {n}.1 {n}.2 out/{n}.s 2>out/{n}.err;"
                        f" echo $? >out/{n}.rc; rm {n}.1 {n}.2\n")
        print(f"batch {k + 1}/{len(batches)}: {len(batch)} files", flush=True)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "pdp11", "pdprun.py"),
                        ref, bdir, out, "sh run.sh"],
                       stdout=subprocess.DEVNULL, check=True)


# a line of PDP-11 floating constant words: "L123:1;2;3;4" or "1; 2; 3; 4"
FLOATWORDS = re.compile(rb"^(L\d+:)?[0-7]+;( ?[0-7]+;){1,2} ?[0-7]+$")


def float_only(a, b):
    """True if a and b differ only in lines that hold float constant words."""
    la, lb = a.split(b"\n"), b.split(b"\n")
    if len(la) != len(lb):
        return False
    for x, y in zip(la, lb):
        if x != y and not (FLOATWORDS.match(x) and FLOATWORDS.match(y)):
            return False
    return True


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.strip().splitlines()[2])
    c1, ref, work = (os.path.abspath(a) for a in sys.argv[1:4])
    src = {}
    if os.path.exists(os.path.join(work, "map.txt")):
        for line in open(os.path.join(work, "map.txt")):
            name, rel = line.split(None, 1)
            src[name] = rel.strip()
    names = clean_names(work)
    print(f"{len(names)} files compiled cleanly by the PDP-11 c0", flush=True)
    run_host(c1, work, names)
    run_pdp(ref, work, names)

    failures, floats, same = [], [], 0
    for n in names:
        h = {s: read(os.path.join(work, "c1host", n + s)) for s in OUTPUTS}
        p = {s: read(os.path.join(work, "c1pdp", n + s)) for s in OUTPUTS}
        bad = [s for s in OUTPUTS if h[s] != p[s]]
        if not bad:
            same += 1
        elif bad == [".s"] and float_only(h[".s"], p[".s"]):
            floats.append(n)
        else:
            failures.append((n, bad))
    with open(os.path.join(work, "c1report.txt"), "w") as f:
        f.write(f"compared {len(names)} files: {same} identical,"
                f" {len(floats)} differ only in float constant words,"
                f" {len(failures)} failures\n")
        f.write(f"\nfailures ({len(failures)}):\n")
        for n, bad in failures:
            f.write(f"  {n} {src.get(n, '')}: {' '.join(bad)}\n")
        f.write(f"\nfloat constant words only ({len(floats)}):\n")
        for n in floats:
            f.write(f"  {n} {src.get(n, '')}\n")
    print(f"compared {len(names)} files: {same} identical, {len(floats)} float-words only,"
          f" {len(failures)} failures; see {work}/c1report.txt")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
