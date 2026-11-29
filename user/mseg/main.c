/*
 * mseg - a program of three code segments (docs/MEDIUM.md), for the boot
 * test.  This file is segment 0, mseg1.c segment 1 and mseg2.c segment 2
 * (recipe).  Calls cross between them directly and through pointers, in
 * recursion deeper than the kernel's own shadow stack, out by longjmp,
 * from signal handlers, and in a process that shares the text.
 */
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <setjmp.h>
#include <stdio.h>

int	one(), two(), down1(), catch1(), thrower(), spin1(), handler();
int	compare();
long	product();

int	(*table[])() = { one, two };	/* pointers into segments 1 and 2 */
jmp_buf	top, inner, sigbuf;
int	hits, failed;
extern	int xcall_depth;

/* called back from segments 1 and 2 */
back(n)
	int n;
{
	return (n * 2);
}

check(name, ok)
	char *name;
	int ok;
{
	if (!ok) {
		printf("mseg: %s FAILED\n", name);
		failed = 1;
	}
}

jumper()
{
	longjmp(sigbuf, 7);
}

main(argc, argv)
	int argc;
	char **argv;
{
	long rounds;
	static int v[] = { 31, 4, 15, 9, 26, 5, 3 };
	int i, n, pid, status, pfd[2];
	long sum;
	char c;

	if (argc > 1) {		/* a second one, sharing the text */
		read(0, &c, 1);
		exit(down1(100) == 100 && two(3) == 3006 ? 42 : 1);
	}

	check("calls", one(5) == 1017 && two(3) == 3006);
	check("long", product(100000L, 3000L) == 300000000L);
	check("pointers", (*table[0])(5) == 1017 && (*table[1])(3) == 3006);
	qsort((char *)v, 7, sizeof(v[0]), compare);
	check("qsort", v[0] == 3 && v[6] == 31);
	check("recursion", down1(150) == 150);

	if ((n = setjmp(top)) == 0)
		thrower(top, 20, 5);
	check("longjmp to 0", n == 5);
	check("longjmp to 1", catch1(inner) == 1009);
	check("depth", xcall_depth == 0);

	signal(SIGUSR1, handler);
	kill(getpid(), SIGUSR1);
	check("handler", hits == 1);
	if ((n = setjmp(sigbuf)) == 0) {
		signal(SIGUSR2, jumper);
		spin1(0, getpid());
	}
	check("longjmp from a handler", n == 7 && xcall_depth == 0);

	/* signals that land anywhere in a crossing, from another process */
	hits = 0;
	if ((pid = fork()) == 0) {
		for (i = 0; i < 200; i++)
			if (kill(getppid(), SIGUSR1) < 0)
				break;
		exit(0);
	}
	sum = 0;
	rounds = 0;		/* more than an int counts, on a fast machine */
	do {
		sum += down1(40) + one(5) - 1017;
		rounds++;
	} while (wait3(&status, WNOHANG, (struct rusage *)0) != pid);
	check("signals", hits > 0 && sum == 40L * rounds && xcall_depth == 0);

	pipe(pfd);
	if ((pid = fork()) == 0) {
		dup2(pfd[0], 0);
		execl("/bin/mseg", "mseg", "child", (char *)0);
		_exit(2);
	}
	check("fork", down1(60) == 60);
	write(pfd[1], "x", 1);
	while (wait(&status) != pid)
		;
	check("exec", status == 42 << 8);

	printf(failed ? "mseg: failed\n" : "mseg: all passed\n");
	exit(failed);
}
