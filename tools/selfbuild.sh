# selfbuild.sh - on the 286, build from this source tree what it can so far
# build: the toolchain, and the programs and scripts that make sources and
# data files during a build (docs/TODO.md, Phase 6).  Nothing is installed,
# and the tree is not written to.
#
# usage: sh tools/selfbuild.sh [-c expect] [objdir]
#
# from the top of the tree.  objdir is /usr/obj, made if need be.  With -c,
# each tool is compared with the one installed, and what each helper made
# with the files in expect/NAME, which the host made (selfbuild.py).
#
# For the 286's shell, which has neither functions nor $(...).

expect=
case $1 in
-c)	expect=$2
	shift; shift ;;
esac
OBJ=${1-/usr/obj}
T=`pwd`
if [ ! -f $T/tools/selfbuild.sh ]; then
	echo "selfbuild: run it from the top of the source tree" >&2
	exit 2
fi
[ -d $OBJ ] || mkdir $OBJ || exit 1

# ex's sources, as user/Makefile's EXSRC
EXSRC="ex ex_addr ex_cmds ex_cmds2 ex_cmdsub ex_data ex_extern
ex_get ex_io ex_put ex_re ex_set ex_subr ex_tagio ex_temp ex_tty ex_unix
ex_v ex_vadj ex_vget ex_vmain ex_voper ex_vops ex_vops2 ex_vops3 ex_vput
ex_vwind printf"

bad=
# yacc first: the grammars after it are its work
for name in yacc lex cpp c0 c1 as ld cc \
	mkstr bsmkstr awkproc sm strfile initdeck errlst mksys mkconf scanner
