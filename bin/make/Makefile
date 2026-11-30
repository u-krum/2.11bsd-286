# Description file for the Make command
# Makefile 4.5 94/1/3

OBJECTS=ident.o main.o doname.o misc.o files.o dosys.o gram.o 
LIBES= 
LINT=	lint -ps
CFLAGS=	-O -I. -I../ar
SEPFLAG= -i

# 286 port: the host build leaves strings in their modules.
.c.o:
	${CC} ${CFLAGS} -c $*.c

all:	make

make:	${OBJECTS}
	${CC} -o make ${CFLAGS} ${SEPFLAG} ${OBJECTS} ${LIBES}

${OBJECTS}:  defs

clean:
	-rm -f *.o gram.c make a.out errs x.c xs.c strings

install: make
	install -s make ${DESTDIR}/bin/make

lint :  dosys.c doname.c files.c main.c misc.c ident.c gram.c
	${LINT} dosys.c doname.c files.c main.c misc.c ident.c gram.c
	rm -f gram.c

gram.c: gram.y
	yacc gram.y
	fgrep -v "static char yaccpar_sccsid" y.tab.c >gram.c
	rm -f y.tab.c
