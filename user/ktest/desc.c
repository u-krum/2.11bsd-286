/* desc.c - descriptors: dup, fcntl, flock, exec, /dev/fd, readv. */

#include "ktest.h"

/* what the program does when descriptors() execs it again */
execed(argc, argv)
	int argc;
	char **argv;
{
	struct stat st;

	if (strcmp(argv[1], "traced") == 0)
		return (5);
	yes("kept across exec", fstat(atoi(argv[2]), &st) == 0);
	call("closed on exec", fstat(atoi(argv[3]), &st));
	printf("args %d %s\n", argc, argv[1]);
	printf("environment %s\n", getenv("KTEST"));
	return (3);
}

descriptors(self)
	char *self;
{
	char a[4], b[8], x[8], y[8];
	struct iovec iov[2];
	struct stat st;
	register int fd, d, e;
	int pid;
	char *av[5], *ev[2];

	part("descriptors");
	say("getdtablesize", (long)getdtablesize());
	mkfile("f", "abcdefghij");
	fd = ok("open", open("f", O_RDWR));
	d = dup(fd);
	yes("dup", d > fd);
	read(fd, a, 3);
	say("shared offset", lseek(d, 0L, 1));
	call("dup2", dup2(fd, 17));
	read(17, a, 1);
	printf("read %c\n", a[0]);
	call("dup2 too high", dup2(fd, 1000));
	call("dup closed", dup(40));
	call("F_DUPFD", fcntl(fd, F_DUPFD, 12));
	call("F_GETFD", fcntl(fd, F_GETFD, 0));
	call("F_SETFD", fcntl(d, F_SETFD, 1));
	call("F_GETFD", fcntl(d, F_GETFD, 0));
	call("F_GETFL", fcntl(fd, F_GETFL, 0));
	call("F_SETFL", fcntl(fd, F_SETFL, O_APPEND));
	call("F_GETFL", fcntl(fd, F_GETFL, 0));
	write(fd, "K", 1);
	say("appended", fsize("f"));
	fcntl(fd, F_SETFL, 0);
	close(17);
	close(12);

	iov[0].iov_base = a;
	iov[0].iov_len = 4;
	iov[1].iov_base = b;
	iov[1].iov_len = 8;
	lseek(fd, 0L, 0);
	call("readv", readv(fd, iov, 2));
	printf("got %.4s %.7s\n", a, b);
	strcpy(x, "ONE");
	strcpy(y, "TWO");
	iov[0].iov_base = x;
	iov[0].iov_len = 3;
	iov[1].iov_base = y;
	iov[1].iov_len = 3;
	lseek(fd, 0L, 0);
	call("writev", writev(fd, iov, 2));
	lseek(fd, 0L, 0);
	read(fd, b, 7);
	printf("wrote %.7s\n", b);
	call("readv none", readv(fd, iov, 0));

	e = open("f", O_RDONLY);
	call("flock", flock(fd, LOCK_EX));
	call("flock other", flock(e, LOCK_EX | LOCK_NB));
	call("flock shared other", flock(e, LOCK_SH | LOCK_NB));
	if ((pid = forkf()) == 0) {
		call("child waits for the lock", flock(e, LOCK_SH));
		done(0);
	}
	sleep(1);
	printf("parent unlocks\n");
	call("unlock", flock(fd, LOCK_UN));
	reap("child", pid);
	close(e);

	sprintf(a, "%d", fd);
	e = open("f", O_RDONLY);
	sprintf(b, "%d", e);
	fcntl(e, F_SETFD, 1);
	av[0] = self;
	av[1] = "again";
	av[2] = a;
	av[3] = b;
	av[4] = 0;
	ev[0] = "KTEST=passed";
	ev[1] = 0;
	if ((pid = forkf()) == 0) {
		execve(self, av, ev);
		call("execve", -1);
		done(1);
	}
	reap("execed", pid);
	close(e);
	call("execve missing", execve("nothing", av, ev));
	call("execve a text file", execve("f", av, ev));
	chmod("f", 0755);
	call("execve not a program", execve("f", av, ev));

	lseek(fd, 0L, 0);
	sprintf(x, "%d", fd);
	sprintf(b, "/dev/fd/%s", x);
	e = ok("open /dev/fd", open(b, O_RDONLY));
	if (e >= 0) {
		read(e, a, 3);
		printf("through it %.3s\n", a);
		close(e);
	}
	call("stat /dev/null", stat("/dev/null", &st));
	close(fd);
	close(d);
	call("close again", close(d));
	unlink("f");
}