do
	d=$OBJ/$name
	rm -rf $d
	mkdir $d || exit 1
	cd $d
	ok=built
	installed=		# a tool's: what cc286 built on the host
	case $name in
	yacc)	installed=/usr/bin/yacc
		for f in y1.c y2.c y3.c y4.c dextern files; do
			cp $T/usr.bin/yacc/$f $f || ok=FAILED
		done
		cc -o yacc y1.c y2.c y3.c y4.c || ok=FAILED ;;
	lex)	installed=/usr/bin/lex
		for f in lmain.c parser.y sub1.c sub2.c header.c ldefs.c once.c
		do
			cp $T/usr.bin/lex/$f $f || ok=FAILED
		done
		yacc parser.y && mv y.tab.c lexgram.c || ok=FAILED
		cc -Dunix -I. -o lex lmain.c lexgram.c sub1.c sub2.c header.c ||
			ok=FAILED ;;
	cpp)	installed=/lib/cpp
		for f in cpp.c cpy.y yylex.c; do
			cp $T/cc/cpp/$f $f || ok=FAILED
		done
		yacc cpy.y && mv y.tab.c cpy.c || ok=FAILED
		cc -Dunix=1 -DFLEXNAMES -I. -o cpp cpp.c cpy.c || ok=FAILED ;;
	c0)	installed=/lib/c0
		for f in c00.c c01.c c02.c c03.c c04.c c05.c c0.h host.h; do
			cp $T/cc/c0/$f $f || ok=FAILED
		done
		cc -o c0 c00.c c01.c c02.c c03.c c04.c c05.c || ok=FAILED ;;
	c1)	installed=/lib/c1
		for f in c10.c c11.c c12.c c13.c cvopt.c optable c1.h host.h; do
			cp $T/cc/c1/$f $f || ok=FAILED
		done
		# its tables, from optable, by the program that does that
		cc -o cvopt cvopt.c && ./cvopt optable table.c || ok=FAILED
		cc -I. -o c1 c10.c c11.c c12.c c13.c table.c || ok=FAILED ;;
	as)	installed=/bin/as
		for f in as.c ins.c obj.c as.h; do
			cp $T/cc/as/$f $f || ok=FAILED
		done
		cc -o as as.c ins.c obj.c || ok=FAILED ;;
	ld)	installed=/bin/ld
		cp $T/cc/ld/ld.c ld.c && cc -o ld ld.c || ok=FAILED ;;
	cc)	installed=/bin/cc
		cp $T/bin/cc.c cc.c && cc -o cc cc.c || ok=FAILED ;;
	mkstr)	# ex's error messages, taken out of its sources
		files=
		for f in $EXSRC; do
			cp $T/ucb/ex/$f.c $f.c || ok=FAILED
			files="$files $f.c"
		done
		mkdir x
		cp $T/ucb/mkstr.c mkstr.c && cc -o mkstr mkstr.c &&
			./mkstr exstrings x/ $files || ok=FAILED ;;
	bsmkstr) # battlestar's descriptions, by its own mkstr
		for f in mkstr globals dayfile nightfile; do
			cp $T/games/battlestar/$f.c $f.c || ok=FAILED
		done
		cc -o mkstr mkstr.c || ok=FAILED
		for f in globals dayfile nightfile; do
			./mkstr - battle_strings xx $f.c || ok=FAILED
		done ;;
	awkproc) # awk's table of procedures
		cp $T/bin/awk/*.[ch] . && cp $T/bin/awk/*.def . &&
			cp $T/bin/awk/awk.g.y . || ok=FAILED
		yacc -d awk.g.y && cp y.tab.h awk.h &&
			cc -I. -o proc proc.c token.c &&
			./proc >proctab.c || ok=FAILED ;;
	sm)	# warp's star maps
		cp $T/games/warp/sm.c $T/games/warp/config.h . &&
			cc -I. -o sm sm.c || ok=FAILED
		for n in 0 1 2 3 4 5 6 7; do
			./sm <$T/games/warp/smp.$n >smap.$n || ok=FAILED
		done ;;
	strfile) # fortune's data, by its own program
		for f in strfile.c strfile.h rnd.c; do
			cp $T/games/fortune/$f $f || ok=FAILED
		done
		cp $T/games/fortune/scene fortunes &&
			echo "%-" >>fortunes &&
			cat $T/games/fortune/obscene >>fortunes &&
			cc -I. -o strfile strfile.c rnd.c &&
			./strfile -s fortunes fortunes.dat || ok=FAILED ;;
	initdeck) # monop's cards, by its own program
		for f in initdeck.c deck.h cards.inp; do
			cp $T/games/monop/$f $f || ok=FAILED
		done
		cc -I. -o initdeck initdeck.c && ./initdeck || ok=FAILED ;;
	errlst)	# the error messages, by mkerrlst
		mkerrlst -o syserrlst || ok=FAILED ;;
	mksys)	# libc's system call stubs
		mkdir out
		sh $T/lib/libc/i286/sys/mksys.sh $T/include/syscall.h out ||
			ok=FAILED ;;
	mkconf)	# the kernel's configured sources, and its version
		mkdir tools conf
		cp $T/sys/tools/mkconf.sh $T/sys/tools/confread.sh \
			$T/sys/tools/newvers.sh tools &&
			cp $T/sys/conf/I286 $T/sys/conf/param.c \
			$T/sys/conf/ioconf.c conf &&
			sh tools/mkconf.sh conf/I286 conf gen &&
			sh tools/newvers.sh conf/I286 count vers.c ||
			ok=FAILED ;;
	scanner) # awk's scanner, by lex
		lex -t $T/bin/awk/awk.lx.l >awk.lx.c || ok=FAILED ;;
	esac

	if [ $ok = built -a x$expect != x ]; then
		ok=same
		E=$expect/$name
		case $name in
		initdeck)
			# initdeck writes its two DECKs whole, and with them
			# where in its memory it had their offsets (bytes 7,
			# 8, 15 and 16, which monop overwrites)
			[ `wc -c <cards.pck` -eq `wc -c <$E/cards.pck` ] ||
				ok=DIFFERS
			[ -z "`cmp -l cards.pck $E/cards.pck | awk '$1 != 7 && $1 != 8 && $1 != 15 && $1 != 16'`" ] ||
				ok=DIFFERS ;;
		mkstr)	for f in exstrings $EXSRC; do
				[ $f = exstrings ] || f=x/$f.c
				cmp $f $E/$f || ok=DIFFERS
			done ;;
		mksys)	for f in `cd $E/out; echo *`; do
				cmp out/$f $E/out/$f || ok=DIFFERS
			done ;;
		mkconf)	for f in `cd $E/gen; echo *`; do
				cmp gen/$f $E/gen/$f || ok=DIFFERS
			done
			# the version has the date in it
			grep '(I286) #1: ' vers.c >/dev/null || ok=DIFFERS ;;
		*)	if [ x$installed != x ]; then
				cmp $name $installed || ok=DIFFERS
			else
				for f in `cd $E; echo *`; do
					cmp $f $E/$f || ok=DIFFERS
				done
			fi ;;
		esac
	fi
	echo $name $ok
	case $ok in
	FAILED|DIFFERS) bad="$bad $name" ;;
	esac
done

cd $T
if [ x"$bad" != x ]; then
	echo "selfbuild: not right:$bad"
	exit 1
fi
echo built all, in $OBJ
