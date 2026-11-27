#!/usr/bin/env python3
"""List calls whose result may depend on argument evaluation order.

usage: argorder.py FILE.c...

The PDP-11 Ritchie compiler evaluates function arguments right to left;
modern compilers need not.  Code written against it can depend on that
order without any compiler warning: c0's cbranch(pexpr(1), brklab=isn++,
0) numbered labels correctly only because brklab=isn++ ran first.

This prints every call with two or more arguments where some argument
contains a call, ++, -- or an assignment.  Most are harmless (one side
effect, nothing else reading what it changes); each needs reading, not
fixing.  Comments, strings and character constants are skipped, so
line numbers are exact.
"""
import re
import sys

KEYWORDS = {"if", "while", "for", "switch", "return", "sizeof"}
IMPURE = re.compile(r"\w\s*\(|\+\+|--|[^=!<>]=[^=]")


def blank(src):
    """src with comments, strings and char constants blanked, same length."""
    out, i, n = [], 0, len(src)
    while i < n:
        if src.startswith("/*", i):
            j = src.index("*/", i + 2) + 2
            out.append(re.sub(r"[^\n]", " ", src[i:j]))
            i = j
        elif src[i] in "\"'":
            q, j = src[i], i + 1
            while src[j] != q:
                j += 2 if src[j] == "\\" else 1
            j += 1
            out.append(q + re.sub(r"[^\n]", " ", src[i + 1:j - 1]) + q)
            i = j
        else:
            out.append(src[i])
            i += 1
    return "".join(out)


def scan(path):
    src = open(path).read()
    clean = blank(src)
    for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", clean):
        if m.group(1) in KEYWORDS:
            continue
        i, depth, args, cur = m.end(), 1, [], ""
        while depth:
            c = clean[i]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    break
            if c == "," and depth == 1:
                args.append(cur)
                cur = ""
            else:
                cur += c
            i += 1
        args.append(cur)
        if len(args) >= 2 and any(IMPURE.search(a) for a in args):
            line = clean.count("\n", 0, m.start()) + 1
            text = " ".join(src[m.start():i + 1].split())
            print(f"{path}:{line}: {text[:160]}")


if __name__ == "__main__":
    for p in sys.argv[1:]:
        scan(p)
