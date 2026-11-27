/* integer arithmetic, signed and unsigned, constants and variables */
int	a = 1000, b = -7, z;
unsigned u = 65000, v = 3;

main()
{
	register int i, j;
	int k, m;
	unsigned w;

	i = 37; j = -5; k = 12; m = 0;
	p("add", i + j);
	p("sub", j - i);
	p("mul", i * j);
	p("mulc", i * 10);
	p("muln", j * -3);
	p("div", i / j);
	p("mod", i % j);
	p("divn", -i / 5);
	p("modn", -i % 5);
	p("divc", a / 7);
	p("modc", a % 7);
	p("and", i & 0x1e);
	p("or", i | 0x100);
	p("xor", i ^ k);
	p("not", ~i);
	p("neg", -j);
	p("shl", i << 3);
	p("shr", j >> 1);
	p("shlv", k << (i & 3));
	p("shrv", a >> (k - 9));
	w = u / v;
	pu("udiv", w);
	pu("umod", u % v);
	pu("ushr", u >> 4);
	pu("umul", u * v);
	pu("uconst", u / 1000);
	i += 5; p("+=", i);
	i -= 50; p("-=", i);
	i *= 3; p("*=", i);
	i /= 4; p("/=", i);
	i %= 3; p("%=", i);
	k <<= 2; p("<<=", k);
	k >>= 1; p(">>=", k);
	k |= 0x41; p("|=", k);
	k &= 0x3f; p("&=", k);
	k ^= 0x55; p("^=", k);
	a /= b; p("a/=b", a);
	m = a * b + i * j - k / 3;
	p("expr", m);
	m = (a + b) * (i - j) / (k | 1);
	p("expr2", m);
	p("wrap", 32767 + i - i + 1);
	p("cmp", (i < j) + (i > j) * 2 + (i == i) * 4 + (u > 3) * 8);
	z = 5; z++; ++z; z--; p("z", z);
	return (z);
}
