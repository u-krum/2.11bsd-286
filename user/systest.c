/*
 * systest.c - the boot test's check of what a running system depends on:
 * the clock taking the processor from a process in user mode, a pipe
 * that blocks its reader and writer, a caught signal and the return from
 * its handler, an exception in user mode becoming a signal, and kill;
 * and the disk: the raw device, the disk label, and the partitions' ends.
 * It prints "systest: ok" if every part did what it should.  It writes
 * the swap partition, which nothing else uses, and rewrites the label.
 *
 * Floating point in a signal handler, interrupting floating point.
 *
 * Also what ktest cannot compare with the PDP-11: how long a timeout
 * takes, what adjtime says is left, profiling, writing a traced
 * process's text, and continuing it outside its text.
 *
 * "systest floppy" tests the second floppy drive instead, writing over the
 * disk in it; tools/fdcheck.py checks from outside what it wrote.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/disklabel.h>

#define	SIGFPE	8
#define	SIGKILL	9
#define	SIGUSR1	30

struct timeval {
	long	tv_sec;
	long	tv_usec;
};

struct sigaction {
	int	(*sa_handler)();
	long	sa_mask;
	int	sa_flags;
};

int	fails;
int	caught, caughtsig;

puts(s)
	register char *s;
{
	register char *p;

	for (p = s; *p; p++)
		;
	write(1, s, p - s);
}

putn(n)
	register int n;
{
	char b[8];
	register char *p;

	p = &b[7];
	*p = 0;
	if (n < 0) {
		puts("-");
		n = -n;
	}
	do {
		*--p = '0' + n % 10;
		n /= 10;
	} while (n);
	puts(p);
}

check(what, ok)
	char *what;
{
	puts(ok ? "systest: ok   " : "systest: FAIL ");
	puts(what);
	puts("\n");
	if (!ok)
		fails++;
}

struct rusage {
	struct	timeval ru_utime;
	struct	timeval ru_stime;
	long	ru_rest[14];
} ru;

/* the status of the child pid, waited for; its usage is in ru */
reap(pid)
{
	int status, w;

	status = -1;
	while ((w = wait4(pid, &status, 0, &ru)) != pid)
		if (w == -1)
			return (-1);
	return (status);
}

/*
 * The child spins in user mode without a system call; the parent, which
 * the clock has to give the processor back to, spins for two seconds of
 * the time of day, and kills it. Each had the processor for part of the
 * time only if the clock took it from the other, and the child from user
 * mode, where it never gives it up itself.
 */
preempt()
{
	int pid, fd[2];
	char c;
	struct timeval t0, t;
	long n;

	pipe(fd);
	if ((pid = fork()) == 0) {
		write(fd[1], "x", 1);
		for (;;)
			;
	}
	read(fd[0], &c, 1);
	gettimeofday(&t0, 0);
	n = 0;
	do {
		gettimeofday(&t, 0);
		n++;
	} while (t.tv_sec < t0.tv_sec + 2);
	kill(pid, SIGKILL);
	check("kill stops it", (reap(pid) & 0177) == SIGKILL);
	check("the clock shared the processor with a spinning process",
	    ru.ru_utime.tv_sec * 1000000L + ru.ru_utime.tv_usec > 300000L);
	close(fd[0]);
	close(fd[1]);
}

/*
 * More than a pipe holds, through it: the writer blocks until the reader
 * has drained it, and the reader until there is more.
 */
#define	NPIPE	20000

pipes()
{
	int pid, fd[2], i, n, total;
	long sum;
	char buf[300];

	if (pipe(fd) < 0) {
		check("pipe", 0);
		return;
	}
	if ((pid = fork()) == 0) {
		close(fd[0]);
		for (i = 0; i < sizeof(buf); i++)
			buf[i] = i;
		for (total = 0; total < NPIPE; total += n) {
			n = NPIPE - total;
			if (n > sizeof(buf))
				n = sizeof(buf);
			if (write(fd[1], buf, n) != n)
				exit(1);
		}
		exit(0);
	}
	close(fd[1]);
	sum = 0;
	total = 0;
	while ((n = read(fd[0], buf, sizeof(buf))) > 0) {
		for (i = 0; i < n; i++)
			sum += buf[i] & 0377;
		total += n;
	}
	close(fd[0]);
	check("all of it through a pipe", total == NPIPE);
	check("in order", sum == 2236576L);
	check("the writer exits 0", reap(pid) == 0);
}

onusr1(sig)
{
	caught++;
	caughtsig = sig;
}

