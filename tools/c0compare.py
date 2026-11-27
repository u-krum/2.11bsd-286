#!/usr/bin/env python3
"""Compare host-built c0 against the real PDP-11 c0, file by file.

usage: c0compare.py TREE HOSTC0 REFDIR WORKDIR [PATTERN...]

TREE is a 2.11BSD source tree; every .c under it (or only those whose
path contains one of the PATTERNs) is preprocessed once on the host with
2.11BSD's own headers, and the same .i is then given to both compilers:
HOSTC0 here, and /lib/c0 on the PDP-11 booted from REFDIR (see
pdp11/pdprun.py).  For each file the two intermediate files, the
diagnostics and the exit status must be identical.

Preprocessing is only the means of producing input, so a .i that is not
what 2.11BSD's cpp would make is still a fair test; files clang cannot
preprocess at all are counted and skipped.

What has to hold:

  - every file the PDP-11 c0 compiles cleanly (exit 0, no diagnostics)
    gives byte-identical intermediate files, and no diagnostics, here;
  - every file it rejects is rejected here too, and vice versa.

Once c0 has reported an error its output is never used (cc stops before
c1), and from there it often reads the wrong member of a union: a
pointer's bits become an array size, a structure of size 0 is divided
by.  Those values are memory addresses, which the two machines do not
share, so later output and diagnostics may differ.  Such files are
listed in the report but are not failures.

WORKDIR/report.txt lists every file that differs, in those two groups;
WORKDIR/map.txt says which source each fNNNN came from.
The PDP-11 results are kept in WORKDIR/pdp and reused, so a rerun after
changing the host c0 only recompiles on the host.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BATCH_BYTES = 6 * 1024 * 1024   # .i bytes per tape round trip
OUTPUTS = (".1", ".2", ".err", ".rc")


def include_overlay(tree, work):
    """2.11BSD's /usr/include: include/ plus sys -> sys/h, machine -> sys/pdp,
    and the kernel's other header directories under their own names."""
    ov = os.path.join(work, "include")
    os.makedirs(ov, exist_ok=True)
    links = {"sys": "sys/h", "machine": "sys/pdp"}
    for d in os.listdir(os.path.join(tree, "sys")):
        if d not in ("h", "pdp") and os.path.isdir(os.path.join(tree, "sys", d)):
            links.setdefault(d, "sys/" + d)
    for name, target in links.items():
        p = os.path.join(ov, name)
        if not os.path.lexists(p):
            os.symlink(os.path.join(tree, target), p)
    return ov


def preprocess(tree, work, patterns):
    ov = include_overlay(tree, work)
    idir = os.path.join(work, "i")
    os.makedirs(idir, exist_ok=True)
    srcs = []
    for root, dirs, files in os.walk(tree):
        dirs.sort()
        for f in sorted(files):
            if f.endswith(".c"):
                rel = os.path.relpath(os.path.join(root, f), tree)
                if not patterns or any(p in rel for p in patterns):
                    srcs.append(rel)
    done, failed = [], []
    for n, rel in enumerate(srcs):
        name = f"f{n:04d}"
        out = os.path.join(idir, name + ".i")
        r = subprocess.run(
            ["clang", "-E", "-P", "-traditional-cpp", "-nostdinc", "-w",
             "-I", ov, "-I", os.path.join(tree, "include"),
             "-Dpdp11", "-x", "c", os.path.join(tree, rel), "-o", out],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if r.returncode == 0:
            done.append((name, rel))
        else:
            failed.append(rel)
            if os.path.exists(out):
                os.unlink(out)
    return done, failed


def run_host(hostc0, work, names):
    idir, hdir = os.path.join(work, "i"), os.path.join(work, "host")
    os.makedirs(hdir, exist_ok=True)
    for name in names:
        o = os.path.join(hdir, name)
        with open(o + ".err", "wb") as err:
            r = subprocess.run([hostc0, os.path.join(idir, name + ".i"),
                                o + ".1", o + ".2"], stderr=err)
        with open(o + ".rc", "w") as f:
            f.write(f"{r.returncode}\n")


def run_pdp(ref, work, names):
    idir, pdir = os.path.join(work, "i"), os.path.join(work, "pdp")
    batches, cur, size = [], [], 0
    for name in names:
        sz = os.path.getsize(os.path.join(idir, name + ".i"))
        if cur and size + sz > BATCH_BYTES:
            batches.append(cur)
            cur, size = [], 0
        cur.append(name)
        size += sz
    if cur:
        batches.append(cur)
    for k, batch in enumerate(batches):
        if all(os.path.exists(os.path.join(pdir, n + ".rc")) for n in batch):
            continue
        bdir = os.path.join(work, "batch")
        subprocess.run(["rm", "-rf", bdir], check=True)
        os.makedirs(bdir)
        with open(os.path.join(bdir, "run.sh"), "w") as f:
            for n in batch:
                os.link(os.path.join(idir, n + ".i"), os.path.join(bdir, n + ".i"))
                f.write(f"/lib/c0 {n}.i out/{n}.1 out/{n}.2 2>out/{n}.err;"
                        f" echo $? >out/{n}.rc; rm {n}.i\n")
        print(f"batch {k + 1}/{len(batches)}: {len(batch)} files", flush=True)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "pdp11", "pdprun.py"),
                        ref, bdir, pdir, "sh run.sh"],
                       stdout=subprocess.DEVNULL, check=True)


