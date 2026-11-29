#!/bin/sh
# newvers.sh - write vers.c, the kernel's version string, as 2.11BSD's
# sys/conf/newvers.sh does at every kernel link.
#
# usage: sh tools/newvers.sh <conf> <countfile> <vers.c>
#
# Upstream's string is two lines - "2.11 BSD UNIX #n: <date>" and then
# "    user@host:dir" - and ends in a newline, and startup() prints it as
# "\n%s\n", which is four lines of a 25-line screen. Here it is the first
# line alone, with the configuration's IDENT in it, and no newline of its
# own, so startup()'s printf prints it as a blank line and one line of text.
# The build count is kept in <countfile>, as upstream keeps it in `version'.

CONF=$1
COUNT=$2
OUT=$3

if [ -z "$CONF" ] || [ -z "$COUNT" ] || [ -z "$OUT" ]; then
	echo "usage: $0 <conf> <countfile> <vers.c>" >&2
	exit 2
fi

ident=`sh tools/confread.sh "$CONF" IDENT` || exit 1
n=0
[ -r "$COUNT" ] && n=`cat "$COUNT"`
n=`expr $n + 1`
echo $n > "$COUNT"
printf 'char version[] = "2.11 BSD UNIX (%s) #%d: %s";\n' \
	"$ident" "$n" "`date`" > "$OUT"