signals()
{
	struct sigaction sa;
	register int a, b;
	int pid, x, y;

	sa.sa_handler = onusr1;
	sa.sa_mask = 0;
	sa.sa_flags = 0;
	check("sigaction", sigaction(SIGUSR1, &sa, (struct sigaction *)0) == 0);
	a = 1234;
	b = 4321;
	kill(getpid(), SIGUSR1);
	check("a caught signal runs its handler", caught == 1);
	check("with its number", caughtsig == SIGUSR1);
	check("and comes back with the registers", a == 1234 && b == 4321);

	if ((pid = fork()) == 0) {
		x = 0;
		y = 10 / x;
		exit(y);
	}
	check("a divide by zero is SIGFPE", (reap(pid) & 0177) == SIGFPE);
}

/* The errors the disk tests expect (errno.h). */
#define	EINVAL	22
#define	EROFS	30

extern	int errno;
long	lseek(), atol();

/*
 * The disk's partitions, in sectors (sys/Makefile): the root disk's, or
 * those "systest disk a b d" gives, for a smaller disk's.
 */
long	ASEC = 204800L;		/* a, the root */
long	NSEC = 8192L;		/* b, swap */
long	DSEC = 32768L;
#define	NBIG	9		/* sectors in one long raw transfer */

char	wbuf[NBIG * 512], rbuf[NBIG * 512];

/* read or write n bytes of the disk at sector s: the count, or -errno */
dio(fd, s, buf, n, writing)
	int fd;
	long s;
	char *buf;
	int n, writing;
{
	register int r;

	if (lseek(fd, s * 512L, 0) != s * 512L)
		return (-999);
	r = writing ? write(fd, buf, n) : read(fd, buf, n);
	return (r < 0 ? -errno : r);
}

same(a, b, n)
	register char *a, *b;
	register int n;
{
	while (n--)
		if (*a++ != *b++)
			return (0);
	return (1);
}

disk()
{
	struct disklabel lab, new;
	register struct disklabel *lp;
	register int i;
	int b, c, bb;
	char onstack[1024];

	b = open("/dev/rhd0b", 2);
	c = open("/dev/rhd0c", 2);
	bb = open("/dev/hd0b", 0);
	check("the raw disk opens", b >= 0 && c >= 0 && bb >= 0);

	lp = (struct disklabel *)rbuf;
	check("sector 1 reads raw", dio(c, 1L, rbuf, 512, 0) == 512);
	check("it is a disk label",
	    lp->d_magic == DISKMAGIC && lp->d_magic2 == DISKMAGIC);
	check("DIOCGDINFO", ioctl(c, DIOCGDINFO, &lab) == 0);
	check("which is the one on the disk",
	    same((char *)&lab, rbuf, sizeof (lab)));
	check("its partitions", lab.d_npartitions == 4 &&
	    lab.d_partitions[0].p_size == ASEC &&
	    lab.d_partitions[0].p_offset == 0 &&
	    lab.d_partitions[1].p_size == NSEC &&
	    lab.d_partitions[1].p_offset == ASEC &&
	    lab.d_partitions[1].p_fstype == FS_SWAP &&
	    lab.d_partitions[2].p_size == ASEC + NSEC + DSEC &&
	    lab.d_partitions[3].p_offset == ASEC + NSEC &&
	    lab.d_partitions[3].p_fstype == FS_V71K);

	for (i = 0; i < sizeof (wbuf); i++)
		wbuf[i] = i + i / 509;
	check("a raw write of several sectors",
	    dio(b, 100L, wbuf, sizeof (wbuf), 1) == sizeof (wbuf));
	check("reads back raw",
	    dio(b, 100L, rbuf, sizeof (rbuf), 0) == sizeof (rbuf) &&
	    same(wbuf, rbuf, sizeof (wbuf)));
	check("at the sector asked for",
	    dio(c, ASEC + 101L, onstack, 512, 0) == 512 &&
	    same(wbuf + 512, onstack, 512));
	/* an odd address, on the stack, at the top of the segment */
	check("into an odd address on the stack",
	    dio(b, 102L, onstack + 1, 512, 0) == 512 &&
	    same(wbuf + 1024, onstack + 1, 512));
	check("and through the block device",
	    dio(bb, 100L, rbuf, sizeof (rbuf), 0) == sizeof (rbuf) &&
	    same(wbuf, rbuf, sizeof (wbuf)));

	check("a partition's last sector",
	    dio(b, NSEC - 1, rbuf, 512, 0) == 512);
	rbuf[512] = 'z';
	check("a transfer over its end is cut short",
	    dio(b, NSEC - 1, rbuf, 1024, 0) == 512 && rbuf[512] == 'z');
	check("at its end is end of file", dio(b, NSEC, rbuf, 512, 0) == 0);
	check("past its end is an error",
	    dio(b, NSEC + 1, rbuf, 512, 0) == -EINVAL);
	check("part of a sector is an error",
	    dio(b, 100L, rbuf, 100, 0) == -EINVAL);

	check("the label is write protected",
	    dio(c, 1L, wbuf, 512, 1) == -EROFS);
	new = lab;
	new.d_packname[0] = 'T';
	new.d_checksum = 0;
	new.d_checksum = cksum(&new);
	check("DIOCWDINFO", ioctl(c, DIOCWDINFO, &new) == 0);
	check("writes the label",
	    dio(c, 1L, rbuf, 512, 0) == 512 && lp->d_packname[0] == 'T');
	check("a bad label is refused",
	    (new.d_checksum++, ioctl(c, DIOCWDINFO, &new) < 0) &&
	    errno == EINVAL);
	check("and the old one goes back", ioctl(c, DIOCWDINFO, &lab) == 0 &&
	    dio(c, 1L, rbuf, 512, 0) == 512 &&
	    same((char *)&lab, rbuf, sizeof (lab)));
	close(b);
	close(c);
	close(bb);
}

