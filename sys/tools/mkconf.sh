#!/bin/sh
# mkconf.sh - write the kernel's configured sources from the machine's
# configuration: what 2.11BSD's sys/conf/config wrote into the machine
# directory, for this machine.
#
# usage: sh tools/mkconf.sh <conf-file> <template dir> <output dir>
#
#   param.c    the template's %MAXUSERS%, %NBUF%, %LINEHZ%, %TIMEZONE% and
#              %DST% substituted, as config did
#   ioconf.c   the template's %ROOTDEV%, %SWAPDEV%, %PIPEDEV%, %DUMPDEV%,
#              %DUMPLO% and %DUMPROUTINE%, as config did
#   fd.h ...   one header per configured driver, defining its count, which
#              conf.c and the driver include - config's rk.h, xp.h and the
#              rest. DEVICES below is the list.
#
# config also copied PDP-11 boot blocks, spl edits and a makefile; none of
# that applies here (docs/PORT.md 3.6). A %NAME% left over in a template
# means it wants a value this script does not know about, and the build
# fails rather than compiling it.

set -e

CONF=$1
TEMPLATES=$2
OUT=$3

if [ -z "$CONF" ] || [ -z "$TEMPLATES" ] || [ -z "$OUT" ]; then
	echo "usage: $0 <conf-file> <template dir> <output dir>" >&2
	exit 2
fi

# header:COUNT for each driver in sys/i286/conf.c's switches.
DEVICES="fd:NFD hd:NHD bk:NBK ingres:NINGRES pty:NPTY sl:NSL tb:NTB \
	ne:NNE loop:NLOOP ether:NETHER imp:NIMP hy:NHY"

mkdir -p "$OUT"

# subst <template> <output> NAME...: config's sed
subst() {
	template=$1
	output=$2
	shift 2
	sed=
	for name in "$@"; do
		value=`sh tools/confread.sh "$CONF" $name`
		case $value in
		*[/\&]*)
			echo "mkconf: $name's value $value has a / or &" >&2
			exit 1 ;;
		esac
		sed="$sed -e s/%$name%/$value/g"
	done
	# shellcheck disable=SC2086
	sed $sed "$template" > "$output.tmp"
	if grep -n '%[A-Z][A-Z0-9]*%' "$output.tmp" >&2; then
		echo "mkconf: $template has a value $CONF does not supply" >&2
		rm -f "$output.tmp"
		exit 1
	fi
	mv "$output.tmp" "$output"
}

subst "$TEMPLATES/param.c" "$OUT/param.c" MAXUSERS NBUF LINEHZ TIMEZONE DST
subst "$TEMPLATES/ioconf.c" "$OUT/ioconf.c" \
	ROOTDEV SWAPDEV PIPEDEV DUMPDEV DUMPLO DUMPROUTINE

for d in $DEVICES; do
	h=${d%%:*}
	n=${d##*:}
	count=`sh tools/confread.sh "$CONF" $n`
	case $count in
	''|*[!0-9]*)
		echo "mkconf: $n is $count in $CONF, not a count" >&2
		exit 1 ;;
	esac
	printf '#define\t%s\t%s\n' "$n" "$count" > "$OUT/$h.h"
done
