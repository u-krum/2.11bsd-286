/*
 * Code generation sampler for c1: one function per area of the code
 * tables.  gen.s is what 2.11BSD's own c0 and c1 make of this file on a
 * PDP-11; gen.sh checks that the host-built passes make the same.
 * Floating constants are exact in binary, so the host's conversion of
 * them is exact too (see host.c).
 */
struct	rec {
	int	a, b;
	char	c;
	unsigned u : 5, v : 3, : 0, w : 9;
	long	l;
} r1, r2, *rp, ra[10];

char	cbuf[100], *cp;
unsigned char ub[20];
int	iv, *ip, (*fp)();
unsigned uv;
long	lv, la[4];
unsigned long ulv;
float	fv = 0.5;
double	dv = 1.25, da[3] = { 2.0, -3.5, 0.0625 };
static	int sv = 077777;
char	*msg = "a\tstring\n";

int f1();

ints(a, b)
register int a;
int b;
{
	register int i;
	int x;

	x = a * b + a / b - a % b;
	x = (x << 3) | (b >> 2) ^ ~a & 0377;
	i = -x;
	i += 5; i -= 7; i *= 3; i /= 9; i %= 4;
	i <<= 2; i >>= 1; i &= 017; i |= 0100; i ^= 1;
	x = a++ + --b;
	x = i ? a : b;
	return (x > 0 && i < 10 || a == b);
}

unsigneds(u)
unsigned u;
{
	unsigned w;

	w = u / 10 + u % 7;
	w = (w >> 4) + uv / u;
	uv >>= 3;
	return (w < u) + (uv >= 65000);
}

chars(s)
register char *s;
{
	register c;
	unsigned char uc;

	while (c = *s++)
		if (c >= 'a' && c <= 'z')
			*cp++ = c - 'a' + 'A';
	uc = ub[3];
	ub[4] = uc + 1;
	*cp = '\0';
	return (cp - cbuf);
}

longs(l, m)
long l, m;
{
	long t;

	t = l * m + l / m - l % m;
	t = (t << 5) + (lv >> 3) + 100000L;
	lv += t; lv -= 1; lv++; --lv;
	ulv = ulv / 3 + (ulv >> 1);
	la[iv] = t & 077777L;
	if (t < m || l == 0 || ulv > 70000)
		return ((int)t);
	return (lv != t);
}

floats(x)
double x;
{
	double y;
	float z;

	y = x * dv + 1.0 / x - fv;
	z = y;
	iv = y;
	lv = x;
	y = iv + lv + z;
	da[iv] = -y;
	if (y > 2.0 || x <= 0.5)
		return (1);
	return (y != x);
}

structs()
{
	struct rec t;

	t = r1;
	r2 = t;
	rp = &ra[iv];
	rp->a = rp[1].b + ra[2].c;
	rp->u = 7;
	rp->v += 1;
	rp->w = iv;
	t.l = rp->l + r1.u;
	return (rp->u + t.w);
}

switches(n)
{
	switch (n) {
	case 1: case 2: case 3: case 4: case 5: case 6:
		return (n * 2);
	}
	switch (n) {
	case 10: iv = 1; break;
	case 20: iv = 2; break;
	case 300: iv = 3; break;
	default: iv = 4;
	}
	switch (n) {
	case 1: case 100: case 200: case 300: case 400: case 500:
	case 600: case 700: case 800: case 900: case 1000: case -1:
		return (5);
	}
	return (0);
}

calls()
{
	int i;

	for (i = 0; i < 10; i++)
		iv += f1(i, cbuf, lv, dv);
	fp = f1;
	iv = (*fp)(iv) + fp(1, 2);
	do
		iv--;
	while (iv > 0 && f1(iv));
	return (f1());
}