/* dkcksum(): the xor of the label's words */
cksum(lp)
	struct disklabel *lp;
{
	register unsigned short *p, *end;
	register unsigned short sum = 0;

	p = (unsigned short *)lp;
	end = (unsigned short *)&lp->d_partitions[lp->d_npartitions];
	while (p < end)
		sum ^= *p++;
	return (sum);
}

/*
 * Runs of NBIG sectors of a 1.44MB floppy that cross a head and a
 * cylinder, and one that reaches the end; each sector is filled by
 * pattern(), as tools/fdcheck.py expects.
 */
#define	FDSEC	2880L

long	fdat[] = { 0L, 16L, 34L, 1439L, FDSEC - NBIG };
#define	NFDAT	(sizeof (fdat) / sizeof (fdat[0]))

pattern(s, buf)
	long s;
	register char *buf;
{
	register int i, j;

	for (i = 0; i < NBIG; i++, s++)
		for (j = 0; j < 512; j++)
			*buf++ = (int)s * 7 + (int)(s >> 8) + j;
}

/* do all the runs read back what was written to them? */
fdsame(fd)
	int fd;
{
	register int i, ok;

	ok = 1;
	for (i = 0; i < NFDAT; i++) {
		pattern(fdat[i], wbuf);
		if (dio(fd, fdat[i], rbuf, sizeof (rbuf), 0) != sizeof (rbuf)
		    || !same(wbuf, rbuf, sizeof (wbuf)))
			ok = 0;
	}
	return (ok);
}

floppy()
{
	register int i, ok;
	int raw, blk;

	raw = open("/dev/rfd1a", 2);
	check("the floppy opens", raw >= 0);
	if (raw < 0)
		return;
	ok = 1;
	for (i = 0; i < NFDAT; i++) {
		pattern(fdat[i], wbuf);
		if (dio(raw, fdat[i], wbuf, sizeof (wbuf), 1) != sizeof (wbuf))
			ok = 0;
	}
	check("raw writes across heads and cylinders", ok);
	check("read back raw", fdsame(raw));
	check("a transfer over the end is cut short",
	    dio(raw, FDSEC - 1, rbuf, 1024, 0) == 512);
	check("the end is end of file", dio(raw, FDSEC, rbuf, 512, 0) == 0);
	close(raw);
	blk = open("/dev/fd1a", 0);
	check("the block device opens", blk >= 0);
	check("and reads the same", fdsame(blk));
	close(blk);
}

/* microseconds from a to b */
long
since(a, b)
	struct timeval *a, *b;
{
	return ((b->tv_sec - a->tv_sec) * 1000000L + b->tv_usec - a->tv_usec);
}

/*
 * A handler that does floating point, interrupting floating point: the
 * helpers have one copy of their state in the program, which the kernel
 * saves around the handler.  A child sends a hundred signals, waking on
 * the clock to do it (2.11BSD's interval timers count whole seconds), so
 * that many arrive in the middle of a helper, and every pass of the sum
 * must come out the same as the first, which nothing interrupted.
 */
double	hsum;
int	ticks;

onfp(sig)
{
	double x;
	long l;
	register int i;

	x = ticks + 3;
	for (i = 0; i < 5; i++)
		x = x * 7.0 / 3.0 - i;
	l = x;
	i = l % 100;
	if (x > 1.0)
		hsum += i;
	ticks++;
}

double
series()
{
	double sum, x;
	long l;
	register int i;

	sum = 0.0;
	for (i = 1; i <= 100; i++) {
		x = i;
		sum += x * x / (x + 1.0);
		l = sum;
		x = l;
		if (sum < x || sum - x >= 1.0)
			sum = -1.0e10;
	}
	return (sum);
}

