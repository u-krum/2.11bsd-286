# cmds.sh - commands whose output the boot test compares, line for line,
# with what the same commands printed on the PDP-11 (mkexpect.sh): diff,
# make and ar.  Only sh's own echo: the reference system has no /usr.
mkdir /tmp/cmds; cd /tmp/cmds
(echo a; echo b; echo c) > o; (echo a; echo B; echo c; echo d) > n
diff o n; echo st $?
mkdir x y; cp o x/f; cp n y/f; cp o x/g; diff -r x y; echo st $?
diff -c o n | sed 1,2d; echo st $?
diff -e o n; echo st $?
echo 'all: out' > Makefile
echo 'out: o n' >> Makefile
echo '	cat o n > out' >> Makefile
echo '	@echo made' >> Makefile
make; echo st $?
make; echo st $?
rm out
make -n; echo st $?
make nothing; echo st $?
ar rc l.a o n; echo st $?; ar t l.a; ar p l.a o | cmp - o && echo extracted
ar d l.a o; ar t l.a
cd /; rm -r /tmp/cmds
