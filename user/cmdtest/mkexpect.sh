#!/bin/sh
# Make cmds.out, the expected output of cmds.sh, on the PDP-11.
#
# usage: mkexpect.sh
#
# Needs the reference system of tools/pdp11 (see its README).
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

mkdir "$tmp/in"
cp "$here/cmds.sh" "$tmp/in/"
python3 -I "$top/tools/pdp11/pdprun.py" "$top/ref/pdp11" "$tmp/in" \
	"$tmp/out" 'sh cmds.sh > out/cmds.out 2>&1' > "$tmp/log" || {
	cat "$tmp/log"; exit 1; }
cp "$tmp/out/cmds.out" "$here/cmds.out"
chmod 644 "$here/cmds.out"
