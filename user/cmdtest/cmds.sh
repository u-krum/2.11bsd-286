# cmds.sh - commands whose output the boot test compares, line for line,
# with what the same commands printed on the PDP-11 (mkexpect.sh): diff,
# make, ar and awk.  Only sh's own echo: the reference system has no /usr.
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
(echo 'ann 31 3.5 x9'; echo 'bob 7 -2 yy'; echo 'cid 100 0.25 Z'; echo; echo 'dee 5 8 q_1') > d
awk '{ print NR, NF, $1, $2 + $3 }' d
awk 'BEGIN { s = 0 } NF > 0 { s += $2; n++ } END { print s, n, s / n }' d
awk '/^[a-c]/ && $2 > 10 { printf "%-4s|%5d|%7.2f|%x\n", $1, $2, $3, $2 }' d
awk '$4 ~ /[0-9]$/ || $4 !~ /[^A-Z]/ { print $4 }' d
awk '/bob/,/cid/ { print substr($1, 2), index($0, "y"), length($4) }' d
awk -F: '{ n = split($0, a, " "); print n, a[1], a[n], sprintf("[%s]", $1) }' d
awk '{ c[length($1)]++; w = w $1 } END { for (i in c) print i, c[i]; print w }' d
awk '{ for (i = NF; i > 0; i--) {
		if ($i == "-2")
			break
		printf "%s ", $i
	}
	print "" }' d
awk 'NR == 2 { next } NR == 4 { exit } { $2 = $2 * 2; print }' d
awk 'BEGIN { i = 0; while (++i < 6) { x = x i; y = i++ }; print x, y, i }' < /dev/null
awk 'BEGIN { print sqrt(2), log(10), exp(2), int(7.9), 7 % 3, 2 / 3
	OFS = "-"; ORS = ";\n"; print 100000 * 3, 1.5e3, -17 / 4 }' < /dev/null
awk '{ if ($2 < $3) print "lt", $1; else if ($1 > "bz") print "gt", $1 }' d
# an awk of only BEGIN still reads its input, as this one's age does
echo '{ print $1 > "p.out" } END { print NR > "p.out" }' > p.awk
awk -f p.awk d; cat p.out
awk '{ print' d; echo st $?
cd /; rm -r /tmp/cmds
