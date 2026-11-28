/*
 * systest.c - the boot test's check of what a running system depends on:
 * the clock taking the processor from a process in user mode, a pipe
 * that blocks its reader and writer, a caught signal and the return from
 * its handler, an exception in user mode becoming a signal, and kill.
 * It prints "systest: ok" if every part did what it should.
 */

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

main()
{
	preempt();
	pipes();
	signals();
	if (fails)
		puts("systest: failed\n");
	else
		puts("systest: all passed\n");
	return (fails);
}
