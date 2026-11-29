#
# The 286's startup file; new to the port.
#
AS=	as

crt0.o:	crt0.s
	${AS} -o crt0.o crt0.s

install: crt0.o
	install -m 644 crt0.o ${DESTDIR}/lib/crt0.o

tags:

clean:

depend:
