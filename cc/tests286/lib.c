/*
 * What the tests print with.  Portable K&R C over one primitive, out(c),
 * which writes a byte: on the 286 the harness's debug console
 * (tools/run286/rt.asm), on the PDP-11 a write(2) (pdpout.c).  So a test
 * prints the same text on both, and the PDP-11's is its expected output.
 */
prs(s)
register char *s;
{
	while (*s)
		out(*s++);
}

pru(u)
unsigned u;
{
	if (u >= 10)
		pru(u/10);
	out((int)(u%10) + '0');
}

pri(n)
{
	if (n < 0) {
		out('-');
		pru((unsigned)-n);	/* -(-32768) is 32768 as unsigned */
	} else
		pru(n);
}

/* "name value\n" */
p(name, v)
char *name;
{
	prs(name);
	out(' ');
	pri(v);
	out('\n');
}

pu(name, v)
char *name;
unsigned v;
{
	prs(name);
	out(' ');
	pru(v);
	out('\n');
}
