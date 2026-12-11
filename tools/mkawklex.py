#!/usr/bin/env python3
"""mkawklex.py - adapt bin/awk/awk.lx.l (V7 lex dialect) for flex.

Transformations (build-time only; the source stays verbatim):
  * `%Start A str chc sc reg comment` -> `%s A` + `%x str ...`
    (A inclusive, the rest exclusive, as in the original).
  * The yybgin/yysvec start-state witchcraft at the top of the
    rules section becomes a yylex() wrapper in the user code
    section: first entry switches to state A, entry in state sc
    returns '}' after switching to A (the original semantics).
  * The flex-generated scanner is renamed via #define yylex so
    the wrapper can call it; yywrap() returns 1 (awk handles EOF
    itself through the returned 0).
  * `#undef input` is dropped: flex's input() has the same
    "next character of lookahead" semantics the actions want.

Usage: mkawklex.py <awk.lx.l> <output.flex>
"""
import re
import sys


def main():
    src, dst = sys.argv[1], sys.argv[2]
    s = open(src).read()

    s = s.replace("%Start A str chc sc reg comment",
                  "%s A\n%x str chc sc reg comment")

    # remove the witchcraft switch at the top of the rules section
    s, n = re.subn(
        r"\tswitch \(yybgin-yysvec-1\) \{.*?\n\t\}\n",
        "",
        s,
        flags=re.S,
    )
    assert n == 1, "witchcraft block not found: %d" % n

    # flex's input() is fine (and needed); drop the undef
    s = s.replace("#undef\tinput\t/* defeat lex */\n", "")

    # rename flex's generated yylex so ours can wrap it: put the
    # define at the end of the %{ %} prologue (flex rejects
    # directives in the definitions section proper)
    idx = s.index("\n%}\n")
    assert idx > 0
    s = s[:idx] + "\n#define yylex awk_yylex_raw\n" + s[idx:]

    # flex's input() replaces awk's custom one (which read the old
    # lex pushback stack / lexprog directly); drop awk's definition.
    s, n = re.subn(r"^input\(\)\n\{.*?\n\}\n", "", s, flags=re.S | re.M)
    assert n == 1, "custom input() not found: %d" % n

    # yylval is the bison %union member (see mkawkgram.py)
    s = s.replace("extern int\tyylval;\n", "")
    s = s.replace("extern int yylval;\n", "")
    s = s.replace("yylval =", "yylval.p =")

    # ptoken declares yytext as char[]; flex's is char *.
    s = s.replace("\textern char yytext[];\n", "")

    # append the wrapper + yywrap in the user-code section
    s += '''
#undef yylex
int yylex()
{
	static int first = 1;

	if (YY_START == sc) {
		BEGIN A;
		return ('}');
	}
	if (first) {
		first = 0;
		BEGIN A;
	}
	return (awk_yylex_raw());
}
'''
    open(dst, "w").write(s)
    print("mkawklex: wrote %s" % dst)


if __name__ == "__main__":
    main()
