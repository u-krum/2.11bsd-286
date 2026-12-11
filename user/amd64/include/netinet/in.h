#ifndef _AMD64_NETINET_IN_H_
#define _AMD64_NETINET_IN_H_

/* Minimal netinet/in.h for the amd64 userland: the tree carries
 * no netinet headers, and only syslogd/inet_ntoa need these two
 * structs (no INET in the kernel; AF_INET use fails cleanly). */

struct in_addr {
	unsigned long	s_addr;
};

struct sockaddr_in {
	unsigned short	sin_family;
	unsigned short	sin_port;
	struct in_addr	sin_addr;
	char		sin_zero[8];
};

#define	INADDR_ANY	0

extern char	*inet_ntoa(struct in_addr);

#endif
