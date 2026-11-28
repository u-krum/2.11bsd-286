# cmds.sh - commands whose output the boot test compares, line for line,
# with what the same commands printed on the PDP-11 (mkexpect.sh): diff,
# make, ar, awk and csh.  Only sh's own echo: the reference system has no /usr.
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
# csh: its language, in a script of its own
cat > t.csh <<'EOF'
set a = (one two three)
echo $#a $a[2] $a[$#a] "$a[1-2]"
@ n = 6 * 7 + 1
echo $n; @ n++; echo $n
set i = 0
while ($i < 4)
	@ i++
	if ($i == 2) continue
	echo -n "$i "
end
echo end
foreach f (alpha beta.c gamma.tar)
	switch ($f)
	case *.c:
		echo c $f:r $f:e
		breaksw
	case a*:
		echo a $f
		breaksw
	default:
		echo other $f
	endsw
end
set p = /usr/src/bin/csh/sh.c
echo $p:h $p:t $p:r $p:e
mkdir g; cd g; echo x > b.y; echo yy > a.y; echo z > c.z
echo *.y ?.z {a,b}c [a-b].*
set w = `cat *.y | sed -n '$='`
echo $w
cat a.y b.y | grep y > out; cat out
echo more >> out; sed -n '$=' < out
cd ..
alias hi 'echo hello \!*'
hi there friend
cat << END
home is $?home args $#argv
END
setenv MARK ok
sh -c 'echo $MARK'
test -d g && echo dir || echo nodir
sh -c 'exit 3'; echo status $status
(cd g; pwd); pwd
if (-e g/out && ! -z g/out) echo there
set x = abc
if ($x =~ a*c) echo match
echo hi | cat | cat | sed 's/h/H/'
( echo back > bg ) &
wait
cat bg
goto done
echo skipped
done:
exit 5
EOF
/bin/csh -f t.csh > c.out; echo csh exit $?
# the background job is announced with its process id
sed 's/^\(\[1\]\) [0-9]*$/\1 pid/' c.out
/bin/csh -fc 'set q = 5; @ q = $q * 16; echo $q; nosuch'
echo st $?
cd /; rm -r /tmp/cmds
