#!/bin/sh
#
# Compile every kernel header by itself, then compile the include set of
# every upstream sys/sys source through this repository's complete front end.
#
# usage: sh header-deps.sh

HERE=`cd \`dirname "$0"\` && pwd`
ROOT=`cd "$HERE/.." && pwd`
CC=$ROOT/cc
CPP=$CC/cpp/cpp
C0=$CC/c0/c0
C1=$CC/c1/c1
AS=$CC/as/as
OUT=$HERE/build/header-deps
INC=$HERE/build/include

rm -rf "$OUT"
mkdir -p "$OUT" "$INC" "$HERE/build/gen" || exit 1
# rm first: ln -sf onto a link to a directory makes a link inside it
rm -f "$INC/sys" "$INC/machine"
ln -s ../../h "$INC/sys"
ln -s ../../ia16 "$INC/machine"

prereq() {
	case $1 in
	namei)		echo dir ;;
	proc)		echo time resource ;;
	resource)	echo time ;;
	sysctl)		echo time resource file inode text proc vm map ;;
	tty)		echo ioctl ;;
	esac
}

fail=0
compile() {
	unit=$1
	input=$OUT/$unit.c
	base=$OUT/$unit
	if ! "$CPP" -P -DKERNEL "-I$INC" "-I$HERE" "-I$HERE/build/gen" \
	    "$input" "$base.i" > "$base.log" 2>&1 ||
	   ! "$C0" "$base.i" "$base.1" "$base.2" >> "$base.log" 2>&1 ||
	   ! "$C1" "$base.1" "$base.2" "$base.s" >> "$base.log" 2>&1 ||
	   ! "$AS" -o "$base.o" "$base.s" >> "$base.log" 2>&1; then
		echo "FAIL $unit: does not compile"
		sed -n '1,5p' "$base.log" | sed 's/^/    /'
		fail=1
	fi
}

headers=0
for f in "$HERE"/h/*.h; do
	h=`basename "$f" .h`
	case $h in
	ingreslock|uba) continue ;;	# configured-out PDP-specific interfaces
	esac
	{
		echo '#include <sys/param.h>'
		for p in `prereq "$h"`; do
			echo "#include <sys/$p.h>"
		done
		echo "#include <sys/$h.h>"
	} > "$OUT/h_$h.c"
	compile "h_$h"
	headers=`expr "$headers" + 1`
done

portname() {
	n=`echo "$1" | tr -d '"<>'`
	base=`basename "$n"`
	case $n in
	../machine/*|machine/*|../pdp/*)
		[ -f "$HERE/ia16/$base" ] && echo "machine/$base" ;;
	../*|*/*/*)
		;;
	*)
		if [ -f "$HERE/h/$base" ]; then
			echo "sys/$base"
		elif [ -f "$HERE/$base" ]; then
			echo "$base"
		fi
		;;
	esac
}

sources=0
missing=
for src in "$HERE"/sys/*.c; do
	s=`basename "$src" .c`
	case $s in
	ingreslock) continue ;;		# NINGRES is always zero
	esac
	unit=$OUT/s_$s.c
	: > "$unit"
	for inc in `sed -n 's/^#[ 	]*include[ 	]*\([<"][^>"]*[>"]\).*/\1/p' "$src"`; do
		p=`portname "$inc"`
		if [ -n "$p" ]; then
			echo "#include <$p>" >> "$unit"
		else
			missing="$missing
`echo "$inc" | tr -d '"<>'`"
		fi
	done
	compile "s_$s"
	sources=`expr "$sources" + 1`
done

echo "header-deps: $headers headers alone, $sources kernel include sets"
echo "not supplied yet:"
echo "$missing" | sed '/^$/d' | sort | uniq -c |
	sort -rn | awk '{ printf "  %-24s %d source(s)\n", $2, $1 }'
if [ "$fail" -ne 0 ]; then
	echo "header-deps: FAILED" >&2
	exit 1
fi
echo "ok: every header and every kernel include set compiles through as."
