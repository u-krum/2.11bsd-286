/* mseg2.c - mseg's code segment 2 */

int	back(), down1();

two(n)
	int n;
{
	return (n < 0 ? n : 3000 + back(n));
}

long
product(a, b)
	long a, b;
{
	return (a * b);
}

down2(n)
	int n;
{
	return (n == 0 ? 0 : down1(n - 1) + 1);
}

thrower(env, depth, val)
	int *env;
	int depth, val;
{
	if (depth > 0)
		return (thrower(env, depth - 1, val));
	longjmp(env, val);
}
