/* pipes.c - pipes: their ends, non-blocking, select. */

#include "ktest.h"

int	piped;

onpipe(sig)
{
	piped++;
}

/* select fd for reading or writing, waiting usec at most */
ready(fd, writing, usec)
	int fd, writing;
	long usec;
{
	fd_set set;
	struct timeval tv;

	FD_ZERO(&set);
	FD_SET(fd, &set);
	tv.tv_sec = 0;
	tv.tv_usec = usec;
	return (select(fd + 1, writing ? (fd_set *)0 : &set,
	    writing ? &set : (fd_set *)0, (fd_set *)0, &tv));
}

pipes()
{
	int p[2], q[2], pid;
	long n;
	struct stat st;
	char buf[100];
	register int i;

	part("pipes");
	call("pipe", pipe(p));
	call("select empty", ready(p[0], 0, 0L));
	call("select room", ready(p[1], 1, 0L));
	write(p[1], "hello", 5);
	call("select data", ready(p[0], 0, 0L));
	n = 0;
	ok("FIONREAD", ioctl(p[0], FIONREAD, &n));
	say("waiting", n);
	fstat(p[0], &st);
	say("size", (long)st.st_size);
	call("read part", read(p[0], buf, 2));
	call("read the rest", read(p[0], buf, sizeof (buf)));
	call("seek", (int)lseek(p[0], 0L, 0));
	call("F_SETFL", fcntl(p[0], F_SETFL, O_NONBLOCK));
	call("read nothing", read(p[0], buf, sizeof (buf)));
	call("F_SETFL", fcntl(p[1], F_SETFL, O_NONBLOCK));
	for (i = 0; i < sizeof (buf); i++)
		buf[i] = i;
	n = 0;
	for (i = 0; i < 400; i++) {
		register int w = write(p[1], buf, sizeof (buf));

		if (w <= 0) {
			call("write full", w);
			break;
		}
		n += w;
	}
	say("a pipe holds", n);
	call("select full", ready(p[1], 1, 0L));
	close(p[1]);
	n = 0;
	while ((i = read(p[0], buf, sizeof (buf))) > 0)
		n += i;
	say("drained", n);
	call("end of file", read(p[0], buf, sizeof (buf)));
	call("select at end", ready(p[0], 0, 0L));
	close(p[0]);

	pipe(p);
	close(p[0]);
	signal(SIGPIPE, SIG_IGN);
	call("write broken", write(p[1], "x", 1));
	signal(SIGPIPE, onpipe);
	call("write broken", write(p[1], "x", 1));
	say("SIGPIPE caught", (long)piped);
	signal(SIGPIPE, SIG_DFL);
	if ((pid = forkf()) == 0) {
		write(p[1], "x", 1);
		done(0);
	}
	reap("writer", pid);
	close(p[1]);

	/* select wakes when a child writes */
	pipe(p);
	pipe(q);
	if ((pid = forkf()) == 0) {
		read(q[0], buf, 1);
		sleep(1);
		write(p[1], "w", 1);
		done(0);
	}
	call("select times out", ready(p[0], 0, 100000L));
	write(q[1], "g", 1);
	{
		fd_set set;

		FD_ZERO(&set);
		FD_SET(p[0], &set);
		call("select waits", select(p[0] + 1, &set, (fd_set *)0,
		    (fd_set *)0, (struct timeval *)0));
		/* a long: its high word is not the answer */
		yes("for it", FD_ISSET(p[0], &set) != 0);
	}
	reap("writer", pid);
	{
		fd_set set;

		FD_ZERO(&set);
		FD_SET(25, &set);
		call("select closed", select(26, &set, (fd_set *)0,
		    (fd_set *)0, (struct timeval *)0));
	}
	close(p[0]);
	close(p[1]);
	close(q[0]);
	close(q[1]);
}
