/*
 * nettest - the networking from a program's side: the byte order
 * routines, the structures the protocols share with the kernel, UNIX
 * domain sockets, TCP and UDP over the loopback interface, select() and
 * non-blocking sockets, and, given a port, a TCP exchange with an echo
 * server on the host (10.0.2.2 on QEMU's network).
 *
 * usage: nettest [-h port]
 */
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <net/if.h>
#include <netinet/if_ether.h>
#include <netdb.h>
#include <errno.h>
#include <stdio.h>

extern	int errno;
int	failed;
char	big[6000], back[6000];

check(ok, what)
	int ok;
	char *what;
{
	if (!ok)
		failed++;
	printf("nettest: %s %s", ok ? "ok  " : "FAIL", what);
	if (!ok && errno)
		printf(" (errno %d)", errno);
	printf("\n");
	fflush(stdout);
}

die(what)
	char *what;
{
	check(0, what);
	exit(1);
}

/* Nothing here should block for good. */
timedout()
{
	errno = 0;
	die("timed out");
}

order()
{
	struct ip ip;
	struct tcphdr th;
	u_char *p = (u_char *)&ip;
	u_long l;

	check(htons(0x1234) == 0x3412 && ntohs(0x3412) == 0x1234, "htons");
	l = htonl(0x01020304L);
	check(l == 0x04030201L && ntohl(l) == 0x01020304L, "htonl");
	check(sizeof (struct ip) == 20 && sizeof (struct tcphdr) == 20 &&
	    sizeof (struct ether_header) == 14 &&
	    sizeof (struct ether_arp) == 28 && sizeof (HEADER) == 12,
	    "the headers' sizes");
	bzero((char *)&ip, sizeof (ip));
	ip.ip_v = 4;
	ip.ip_hl = 5;
	bzero((char *)&th, sizeof (th));
	th.th_off = 5;
	check(p[0] == 0x45 && ((u_char *)&th)[12] == 0x50,
	    "the headers' bit-fields");
	check(inet_addr("10.0.2.15") == htonl(0x0a00020fL), "inet_addr");
}

/* all of n bytes */
readn(fd, buf, n)
	int fd, n;
	char *buf;
{
	register int got, i;

	for (got = 0; got < n; got += i)
		if ((i = read(fd, buf + got, n - got)) <= 0)
			return (got);
	return (got);
}

unixdomain()
{
	int sv[2], s, c, a, len;
	struct sockaddr_un sun;
	char buf[64];

	check(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
	write(sv[0], "pair", 5);
	check(readn(sv[1], buf, 5) == 5 && strcmp(buf, "pair") == 0,
	    "data through the pair");
	close(sv[0]);
	close(sv[1]);

	unlink("/tmp/nettest.s");
	bzero((char *)&sun, sizeof (sun));
	sun.sun_family = AF_UNIX;
	strcpy(sun.sun_path, "/tmp/nettest.s");
	len = sizeof (sun.sun_family) + strlen(sun.sun_path);
	s = socket(AF_UNIX, SOCK_STREAM, 0);
	check(bind(s, &sun, len) == 0 && listen(s, 2) == 0,
	    "bind and listen on a name");
	c = socket(AF_UNIX, SOCK_STREAM, 0);
	check(connect(c, &sun, len) == 0, "connect to it");
	a = accept(s, 0, 0);
	check(a >= 0, "accept it");
	write(c, "name", 5);
	check(readn(a, buf, 5) == 5 && strcmp(buf, "name") == 0,
	    "data through it");
	close(a);
	close(c);
	close(s);
	unlink("/tmp/nettest.s");

	s = socket(AF_UNIX, SOCK_DGRAM, 0);
	check(bind(s, &sun, len) == 0, "bind a datagram name");
	c = socket(AF_UNIX, SOCK_DGRAM, 0);
	check(sendto(c, "gram", 5, 0, &sun, len) == 5 &&
	    recv(s, buf, sizeof (buf), 0) == 5 && strcmp(buf, "gram") == 0,
	    "a datagram to it");
	close(c);
	close(s);
	unlink("/tmp/nettest.s");
}

local(sin)
	struct sockaddr_in *sin;
{
	bzero((char *)sin, sizeof (*sin));
	sin->sin_family = AF_INET;
	sin->sin_addr.s_addr = inet_addr("127.0.0.1");
}

udp()
{
	struct sockaddr_in to, from;
	int s, c, len, i, n;
	char buf[1600];

	s = socket(AF_INET, SOCK_DGRAM, 0);
	local(&to);
	check(bind(s, &to, sizeof (to)) == 0, "UDP bind");
	len = sizeof (to);
	check(getsockname(s, &to, &len) == 0 && to.sin_port != 0,
	    "getsockname");
	c = socket(AF_INET, SOCK_DGRAM, 0);
	check(sendto(c, "udp", 4, 0, &to, sizeof (to)) == 4, "UDP sendto");
	len = sizeof (from);
	check(recvfrom(s, buf, sizeof (buf), 0, &from, &len) == 4 &&
	    strcmp(buf, "udp") == 0 &&
	    from.sin_addr.s_addr == to.sin_addr.s_addr, "UDP recvfrom");
	/* a datagram that takes mbuf clusters */
	for (i = 0; i < 1400; i++)
		big[i] = i * 7;
	n = sendto(c, big, 1400, 0, &to, sizeof (to));
	check(n == 1400 && recv(s, buf, sizeof (buf), 0) == 1400 &&
	    bcmp(buf, big, 1400) == 0, "a long datagram");
	close(c);
	close(s);
}

/* send and take back n bytes of a pattern, a piece at a time */
exchange(out, in, n)
	int out, in, n;
{
	register int i, k;

	for (i = 0; i < n; i++)
		big[i] = i + (i >> 8);
	bzero(back, n);
	for (i = 0; i < n; i += k) {
		k = n - i > 1000 ? 1000 : n - i;
		if (write(out, big + i, k) != k ||
		    readn(in, back + i, k) != k)
			return (0);
	}
	return (bcmp(big, back, n) == 0);
}

tcp()
{
	struct sockaddr_in sin, peer, me;
	struct timeval tv;
	fd_set r;
	int s, c, a, len, on, i, n;
	char buf[64];

	s = socket(AF_INET, SOCK_STREAM, 0);
	local(&sin);
	len = sizeof (sin);
	check(bind(s, &sin, sizeof (sin)) == 0 && listen(s, 2) == 0 &&
	    getsockname(s, &sin, &len) == 0, "TCP listen");
	FD_ZERO(&r);
	FD_SET(s, &r);
	tv.tv_sec = 0;
	tv.tv_usec = 100000L;
	check(select(s + 1, &r, (fd_set *)0, (fd_set *)0, &tv) == 0,
	    "select times out with nothing waiting");
	c = socket(AF_INET, SOCK_STREAM, 0);
	check(connect(c, &sin, sizeof (sin)) == 0, "TCP connect");
	FD_ZERO(&r);
	FD_SET(s, &r);
	tv.tv_sec = 5;
	tv.tv_usec = 0;
	check(select(s + 1, &r, (fd_set *)0, (fd_set *)0, &tv) == 1 &&
	    FD_ISSET(s, &r), "select sees the connection");
	len = sizeof (peer);
	a = accept(s, &peer, &len);
	check(a >= 0, "TCP accept");
	len = sizeof (me);
	check(getsockname(c, &me, &len) == 0 && me.sin_port == peer.sin_port,
	    "the peer's port");
	len = sizeof (peer);
	check(getpeername(c, &peer, &len) == 0 &&
	    peer.sin_port == sin.sin_port, "getpeername");
	check(exchange(c, a, sizeof (big)), "TCP data, one way");
	check(exchange(a, c, sizeof (big)), "and the other");
	on = 1;
	check(ioctl(a, FIONBIO, &on) == 0 && read(a, buf, 1) == -1 &&
	    errno == EWOULDBLOCK, "a non-blocking read would block");
	errno = 0;
	close(c);
	FD_ZERO(&r);
	FD_SET(a, &r);
	tv.tv_sec = 5;
	check(select(a + 1, &r, (fd_set *)0, (fd_set *)0, &tv) == 1 &&
	    read(a, buf, 1) == 0, "end of file after close");
	close(a);
	close(s);
	/* many connections, so mbufs that are not freed would run out */
	s = socket(AF_INET, SOCK_STREAM, 0);
	local(&sin);
	len = sizeof (sin);
	bind(s, &sin, sizeof (sin));
	listen(s, 2);
	getsockname(s, &sin, &len);
	for (i = 0; i < 40; i++) {
		c = socket(AF_INET, SOCK_STREAM, 0);
		if (c < 0 || connect(c, &sin, sizeof (sin)) < 0)
			break;
		if ((a = accept(s, 0, 0)) < 0 || !exchange(c, a, 100))
			break;
		close(a);
		close(c);
		if (i % 5 == 4) {
			printf("nettest: %d connections\n", i + 1);
			fflush(stdout);
		}
	}
	check(i == 40, "forty connections in turn");
	close(s);
	/* nobody listening */
	c = socket(AF_INET, SOCK_STREAM, 0);
	check(connect(c, &sin, sizeof (sin)) == -1 && errno == ECONNREFUSED,
	    "connection refused");
	errno = 0;
	close(c);
}

host(port)
	int port;
{
	struct sockaddr_in sin;
	int c;

	c = socket(AF_INET, SOCK_STREAM, 0);
	bzero((char *)&sin, sizeof (sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = inet_addr("10.0.2.2");
	sin.sin_port = htons(port);
	check(connect(c, &sin, sizeof (sin)) == 0, "connect to the host");
	check(exchange(c, c, sizeof (big)), "its echo, over Ethernet");
	close(c);
}

names()
{
	struct servent *sp;
	struct protoent *pp;

	sp = getservbyname("telnet", "tcp");
	check(sp && ntohs(sp->s_port) == 23, "/etc/services");
	pp = getprotobyname("udp");
	check(pp && pp->p_proto == 17, "/etc/protocols");
}

main(argc, argv)
	int argc;
	char **argv;
{
	signal(14 /* SIGALRM */, timedout);
	alarm(60);
	if (argc > 2 && strcmp(argv[1], "-h") == 0)
		host(atoi(argv[2]));
	else {
		order();
		names();
		unixdomain();
		udp();
		tcp();
	}
	printf("nettest: %s\n", failed ? "FAILED" : "passed");
	exit(failed != 0);
}
