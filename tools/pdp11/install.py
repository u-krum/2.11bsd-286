#!/usr/bin/env python3
"""Install 2.11BSD from the distribution boot tape onto a fresh RA81 image.

usage: install.py REFDIR

REFDIR holds 211bsd.tap (from mktape.py); the result is REFDIR/211bsd.dsk,
plus REFDIR/install.log, the raw console transcript.  Steps follow the
2.11BSD setup document: standalone disklabel, mkfs and restor from the
tape, then the first boot from disk.

Partitions: a = root (400000 sectors), b = swap (32000).  The rest of
the disk is unused; c0 comparisons need a few megabytes.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simexpect import Sim

MENU = r"q\(uit\)\? "


def main():
    ref = sys.argv[1]
    dsk = os.path.join(ref, "211bsd.dsk")
    if os.path.exists(dsk):
        sys.exit(f"{dsk} exists; remove it to reinstall")
    with open(os.path.join(ref, "install.ini"), "w") as f:
        f.write("set cpu 11/70\nset cpu 4M\nset rq0 ra81\nattach rq0 211bsd.dsk\n"
                "set tm0 locked\nattach tm0 211bsd.tap\nboot tm0\n")
    s = Sim(["pdp11", "install.ini"], ref, os.path.join(ref, "install.log"))
    try:
        run(s)
    finally:
        s.close()


def key(s, k, then=MENU):
    s.send(k)
    s.expect(then)


def ans(s, text, then=MENU):
    s.line(text)
    s.expect(then)


def run(s):
    s.expect(r"\n: ", 20)

    # disklabel, tape file 1
    s.line("tm(0,1)"); s.expect(r"Disk\? ")
    s.line("ra(0,0)"); s.expect(r"Proceed\? \[y/n\] ")
    ans(s, "y")
    key(s, "D")
    key(s, "m"); key(s, "p")
    key(s, "n", r"\[1\]\? "); ans(s, "2")
    key(s, "s", MENU); key(s, "a")
    key(s, "s", r"size \[\d+\]: "); ans(s, "400000")
    key(s, "q")
    key(s, "s"); key(s, "b")
    key(s, "t", r"fstype \[unused\]: "); ans(s, "swap")
    key(s, "o", r"offset \[\d+\]: "); ans(s, "400000")
    key(s, "s", r"size \[\d+\]: "); ans(s, "32000")
    key(s, "q"); key(s, "q"); key(s, "q")
    key(s, "w")
    s.send("q")
    s.expect(r"\n: ", 30)
    print("disklabel: done")

    # mkfs, tape file 2; the size and layout defaults come from the label
    s.line("tm(0,2)"); s.expect(r"file system: ")
    s.line("ra(0,0)")
    for prompt in [r"size \[\d+\]: ", r"inode \[\d+\]: ",
                   r"default\): ", r"default\): "]:
        s.expect(prompt)
        s.line("")
    s.expect(r"\n: ", 300)
    print("mkfs: done")

    # restor, tape file 3, reading root.dump from tape file 5
    s.line("tm(0,3)"); s.expect(r"Tape\? ")
    s.line("tm(0,5)"); s.expect(r"Disk\? ")
    s.line("ra(0,0)"); s.expect(r"scribbling on disk\. ")
    s.line("")
    s.expect(r"\n: ", 600)
    print("restor: done")

    # first boot from disk, to single user; sync and stop
    s.line("ra(0,0)unix")
    s.expect(r"\n# ", 120)
    # restor writes the filesystem but not the bootstrap; install it
    s.line("dd if=/mdec/rauboot of=/dev/rra0a count=1")
    s.expect(r"\n# ", 30)
    s.line("sync; sync; sync")
    s.expect(r"\n# ", 30)
    print("first boot: done")


if __name__ == "__main__":
    main()
