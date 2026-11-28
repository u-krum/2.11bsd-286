/* mseg1.c - mseg's code segment 1 */

int	two(), down2(), thrower(), back(), onemore();
extern	int hits;

one(n)
	int n;
{
	return (two(n - 2) - 2000 + back(n) + 1);	/* 1017 for 5 */
}

onemore(n)
	int n;
{
	return (n + 1);
}

down1(n)
	int n;
{
	return (n == 0 ? 0 : down2(n - 1) + 1);
}

compare(a, b)
	int *a, *b;
{
	return (*a - *b);
}

/* setjmp here, longjmp from segment 2: back into the way in */
catch1(env)
	int *env;
{
	register int n, kept;

	kept = 1000;
	if ((n = setjmp(env)) == 0)
		thrower(env, 10, 9);
	return (kept + n);
}

handler()
{
	hits += onemore(0);
}

/* send ourselves SIGUSR2 from here: the handler jumps out */
spin1(n, pid)
	int n, pid;
{
	kill(pid, 31);		/* SIGUSR2 */
	return (n);
}
