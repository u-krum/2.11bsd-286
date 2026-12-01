/*
 * fetch's random numbers: SHA-256 of a pool and a count.  The pool is the
 * hash of what the kernel's /dev/entropy holds (sys/ia16/entropy.c: when
 * the interrupts have come), the time and the process's number.  Without
 * the device only the last two are left, which a listener can guess, and
 * so decrypt what passes: fetch says so.
 *
 * On a host, where fetch is built to be tried, /dev/urandom serves.
 */

#include <sys/types.h>
#include <sys/time.h>
#include <sys/file.h>
#include <stdio.h>

#include "crypto.h"

#ifdef i286
#define	SOURCE	"/dev/entropy"
#else
#define	SOURCE	"/dev/urandom"
#endif

static	u8 pool[32];
static	word32 count;

static
stir()
{
	struct sha256 c;
	struct timeval now;
	struct timezone zone;
	u8 buf[64];
	int fd, n, pid;

	sha256_init(&c);
	n = 0;
	fd = open(SOURCE, O_RDONLY, 0);
	if (fd >= 0) {
		n = read(fd, (char *)buf, sizeof(buf));
		close(fd);
		if (n > 0)
			sha256_update(&c, buf, n);
	}
	if (n <= 0)
		fprintf(stderr, "fetch: warning: no %s: the connection's keys can be guessed\n",
		    SOURCE);
	gettimeofday(&now, &zone);
	sha256_update(&c, (u8 *)&now, sizeof(now));
	pid = getpid();
	sha256_update(&c, (u8 *)&pid, sizeof(pid));
	sha256_final(&c, pool);
}

random_bytes(p, n)
	u8 *p;
	unsigned n;
{
	static int stirred;
	struct sha256 c;
	u8 block[32];
	unsigned m;

	if (!stirred) {
		stir();
		stirred = 1;
	}
	while (n) {
		count++;
		sha256_init(&c);
		sha256_update(&c, pool, 32);
		sha256_update(&c, (u8 *)&count, sizeof(count));
		sha256_final(&c, block);
		m = n < 32 ? n : 32;
		bcopy((char *)block, (char *)p, m);
		p += m;
		n -= m;
	}
	return (0);
}
