#	@(#)Makefile	4.2	6/5/85
#
SCCSID = "@(#)Makefile 4.2 6/5/85"

CFLAGS=-O

DESTDIR=

INSTALL= install

SRCS=	asin.c atan.c hypot.c jn.c j0.c j1.c pow.c gamma.c \
	log.c sin.c sqrt.c tan.c tanh.c sinh.c erf.c exp.c floor.c

FILES= asin.o atan.o hypot.o jn.o j0.o j1.o pow.o gamma.o \
	log.o sin.o sqrt.o tan.o tanh.o sinh.o erf.o exp.o floor.o

TAGSFILE=tags

# 286 port: no profiled library, and no ld -r
.c.o:
	${CC} ${CFLAGS} -c $*.c

libom.a: $(FILES)
	ar cru libom.a $(FILES)

install: libom.a
	${INSTALL} libom.a ${DESTDIR}/usr/lib
	ranlib ${DESTDIR}/usr/lib/libom.a

tags:
	cwd=`pwd`; \
 	for i in ${SRCS}; do \
 		ctags -a -f ${TAGSFILE} $$cwd/$$i; \
 	done

clean:
	rm -f *.o profiled/*.o libom.a libom_p.a tags
