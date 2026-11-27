#!/bin/sh
# Make the expected results of the 286 tests on the PDP-11.
#
# usage: mkexpect.sh [TEST...]	(default: every test)
#
# Each test is compiled there by 2.11BSD's own cc with lib.c and
# pdpout.c, and run; what it prints and its exit status become
# expect/TEST.out and expect/TEST.rc.  The PDP-11's int, char and
# unsigned are the 286's, so a correct 286 compiler prints the same.
# Needs the reference system of tools/pdp11 (see its README).
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
tests=${*:-$(cd "$here" && ls *.c | sed -n '/^lib\.c$/d; /^pdpout\.c$/d; s/\.c$//p')}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

mkdir "$tmp/in"
cp "$here/lib.c" "$here/pdpout.c" "$tmp/in/"
: > "$tmp/in/run.sh"
for t in $tests; do
	cp "$here/$t.c" "$tmp/in/"
	echo "cc -o $t $t.c lib.c pdpout.c && ./$t > out/$t.out; echo \$? > out/$t.rc" >> "$tmp/in/run.sh"
done
python3 -I "$top/tools/pdp11/pdprun.py" "$top/ref/pdp11" "$tmp/in" "$tmp/out" 'sh run.sh' > "$tmp/log" || {
	cat "$tmp/log"; exit 1; }
mkdir -p "$here/expect"
for t in $tests; do
	[ -f "$tmp/out/$t.rc" ] || { echo "$t: no result from the PDP-11"; cat "$tmp/log"; exit 1; }
	cp "$tmp/out/$t.out" "$tmp/out/$t.rc" "$here/expect/"
	chmod 644 "$here/expect/$t.out" "$here/expect/$t.rc"
	echo "$t: exit $(cat "$tmp/out/$t.rc"), $(wc -l < "$tmp/out/$t.out" | tr -d ' ') lines"
done
