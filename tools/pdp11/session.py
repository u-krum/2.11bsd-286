#!/usr/bin/env python3
"""Boot the installed 2.11BSD disk single-user and run shell commands.

usage: session.py REFDIR [-t TAPE.tap] COMMAND...

Each COMMAND runs at the single-user '#' prompt; its output is printed.
With -t, TAPE.tap is attached to tq0 (/dev/rmt0, the TMSCP drive) for moving
files in and out.  The system is synced before the simulator is killed.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simexpect import Sim

PROMPT = r"\n# "


def main():
    args = sys.argv[1:]
    ref = args.pop(0)
    tape = None
    if args and args[0] == "-t":
        args.pop(0)
        tape = os.path.abspath(args.pop(0))
    ini = os.path.join(ref, "session.ini")
    with open(ini, "w") as f:
        f.write("set cpu 11/70\nset cpu 4M\nset rq0 ra81\nattach rq0 211bsd.dsk\n")
        if tape:
            # /dev/rmt0 in the GENERIC kernel is the TMSCP drive, SIMH tq0
            f.write(f"attach tq0 {tape}\n")
        f.write("boot rq0\n")
    s = Sim(["pdp11", "session.ini"], ref, os.path.join(ref, "session.log"))
    try:
        s.expect(r"\n: ", 30)
        s.line("ra(0,0)unix")
        s.expect(PROMPT, 120)
        for cmd in args:
            s.line(cmd)
            m = s.expect(PROMPT, 3600)
            out = s.last_before.split("\n", 1)
            sys.stdout.write(out[1] if len(out) > 1 else "")
            sys.stdout.write("\n")
        s.line("sync; sync; sync")
        s.expect(PROMPT, 60)
    finally:
        s.close()


if __name__ == "__main__":
    main()