fltsignals()
{
	struct sigaction sa;
	struct timeval tv;
	int pid;
	double first;
	register int good;

	first = series();
	sa.sa_handler = onfp;
	sa.sa_mask = 0;
	sa.sa_flags = 0;
	sigaction(SIGUSR1, &sa, (struct sigaction *)0);
	if ((pid = fork()) == 0) {
		for (;;) {
			tv.tv_sec = 0;
			tv.tv_usec = 50000L;
			select(0, (char *)0, (char *)0, (char *)0, &tv);
			kill(getppid(), SIGUSR1);
		}
	}
	good = 1;
	/*
	 * No system call in the loop: a signal is then delivered as the
	 * clock interrupts the sum.  If none came, this would not end.
	 * Nor would it if they came faster than an 8MHz 286 runs the
	 * handler: the sum, and so the loop's test, would never go on.
	 */
	while (ticks < 100)
		if (series() != first)
			good = 0;
	kill(pid, SIGKILL);
	reap(pid);
	sa.sa_handler = (int (*)())0;
	sigaction(SIGUSR1, &sa, (struct sigaction *)0);
	check("a handler's floating point leaves the program's alone",
	    good && first > 4950.0 && first < 4960.0);
}

/*
 * A timeout of 300ms takes that long, wherever in the second it starts:
 * the clock's part of a second, in microseconds, does not fit an int.
 */
timeouts()
{
	struct timeval t0, t1, tv, delta, left;
	register int i, good;
	long d;

	good = 1;
	for (i = 0; i < 8; i++) {
		tv.tv_sec = 0;
		tv.tv_usec = 300000L;
		gettimeofday(&t0, 0);
		select(0, (char *)0, (char *)0, (char *)0, &tv);
		gettimeofday(&t1, 0);
		d = since(&t0, &t1);
		if (d < 290000L || d > 450000L)
			good = 0;
	}
	check("select's timeout", good);
	delta.tv_sec = 0;
	delta.tv_usec = 900000L;
	adjtime(&delta, (struct timeval *)0);
	delta.tv_usec = 0;
	adjtime(&delta, &left);
	check("adjtime says what was left", left.tv_sec == 0 &&
	    left.tv_usec > 800000L && left.tv_usec <= 900000L);
}

unsigned short	counts[1024];

spin()
{
	struct timeval t0, t;
	register int i;

	gettimeofday(&t0, 0);
	do {
		for (i = 0; i < 30000; i++)
			;
		gettimeofday(&t, 0);
	} while (since(&t0, &t) < 1000000L);
}

/* one counter for each 64 bytes of text */
profiling()
{
	register int i;
	long sum;

	profil(counts, sizeof (counts), 0, 02000);
	spin();
	profil(counts, sizeof (counts), 0, 0);
	sum = 0;
	for (i = 0; i < 1024; i++)
		sum += counts[i];
	check("profil counts the clock's ticks in user mode",
	    sum > 20 && sum < 200);
}

#define	PT_TRACE_ME	0
#define	PT_READ_I	1
#define	PT_WRITE_I	4
#define	PT_CONTINUE	7
#define	PT_KILL		8
#define	SIGTRAP		5
#define	SIGSEGV		11

/* start /bin/hello traced: it stops as it is exec'd, with its own text */
traced()
{
	int pid, status;

	if ((pid = fork()) == 0) {
		ptrace(PT_TRACE_ME, 0, (int *)0, 0);
		execl("/bin/hello", "hello", (char *)0);
		exit(1);
	}
	status = 0;
	while (wait4(pid, &status, 2, &ru) != pid)	/* WUNTRACED */
		;
	return (status == (SIGTRAP << 8 | 0177) ? pid : 0);
}

tracing()
{
	register int pid, w;
	int status;

	pid = traced();
	check("a traced exec stops", pid != 0);
	w = ptrace(PT_READ_I, pid, (int *)0, 0);
	errno = 0;
	ptrace(PT_WRITE_I, pid, (int *)0, ~w);
	check("its text is written", errno == 0 &&
	    ptrace(PT_READ_I, pid, (int *)0, 0) == ~w);
	ptrace(PT_KILL, pid, (int *)0, 0);
	reap(pid);

	pid = traced();
	ptrace(PT_CONTINUE, pid, (int *)0xfff0, 0);
	status = 0;
	while (wait4(pid, &status, 2, &ru) != pid)
		;
	check("continuing outside the text is SIGSEGV",
	    status == (SIGSEGV << 8 | 0177));
	ptrace(PT_KILL, pid, (int *)0, 0);
	reap(pid);
}

main(argc, argv)
	int argc;
	char **argv;
{
	if (argc == 5) {		/* disk a b d */
		ASEC = atol(argv[2]);
		NSEC = atol(argv[3]);
		DSEC = atol(argv[4]);
		argc = 1;
	}
	if (argc > 1)
		floppy();
	else {
		preempt();
		pipes();
		signals();
		fltsignals();
		timeouts();
		profiling();
		tracing();
		disk();
	}
	if (fails)
		puts("systest: failed\n");
	else
		puts("systest: all passed\n");
	return (fails);
}
