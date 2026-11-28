#!/bin/sh
# confread.sh - read one parameter out of a config(5) machine file.
#
# usage: sh tools/confread.sh <conf-file> <name>
#
# 2.11BSD's own sys/conf/config does this and a great deal more: it parses the
# file, expands makedev()/NODEV, generates conf.c, conf.h and ioconf.c, and
# leaves a machine directory to build in. That needs a PDP-11-shaped toolchain
# to be useful and is not wired up yet (docs/PORT.md). This is the smallest
# piece of it that the build actually wants today: one flat `name value` pair
# out of the file, so the machine's identity comes from its configuration
# rather than being written down twice.
#
# An uncommented line is `name value  # comment`, tabs optional. A commented
# line starts with `#` and is not a setting - which is how config(5) marks a
# default the machine does not use, and why matching on the name alone would
# pick up GENERIC's commented PST timezone instead of this machine's.
#
# The value comes back exactly as written, quotes included, and nothing is
# expanded: makedev(10,0), NODEV and a quoted string are all returned verbatim.
# Nothing in the build needs them expanded yet.

CONFFILE=$1
WANT=$2

if [ -z "$CONFFILE" ] || [ -z "$WANT" ]; then
	echo "usage: $0 <conf-file> <name>" >&2
	exit 2
fi

if [ ! -r "$CONFFILE" ]; then
	echo "confread: cannot read $CONFFILE" >&2
	exit 1
fi

# `break`, not `exit`: this loop is the right-hand side of a pipeline, so it
# runs in a subshell and an exit here would only end the subshell and leave
# the script to fall through to its own failure exit below.
value=`sed -e 's/#.*//' "$CONFFILE" | while read -r name rest; do
	if [ "$name" = "$WANT" ]; then
		printf '%s' "$rest" | sed -e 's/[ 	]*$//'
		break
	fi
done`

if [ -z "$value" ]; then
	echo "confread: $WANT is not set in $CONFFILE" >&2
	exit 1
fi

echo "$value"