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

# No set -e: the 286's shell leaves at any command that fails, a test before
# || or in an if among them.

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

[ -d "$OUT" ] || mkdir "$OUT" || exit 1

# The templates, with the names config's sed substituted in each.  This
# runs under the 286's own shell too, which has neither functions nor
# ${name%pattern}.
for t in param ioconf; do
	case $t in
	param)	names="MAXUSERS NBUF LINEHZ TIMEZONE DST" ;;
	ioconf)	names="ROOTDEV SWAPDEV PIPEDEV DUMPDEV DUMPLO DUMPROUTINE" ;;
	esac
	script=
	for name in $names; do
		value=`sh tools/confread.sh "$CONF" $name` || exit 1
		case $value in
		*[/\&]*)
			echo "mkconf: $name's value $value has a / or &" >&2
			exit 1 ;;
		esac
		script="$script -e s/%$name%/$value/g"
	done
	# shellcheck disable=SC2086
	sed $script "$TEMPLATES/$t.c" > "$OUT/$t.c.tmp" || exit 1
	if grep '%[A-Z][A-Z0-9]*%' "$OUT/$t.c.tmp" >&2; then
		echo "mkconf: $TEMPLATES/$t.c has a value $CONF does not supply" >&2
		rm -f "$OUT/$t.c.tmp"
		exit 1
	fi
	mv "$OUT/$t.c.tmp" "$OUT/$t.c" || exit 1
done

for d in $DEVICES; do
	h=`expr "$d" : '\([^:]*\):'`
	n=`expr "$d" : '[^:]*:\(.*\)'`
	count=`sh tools/confread.sh "$CONF" $n` || exit 1
	# nor [!...]: what is left without the digits says
	rest=`echo "x$count" | sed 's/[0-9]//g'`
	if [ x"$count" = x -o "$rest" != x ]; then
		echo "mkconf: $n is $count in $CONF, not a count" >&2
		exit 1
	fi
	echo "#define	$n	$count" > "$OUT/$h.h" || exit 1
done
