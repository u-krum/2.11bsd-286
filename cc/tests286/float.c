/*
 * Floating point: double and float arithmetic, conversion, comparison,
 * arguments and results.
 *
 * Every value here is exact in binary, and everything printed is an int
 * or a long, so the PDP-11's 56-bit doubles and the 286's IEEE ones give
 * the same answers, and expect/float.out is the PDP-11's.
 */
double	gd = 1.5;
double	dz = 0.0;
double	darr[4];
float	gs = -0.5;
float	farr[3];
int	gi;
long	gl;

struct pt {
	double	d;
	float	f;
	int	i;
};
struct pt gpt;

double
dadd(a, b)
double a, b;
{
	return (a + b);
}

double
dmul(a, b)
double a, b;
{
	return (a * b);
}

float
fhalf(x)
float x;
{
	return (x / 2.0);
}

double
dscale(x, n)
double x;
int n;
{
	double y;

	y = x;
	while (n-- > 0)
		y = y * 2.0;
	return (y);
}

/* a call that does floating point of its own, for the right operand */
double *
dpset()
{
	darr[3] = 1.0;
	return (&darr[3]);
}

int
one()
{
	return (1);
}

main()
{
	double x, y;
	float s, t;
	int i;
	long l;
	unsigned long ul;

	/* constants, assignment, and int to double */
	x = 1.5;
	p("set", (int)(x * 100));
	x = -2.25;
	p("negc", (int)(x * 100));
	x = dz;
	p("zero", (int)(x + 1));
	x = gi = 3;
	p("int", (int)(x * 10));
	l = 100000;
	x = l;
	p("long", (int)(x / 1000));
	ul = 2000000000;
	ul = ul + ul;			/* 4000000000, unsigned */
	x = ul;
	p("ulong", (int)(x / 1000000));

	/* double to int and long */
	x = 3.75;
	p("toi", (int)x);
	x = -3.75;
	p("toin", (int)x);
	x = 1234567.0;
	pl("tol", (long)x);
	x = -1234567.0;
	pl("toln", (long)x);
	/* a zero converted just after something else: nothing may be left */
	x = 1234567.0;
	pl("tolz1", (long)x);
	x = 0.0;
	pl("tolz", (long)x);
	p("toiz", (int)x);
	x = -1.0;
	p("toiz2", (int)x);
	x = 0.0;
	p("toiz3", (int)x);

	/* arithmetic, both operands variables */
	x = 1.5;
	y = 2.25;
	p("add", (int)((x + y) * 100));
	p("sub", (int)((x - y) * 100));
	p("mul", (int)((x * y) * 100));
	p("div", (int)((y / x) * 100));
	p("neg", (int)(-x * 100));
	p("addn", (int)((x + 1.5) * 100));
	p("subc", (int)((x - 0.5) * 100));
	p("mulc", (int)((x * 4.0) * 100));
	p("divc", (int)((y / 0.75) * 100));

	/* the left operand in memory, the right one computed */
	gd = 1.25;
	p("mem", (int)((gd + x * 2.0) * 100));
	p("mem2", (int)((gd * gd - x) * 100));

	/* arrays and pointers */
	darr[0] = 1.0;
	darr[1] = 2.5;
	farr[1] = 0.75;
	p("arr", (int)((darr[0] + darr[1]) * 100));
	i = 1;
	p("arrv", (int)(darr[i] * 100));
	p("farr", (int)(farr[i] * 100));
	{
		double *dp;
		float *sp;

		dp = darr;
		sp = farr;
		p("ptr", (int)(*dp * 100));
		p("ptr2", (int)(*(dp + 1) * 100));
		p("sptr", (int)(*(sp + 1) * 100));
		*dp = 7.5;
		p("pst", (int)(darr[0] * 10));
		*(dp + 1) += 0.5;
		p("padd", (int)(darr[1] * 10));
	}

	/* structure members */
	{
		struct pt v;
		struct pt *pp;

		pp = &v;
		v.d = 2.0;
		v.f = 0.5;
		v.i = 3;
		pp->d += 1.5;
		pp->f *= 2.0;
		p("smem", (int)(v.d * 10));
		p("sadd", (int)(pp->d * 10));
		p("sflt", (int)(pp->f * 100));
		gpt = v;
		p("scopy", (int)(gpt.d * 10));
		p("scm", (int)(gpt.f * 100));
		p("sint", gpt.i);
	}

	/* an index that is an expression, and a call as the value stored */
	darr[i * 2] = dmul(x, 2.0);
	p("idx", (int)(darr[2] * 10));

	/* compound assignment */
	x = 10.0;
	x += 2.5;
	p("+=", (int)(x * 10));
	x -= 5.0;
	p("-=", (int)(x * 10));
	x *= 4.0;
	p("*=", (int)(x * 10));
	x /= 8.0;
	p("/=", (int)(x * 100));
	++x;
	p("pre", (int)(x * 100));
	--x;
	p("pred", (int)(x * 100));
	gd += x;
	p("m+=", (int)(gd * 100));

	/* float variables, widening and narrowing */
	s = 3.5;
	t = -0.25;
	p("fadd", (int)((s + t) * 100));
	p("fmul", (int)((s * t) * 100));
	p("fdiv", (int)((s / 2.0) * 100));
	x = s;
	p("widen", (int)(x * 100));
	s = x;
	p("narrow", (int)(s * 100));
	s = 0.5;
	p("fint", (int)(s * 10));
	gs = s;
	p("fglob", (int)(gs * 10));

	/* comparisons */
	p("lt", x < 1.0);
	p("le", x <= 3.5);
	p("gt", x > 3.5);
	p("ge", x >= 3.5);
	p("eq", x == 3.5);
	p("ne", x != 3.5);
	p("eqz", dz == 0.0);
	p("ltn", -1.5 < 0.5);
	p("cmp", (x < 1.0) + (x > 1.0) * 2 + (x == 3.5) * 4);
	if (x > 1.0)
		p("if", 1);
	else
		p("if", 0);
	if (!dz)
		p("not", 1);
	else
		p("not", 0);
	if (dz)
		p("nz", 1);
	else
		p("nz", 0);
	if (dz || x)
		p("or", 1);
	if (dz && x)
		p("and", 1);
	else
		p("and", 0);
	y = x ? 2.0 : 3.0;
	p("q", (int)(y * 10));

	/* arguments and results */
	x = 1.25;
	y = 2.0;
	p("call", (int)(dadd(x, y) * 100));
	p("call2", (int)(dmul(dadd(x, y), 2.0) * 100));
	p("call3", (int)(dscale(1.5, 3) * 10));
	s = 5.0;
	p("fcall", (int)(fhalf(s) * 100));
	p("fcall2", (int)(fhalf(1.5) * 100));
	p("mixed", (int)(dadd(x, dscale(y, -1)) * 100));

	/* a long expression, and one that needs the stack */
	x = (1.5 + 2.5) * (3.0 - 1.0) / (1.0 + 1.0);
	p("expr", (int)(x * 100));
	x = 1.0;
	y = x + (x + (x + (x + (x + (x + (x + 1.0))))));
	p("deep", (int)(y * 10));

	/* an int compared with a double, and a double with an int */
	i = 2;
	x = 2.0;
	p("icmp", i < x);
	p("icmp2", x > i);
	x = i;
	p("icnv", (int)(x * 10));

	/*
	 * a right operand with a call in it, and the left one already
	 * loaded: the callee uses the accumulators too
	 */
	x = 8.0;
	p("rcall", (int)(x - *dpset()));
	darr[0] = 2.0;
	darr[1] = 3.0;
	darr[2] = 5.0;
	p("ridx", (int)(x - darr[one()]));
	p("ridx2", (int)(x / darr[one() + 1] * 10));
	p("ridx3", (int)(x * darr[one()]));
	p("rcmp", x > *dpset());

	return (gi + (int)gd);
}
