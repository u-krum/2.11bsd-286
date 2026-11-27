/* long and unsigned long: arithmetic, shifts, comparisons, conversions */
long	a = 100000, b = -7, la[4], *lp;
unsigned long ua = 4000000000, ub = 3;
int	i = -3;
unsigned u = 50000;

long
lsq(x)
long x;
{
	return (x * x);
}

long
ladd(x, y, z)
long x, z;
int y;
{
	return (x + y + z);
}

main()
{
	long c, d;
	unsigned long e;
	register int k;

	pl("add", a + b);
	pl("sub", b - a);
	pl("mul", a * b);
	pl("mulc", a * 3);
	pl("div", a / b);
	pl("mod", a % b);
	pl("divn", -a / 300);
	pl("modn", -a % 300);
	pul("udiv", ua / ub);
	pul("umod", ua % ub);
	pul("umul", ua * ub);
	pl("and", a & 0x1ffffL);
	pl("or", a | 0x40000000L);
	pl("xor", a ^ b);
	pl("not", ~a);
	pl("neg", -b);
	pl("shl", a << 3);
	pl("shl16", a << 16);
	pl("shr", b >> 1);
	pl("shr20", a >> 20);
	k = 5;
	pl("shlv", a << k);
	pl("shrv", -a >> k);
	pul("ushr", ua >> 4);
	pul("ushrv", ua >> k);
	pl("itol", (long)i);
	pl("utol", (long)u);
	pl("itol+", i + a);
	pl("ltoi", (long)(int)(a + 70000));
	c = a;
	c += 5; pl("+=", c);
	c -= 200000; pl("-=", c);
	c *= 3; pl("*=", c);
	c /= 7; pl("/=", c);
	c %= 1000; pl("%=", c);
	c <<= 4; pl("<<=", c);
	c >>= 2; pl(">>=", c);
	c |= 0x10000; pl("|=", c);
	c &= 0xfffff; pl("&=", c);
	c ^= 0x55555; pl("^=", c);
	d = 0;
	d++; ++d; d--; pl("d", d);
	c = 65535; c++; pl("c++", c);
	c = 65536; c--; pl("c--", c);
	pl("lsq", lsq(1000L));
	pl("ladd", ladd(1L, i, 70000L));
	for (k = 0; k < 4; k++)
		la[k] = (long)k * 100000;
	lp = &la[1];
	pl("lp", lp[1] + *lp);
	*lp += 7;
	pl("la[1]", la[1]);
	pl("lp-la", (long)(lp - la));
	e = ua;
	e += ub;
	pul("e", e);
	p("cmp1", (a > b) + (a < b) * 2 + (a == 100000L) * 4 + (b != -7) * 8);
	p("cmp2", (a >= 100000) + (b <= -8) * 2 + (b < 0) * 4 + (a > 0) * 8);
	p("cmp3", (ua > ub) + (ua < 5) * 2 + (ua >= 4000000000) * 4);
	p("cmp4", (c != 0) + !c * 2 + (c == 0x75555) * 4 + (a > i) * 8);
	p("cmp5", ((a & 0x10000) != 0) + ((a & 1) == 0) * 2);
	c = 0;
	if (c)
		p("if", 1);
	else if (!c && a)
		p("if", 2);
	return ((int)(a / 1000));
}
