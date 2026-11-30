#
# Nifty foo monopoly maker
#	Program:  Ken Arnold
#	Makefile:  K.S.
#
DESTDIR=
DATFILES=brd.dat mon.dat prop.dat
CFILES=	monop.c cards.c execute.c getinp.c houses.c jail.c misc.c morg.c \
	print.c prop.c rent.c roll.c spec.c strcmp.c trade.c
OBJS=	monop.o cards.o execute.o getinp.o houses.o jail.o misc.o morg.o \
	print.o prop.o rent.o roll.o spec.o strcmp.o trade.o
HEADERS=monop.h deck.h
BINDIR=	${DESTDIR}/usr/games
LIBDIR=	${DESTDIR}/usr/games/lib
LIB=
CFLAGS=	-O -w
SEPFLAG= -i
DAT=	brd.dat monop.dat prop.dat
CC=	cc
RM=	rm -f
CTAGS=	ctags

# 286 port: the host build leaves strings in their modules.
.c.o:
	${CC} -c ${CFLAGS} $*.c

it:	monop cards.pck

monop:	${OBJS}
	${CC} -o monop ${SEPFLAG} ${OBJS} ${LIB}

install: monop cards.pck
	${RM} ${BINDIR}/monop ${LIBDIR}/cards.pck
	install -s monop ${BINDIR}
	mv cards.pck ${LIBDIR}

new:	clean ctags monop

monop.o: ${DATFILES} monop.def
	${CC} -c ${CFLAGS} monop.c

cards.o: deck.h
	${CC} -c ${CFLAGS} cards.c

newone:
	${CC} ${SEPFLAG} -o monop ${CFLAGS} ${CFILES} ${LIB}

ctags:
	${CTAGS} ${CFILES} monop.h deck.h monop.def initdeck.c

cards.pck: initdeck cards.inp
	./initdeck

initdeck: initdeck.c deck.h
	${CC} -o initdeck ${CFLAGS} initdeck.c ${LIB}

monop.tar:
	tar crvf monop.tar ${CFILES} ${DATFILES} ${HEADERS} :rofix Makefile cards.inp initdeck.c monop.def monop.ext

clean:
	${RM} ${OBJS} monop core tags x.c x.o monop.tar initdeck cards.pck errs
	cp /dev/null strings

printall:
	-/usr/bin/eecs/pr monop.h deck.h monop.def monop.ext ${CFILES} ${DATFILES} | /usr/bin/lpr
	-/usr/bin/lpq

lint:
	lint ${CFILES} > lint.out ;
