#
# httpd, new to the 286 port.
#
CFLAGS=	 -O
SEPFLAG= -i
SRCS=	httpd.c
OBJS=	httpd.o

all: httpd

httpd: ${OBJS}
	${CC} ${CFLAGS} ${SEPFLAG} -o $@ ${OBJS}

clean:
	rm -f ${OBJS} httpd tags

depend: ${SRCS}
	mkdep ${CFLAGS} ${SRCS}

install: httpd
	install -s -o root -g bin -m 755 httpd ${DESTDIR}/usr/sbin/httpd

lint: ${SRCS}
	lint -hax ${SRCS}

tags: ${SRCS}
	ctags ${SRCS}
# DO NOT DELETE THIS LINE -- mkdep uses it.
# DO NOT PUT ANYTHING AFTER THIS LINE, IT WILL GO AWAY.
