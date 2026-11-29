#
# The 286's part of libc, as ../pdp is the PDP-11's: new to the port.  The
# system call stubs, setjmp and its like, printf's engine, the compiler's
# helpers (../../../cc/lib286), and the C of what the PDP-11 had in
# assembly.  Everything is made in obj/, from where ../Makefile has the
# members in i286lib.
#
CFLAGS=	-O ${DEFS}
AS=	as
INCLUDE=/usr/include

CSRC=	gen/modf gen/symtab286 stdio/doprnt
SSRC=	gen/alloca gen/setjmp net/byteorder sys/_exit sys/cerror sys/execl \
	sys/fork sys/pipe sys/ptrace sys/sbrk sys/setlogin sys/sigaction \
	sys/sigreturn sys/vfork
# C elsewhere in libc that only the 286 needs
GENC=	abs bcmp bcopy bzero fabs ffs frexp index insque remque rindex \
	strcat strcmp strcpy strlen strncat strncmp strncpy
OTHERC=	pdp/gen/atof pdp/gen/ecvt stdio/fgetc stdio/fgets stdio/fputc \
	stdio/gets compat-sys5/strchr compat-sys5/strrchr

i286lib:	FRC
	-mkdir obj
	for i in ${CSRC}; do \
		(cd obj; ${CC} ${CFLAGS} -c ../$$i.c) || exit 1; done
	for i in ${GENC}; do \
		(cd obj; ${CC} ${CFLAGS} -c ../../gen/$$i.c) || exit 1; done
	for i in ${OTHERC}; do \
		(cd obj; ${CC} ${CFLAGS} -c ../../$$i.c) || exit 1; done
	for i in ${SSRC}; do \
		${AS} -o obj/`basename $$i`.o $$i.s || exit 1; done
	${AS} -o obj/long.o ../../../cc/lib286/long.s
	${AS} -o obj/float.o ../../../cc/lib286/float.s
	sh sys/mksys.sh ${INCLUDE}/syscall.h obj
	cd obj; for i in *.s; do \
		${AS} -o `basename $$i .s`.o $$i || exit 1; done
	cd obj; ar cr ../i286lib *.o

FRC:

tags:

clean:

depend:
