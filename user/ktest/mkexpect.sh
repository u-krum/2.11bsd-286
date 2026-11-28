#!/bin/sh
# Make ktest.out, what ktest should print, on the PDP-11: 2.11BSD's own
# cc compiles it there, and 2.11BSD's own kernel answers it.
#
# usage: mkexpect.sh
#
# The reference system has no /usr, so the sources are preprocessed here,
# by the port's cpp (2.11BSD's), with the PDP-11's headers: /usr/include
# as the distribution installed it, and the kernel's own sys and machine
# headers as they were imported, before the port changed them.
#
# Needs the reference system of tools/pdp11 (see its README), and
# cc/cpp/cpp.
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
# the commit that imported 2.11BSD's kernel sources verbatim
import=378cc96
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

mkdir "$tmp/in" "$tmp/up" "$tmp/inc"
(cd "$top" && git archive $import sys/h sys/pdp) | tar xf - -C "$tmp/up" ||
	exit 1
ln -s "$top"/include/* "$tmp/inc/"
rm -f "$tmp/inc/sys" "$tmp/inc/machine"
ln -s ../up/sys/h "$tmp/inc/sys"
ln -s ../up/sys/pdp "$tmp/inc/machine"
# /usr/include's links into sys
for h in errno signal syslog; do
	[ -e "$tmp/inc/$h.h" ] || ln -s "sys/$h.h" "$tmp/inc/$h.h"
done
for f in "$here"/*.c; do
	(cd "$here" && "$top/cc/cpp/cpp" -P -Dpdp11 -I. -I"$tmp/inc" \
		"$(basename "$f")" "$tmp/in/$(basename "$f")") || exit 1
done
# A watchdog, so that a part that hangs ends the run with what it
# printed.  (The reference root has no sleep or tail.)
mkdir "$tmp/in/wd"
cat > "$tmp/in/wd.src" <<'END'
int	pid;

expire()
{
	write(2, "watchdog: ktest hung\n", 21);
	killpg(pid, 9);
}

main(argc, argv)
	char **argv;
{
	int status;

	if ((pid = fork()) == 0) {
		setpgrp(0, getpid());
		execv(argv[1], argv + 1);
		_exit(127);
	}
	signal(14, expire);
	alarm(240);
	while (wait(&status) != pid)
		;
	exit(status ? 1 : 0);
}
END
rmdir "$tmp/in/wd"
cat > "$tmp/in/run.sh" <<'END'
mv wd.src /tmp/wd.c
# separate I and D, as a program is on the 286
if cc -i -o ktest *.c > out/cc.log 2>&1; then
	(cd /tmp && cc -o wd wd.c)
	cp ktest /tmp/ktest
	/tmp/wd /tmp/ktest > out/ktest.out
	echo $? > out/ktest.rc
	cat out/ktest.out
	rm -f /tmp/ktest /tmp/wd /tmp/wd.c
fi
END
# on a copy of the disk, so that a run cut short leaves the reference alone
mkdir "$tmp/ref"
disk=$top/ref/pdp11/211bsd-clean.dsk
[ -f "$disk" ] || disk=$top/ref/pdp11/211bsd.dsk
cp "$disk" "$tmp/ref/211bsd.dsk" || exit 1
python3 -I "$top/tools/pdp11/pdprun.py" "$tmp/ref" "$tmp/in" "$tmp/out" 'sh run.sh' > "$tmp/log" || {
	cat "$tmp/log"; exit 1; }
cat "$tmp/out/cc.log"
[ -f "$tmp/out/ktest.out" ] || { echo "no result from the PDP-11"; ls -l "$tmp/out"; cat "$tmp/log"; exit 1; }
cp "$tmp/out/ktest.out" "$here/ktest.out"
if [ "$(cat "$tmp/out/ktest.rc")" != 0 ]; then
	echo "ktest failed or hung; it got as far as:"
	tail -15 "$here/ktest.out"
	exit 1
fi
chmod 644 "$here/ktest.out"
echo "ktest: exit $(cat "$tmp/out/ktest.rc"), $(wc -l < "$here/ktest.out" | tr -d ' ') lines"
