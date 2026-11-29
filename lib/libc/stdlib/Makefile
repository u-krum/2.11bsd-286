#
#	@(#)Makefile	1.0 (2.11BSD GTE) 1995/1/12
#
# This is the Makefile for 'stdlib'.  New routines ported from 4.4BSD's
# libc/stdlib directory go here but existing libc/gen files are being left
# where they are.
#

DEFS=
CFLAGS=	 -O ${DEFS}
CC=	cc

SRCS=	getopt.c getsubopt.c strtol.c strtoul.c
OBJS=	getopt.o getsubopt.o strtol.o strtoul.o

# 286 port: no profiled library, and no ld -r
.c.o:
	${CC} ${CFLAGS} -c $*.c

all: stdliblib

stdliblib: ${OBJS}
	@echo "building normal stdlib"
	@ar cru stdliblib ${OBJS}

clean:
	rm -f ${OBJS} profiled/*.o tags Makefile.bak stdliblib stdliblib_p

depend: ${SRCS}
	mkdep ${CFLAGS} ${SRCS}

tags:
	cwd=`pwd`; \
	for i in ${SRCS}; do \
		ctags -a -f ${TAGSFILE} $$cwd/$$i; \
	done

# DO NOT DELETE THIS LINE -- mkdep uses it.
# DO NOT PUT ANYTHING AFTER THIS LINE, IT WILL GO AWAY.
