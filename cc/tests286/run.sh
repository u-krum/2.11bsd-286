#!/bin/sh
# Run the 286 tests: compile each with the 286 c0 and c1, run it in QEMU
# (tools/run286), and compare what it prints and its exit status with
# what the same test did on the PDP-11 (expect/, from mkexpect.sh).
#
# usage: run.sh [-k DIR] [TEST...]	(default: every test with an expect file)
#
# -k DIR keeps each test's .i, intermediate files, .s and link products.
#
# AS and LD, if set, are the port's own assembler and linker (cc/as, cc/ld):
# the tests then run through them instead of nasm and GNU ld, which is the
# check that the whole path builds working code.
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
keep=
if [ "$1" = -k ]; then keep=$2; shift 2; fi
tests=${*:-$(cd "$here/expect" && ls *.out | sed 's/\.out$//')}
if [ -n "$AS$LD" ]; then
	[ -n "$AS" ] && [ -n "$LD" ] || { echo "run.sh: AS and LD go together"; exit 2; }
	tools="--as $AS --ld $LD"
else
	tools=
fi
c0=$here/../c0/c0
c1=$here/../c1/c1
work=${keep:-$(mktemp -d)} || exit 1
[ -n "$keep" ] || trap 'rm -rf "$work"' EXIT
mkdir -p "$work"

compile() {	# compile NAME: $here/NAME.c to $work/NAME.s
	clang -E -P -traditional-cpp -nostdinc -x c "$here/$1.c" -o "$work/$1.i" &&
	"$c0" "$work/$1.i" "$work/$1.1" "$work/$1.2" &&
	"$c1" "$work/$1.1" "$work/$1.2" "$work/$1.s"
}

compile lib || { echo "lib: does not compile"; exit 1; }
rtlib=$(ls "$here"/../lib286/*.s)	# the compiler's runtime: long helpers
pass=0 fail=0
for t in $tests; do
	if ! compile "$t" 2> "$work/$t.cerr"; then
		echo "FAIL $t: does not compile: $(head -3 "$work/$t.cerr" | tr '\n' ' ')"
		fail=$((fail+1)); continue
	fi
	python3 -I "$top/tools/run286/run286.py" $tools ${keep:+-k "$work/$t.run"} \
	    $rtlib "$work/lib.s" "$work/$t.s" > "$work/$t.out" 2> "$work/$t.rerr"
	rc=$?
	want=$(cat "$here/expect/$t.rc")
	if ! cmp -s "$work/$t.out" "$here/expect/$t.out"; then
		echo "FAIL $t: output differs from the PDP-11's"
		diff "$here/expect/$t.out" "$work/$t.out" | head -10 | sed 's/^/	/'
		cat "$work/$t.rerr" | head -3 | sed 's/^/	/'
		fail=$((fail+1))
	elif [ "$rc" != "$want" ]; then
		echo "FAIL $t: exit $rc, the PDP-11's was $want"
		fail=$((fail+1))
	else
		echo "ok   $t"
		pass=$((pass+1))
	fi
done
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
