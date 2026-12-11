#!/usr/bin/env python3
"""mkawkgram.py - adapt awk.g.y for bison's typed values.

The 1982 grammar has no %union: $$/$n are int in Berkeley yacc,
where int and pointer are the same size. On LP64 that truncates
every NODE* passing through the parser stack. Emit a copy with
%union { void *p; } and %type <p> for every token and
nonterminal (int-valued tokens ride along in the pointer member;
their uses convert back implicitly). The tree file stays verbatim
for Berkeley yacc, which has no %union.

Usage: mkawkgram.py <awk.g.y> <output>
"""
import re
import sys


def main():
    src, dst = sys.argv[1], sys.argv[2]
    lines = open(src).read().splitlines(keepends=True)

    tokens = []
    for line in lines:
        if line.startswith(("%token", "%left", "%right", "%nonassoc")):
            line = re.sub(r"/\*.*?\*/", "", line)
            for t in line.split()[1:]:
                if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", t) and t not in tokens:
                    tokens.append(t)

    pct = [i for i, l in enumerate(lines) if l.startswith("%%")]
    nonterms = []
    for line in lines[pct[0] + 1:pct[1]]:
        m = re.match(r"^([a-z][a-z0-9_]*)\s*:", line)
        if m and m.group(1) not in nonterms:
            nonterms.append(m.group(1))

    decl = ["%union { void *p; }\n"]
    for group in (tokens, nonterms):
        for i in range(0, len(group), 8):
            decl.append("%type <p> " + " ".join(group[i:i + 8]) + "\n")

    # insert before the %{ prologue that follows the declarations
    at = next(i for i, l in enumerate(lines) if l.startswith("%{"))
    out = lines[:at] + decl + lines[at:]
    open(dst, "w").writelines(out)
    print("mkawkgram: %d tokens, %d nonterminals" % (len(tokens), len(nonterms)))


if __name__ == "__main__":
    main()
