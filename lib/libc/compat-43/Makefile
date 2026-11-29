#
# Public domain 1997/8/28
#
#	@(#)Makefile	1.1 (2.11BSD) 1997/11/30
#
CFLAGS=	-O ${DEFS}
SRCS= creat.c gethostid.c sethostid.c sigcompat.c \
	setregid.c setreuid.c setrgid.c setruid.c
OBJS= creat.o gethostid.o sethostid.o sigcompat.o \
	setregid.o setreuid.o setrgid.o setruid.o

# 286 port: no profiled library, and no ld -r
.c.o:
	${CC} ${CFLAGS} -c $*.c

all: compat-43lib

compat-43lib: ${OBJS}
	@echo "buiding normal compat-43lib"
	@ar cru compat-43lib ${OBJS}

clean:
	rm -f compat-43lib compat-43lib_p *.o profiled/*.o Makefile.bak tags

depend: ${SRCS}
	mkdep ${CFLAGS} ${SRCS}

tags:
	cwd=`pwd`; \
	for i in ${SRCS}; do \
		ctags -a -f ${TAGSFILE} $$cwd/$$i; \
	done

# DO NOT DELETE THIS LINE -- make depend uses it
