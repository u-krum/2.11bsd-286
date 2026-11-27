/* calls: recursion, many arguments, function pointers, register variables */
fact(n)
{
	return (n <= 1 ? 1 : n * fact(n - 1));
}

fib(n)
{
	if (n < 2)
		return (n);
	return (fib(n - 1) + fib(n - 2));
}

many(a, b, c, d, e, f)
{
	return (a - b + c - d + e - f);
}

twice(f, x)
int (*f)();
{
	return ((*f)((*f)(x)));
}

inc(x)
{
	return (x + 1);
}

dbl(x)
{
	return (x * 2);
}

int	(*fp)() = dbl;

regs(a, b)
register int a, b;
{
	register int c;

	c = a * b;
	a = c - b;
	b = a + fact(4);
	return (a + b + c);
}

main()
{
	int (*g)();

	p("fact", fact(7));
	p("fib", fib(15));
	p("many", many(1, 2, 3, 4, 5, 6));
	p("twice", twice(inc, 5) + twice(dbl, 5));
	p("fp", (*fp)(21) + fp(1));
	g = inc;
	p("g", g(g(g(1))));
	p("regs", regs(6, 7));
	p("nest", fact(3) + fib(fact(3)) * many(fib(5), 1, 1, 1, 1, inc(1)));
	return (fact(4));
}