def same(a, b):
    try:
        with open(a, "rb") as f, open(b, "rb") as g:
            return f.read() == g.read()
    except FileNotFoundError:
        return False


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__.strip().splitlines()[2])
    tree, hostc0, ref, work = (os.path.abspath(a) for a in sys.argv[1:5])
    patterns = sys.argv[5:]
    os.makedirs(work, exist_ok=True)

    done, failed = preprocess(tree, work, patterns)
    with open(os.path.join(work, "map.txt"), "w") as f:
        for name, rel in done:
            f.write(f"{name} {rel}\n")
    print(f"preprocessed {len(done)}, clang could not preprocess {len(failed)}", flush=True)
    names = [n for n, _ in done]
    run_host(hostc0, work, names)
    run_pdp(ref, work, names)

    def rd(side, name, suffix):
        with open(os.path.join(work, side, name + suffix), "rb") as f:
            return f.read()

    failures, noise, clean = [], [], 0
    for name, rel in done:
        bad = [s for s in OUTPUTS
               if not same(os.path.join(work, "host", name + s),
                           os.path.join(work, "pdp", name + s))]
        prc, hrc = int(rd("pdp", name, ".rc")), int(rd("host", name, ".rc"))
        accepted = prc == 0 and not rd("pdp", name, ".err")
        clean += accepted
        if not bad:
            continue
        if accepted or (prc == 0) != (hrc == 0):
            failures.append((name, rel, bad, prc, hrc))
        else:
            noise.append((name, rel, bad, prc, hrc))
    with open(os.path.join(work, "report.txt"), "w") as f:
        f.write(f"compared {len(done)} files: {clean} compiled cleanly on the PDP-11,"
                f" {len(failures)} failures, {len(noise)} rejected by both with"
                f" differing error-path output\n")
        f.write(f"\nfailures ({len(failures)}):\n")
        for name, rel, bad, prc, hrc in failures:
            f.write(f"  {name} {rel}: {' '.join(bad)} (exit pdp {prc}, host {hrc})\n")
        f.write(f"\nrejected by both, error-path output differs ({len(noise)}):\n")
        for name, rel, bad, prc, hrc in noise:
            f.write(f"  {name} {rel}: {' '.join(bad)} (exit pdp {prc}, host {hrc})\n")
        f.write(f"\nnot preprocessed ({len(failed)}):\n")
        for rel in failed:
            f.write(f"  {rel}\n")
    print(f"compared {len(done)} files ({clean} clean on the PDP-11):"
          f" {len(failures)} failures, {len(noise)} error-path differences;"
          f" see {work}/report.txt")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
