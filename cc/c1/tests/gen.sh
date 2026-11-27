#!/bin/sh
# Check host c0 and c1 against the PDP-11's output for gen.c.
#
# usage: gen.sh path/to/c0 path/to/c1
#
# gen.s was made on a PDP-11 running 2.11BSD (see tools/pdp11), by
# /lib/c0 and /lib/c1 from the same gen.i this script makes.
c0=${1:?usage: gen.sh c0 c1}
c1=${2:?usage: gen.sh c0 c1}
here=$(dirname "$0")
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

clang -E -P -traditional-cpp -nostdinc -x c "$here/gen.c" -o "$tmp/gen.i" || exit 1
"$c0" "$tmp/gen.i" "$tmp/t1" "$tmp/t2" || { echo "gen: c0 failed"; exit 1; }
"$c1" "$tmp/t1" "$tmp/t2" "$tmp/gen.s" || { echo "gen: c1 failed"; exit 1; }
if cmp -s "$tmp/gen.s" "$here/gen.s"; then
	echo "gen: $(wc -l < "$here/gen.s" | tr -d ' ') lines of assembly identical to the PDP-11's"
	exit 0
fi
diff "$here/gen.s" "$tmp/gen.s" | head -20
echo "gen: differs from the PDP-11's output"
exit 1
