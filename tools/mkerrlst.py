#!/usr/bin/env python3
"""mkerrlst.py - write 2.11BSD's error message file for the 286.

usage: python3 tools/mkerrlst.py <errlst.c> <output>

2.11BSD keeps the system's error messages out of every program's data
space: strerror() and perror() read them from /etc/syserrlst
(libc/gen/syserrlst.c), which mkerrlst(1) writes from liberrlst's
sys_errlist[]. mkerrlst is a 286 program, and the root file system is made
on the host before anything runs, so this writes the same file here:

    struct ERRLSTHDR    magic 012345, maxmsgnum, maxmsglen, pad[5]: shorts
    struct ERRLST[n]    the message's offset in the file (an off_t, a long,
                        low word first) and its length (an int)
    the messages        each followed by a newline

with the 286's sizes (include/errlst.h, usr.bin/mkerrlst/mkerrlst.c). The
boot test checks it against what the real mkerrlst writes on the 286.
"""

import re
import struct
import sys

ERRMAGIC = 0o12345


def messages(path):
    text = open(path).read()
    body = text[text.index("sys_errlist[]"):]
    body = body[body.index("{") + 1:body.index("};")]
    out = []
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', body):
        out.append(m.group(1).encode("latin-1").decode("unicode_escape"))
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: mkerrlst.py errlst.c output")
    msgs = [m.encode("latin-1") for m in messages(sys.argv[1])]
    hdr = struct.pack("<8h", ERRMAGIC, len(msgs) - 1,
                      max(len(m) for m in msgs), 0, 0, 0, 0, 0)
    off = len(hdr) + 6 * len(msgs)
    index = b""
    for m in msgs:
        index += struct.pack("<lh", off, len(m))
        off += len(m) + 1
    with open(sys.argv[2], "wb") as f:
        f.write(hdr + index + b"".join(m + b"\n" for m in msgs))


if __name__ == "__main__":
    main()
