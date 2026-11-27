/*
 * Stores through computed pointers whose value needs a call: the pointer
 * is pushed whole before the value is computed (FS* in the tables), and
 * the store must not add the array's address to it a second time.
 */
int	wa[6];
char	ca[6];
long	la[6];
struct	{ int x, y; } sa[4];

f(n)
{
	return (n * 3 + 1);
}

long
g(n)
{
	return ((long)n * 70000);
}

main()
{
	register int i;
	int j;

	for (i = 0; i < 6; i++) {
		wa[i] = f(i);
		ca[i] = f(i) + 'a';
		la[i] = g(i);
	}
	j = 2;
	wa[j+1] += f(j);
	la[j*2] -= g(j);
	for (i = 0; i < 4; i++)
		sa[i].y = f(i) - sa[i].x;
	for (i = 0; i < 6; i++) {
		p("wa", wa[i]);
		p("ca", ca[i]);
		pl("la", la[i]);
	}
	p("sa", sa[1].y + sa[3].y);
	return (wa[5]);
}
