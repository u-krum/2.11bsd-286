#!/bin/sh
# Check c0's constant folding against the 16-bit answers in fold.c.
#
# usage: fold.sh path/to/c0
#
# c0 writes a word-sized constant initializer as SINIT (220), the
# operator byte, 0376, then the word low byte first.  fold.c has only
# such initializers, in order, each followed by its expected value.

c0=${1:?usage: fold.sh c0}
here=$(dirname "$0")
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

clang -E -P -traditional-cpp -nostdinc -x c "$here/fold.c" -o "$tmp/fold.i" || exit 1
"$c0" "$tmp/fold.i" "$tmp/t1" "$tmp/t2" || { echo "fold: c0 failed"; exit 1; }

# 0334 0376 = SINIT followed by the operator marker
od -An -v -tu1 "$tmp/t1" | tr -s ' \n' '\n\n' | grep -v '^$' |
awk 'prev2==220 && prev1==254 { want=1 }
     { if (want==1) { lo=$1; want=2 } else if (want==2) { printf "%06o\n", lo+256*$1; want=0 }
       prev2=prev1; prev1=$1 }' > "$tmp/got"

sed -n "/^int/s/.*\/\* *\([0-7]\{7\}\).*/\1/p" "$here/fold.c" | sed "s/^0//" > "$tmp/want"
paste -d' ' "$tmp/want" "$tmp/got" > "$tmp/pair"
names=$(sed -n 's/^int[[:space:]]*\([a-z0-9]*\).*/\1/p' "$here/fold.c")

n=0 bad=0
for name in $names; do
	n=$((n+1))
	set -- $(sed -n "${n}p" "$tmp/pair")
	if [ "$1" != "$2" ]; then
		echo "fold: $name: want $1 got ${2:-nothing}"
		bad=$((bad+1))
	fi
done
[ "$(wc -l < "$tmp/got")" -eq "$n" ] || { echo "fold: expected $n values, got $(wc -l < "$tmp/got")"; bad=$((bad+1)); }
[ $bad -eq 0 ] && echo "fold: $n constants ok"
exit $bad
