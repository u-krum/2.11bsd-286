/* pointers, arrays, strings */
int	tab[10], *tp;
char	buf[40];

copy(d, s)
register char *d, *s;
{
	while (*d++ = *s++)
		;
}

len(s)
char *s;
{
	register char *t;

	t = s;
	while (*t)
		t++;
	return (t - s);
}

sum(v, n)
int *v;
{
	int t;

	t = 0;
	while (--n >= 0)
		t += *v++;
	return (t);
}

main()
{
	register int i;
	int loc[5], *lp;
	char *cp;

	for (i = 0; i < 10; i++)
		tab[i] = i * i;
	p("tab[7]", tab[7]);
	p("sum", sum(tab, 10));
	tp = &tab[3];
	p("*tp", *tp);
	p("tp[2]", tp[2]);
	p("tp-tab", tp - tab);
	*tp++ = 99;
	p("tab[3]", tab[3]);
	p("*tp", *tp);
	for (i = 0; i < 5; i++)
		loc[i] = 10 - i;
	lp = loc;
	p("loc", lp[4] + *lp);
	lp += 2;
	*lp += 100;
	p("loc[2]", loc[2]);
	copy(buf, "pointer test");
	prs(buf);
	out('\n');
	p("len", len(buf));
	cp = buf + 8;
	*cp = 0;
	p("len", len(buf));
	cp = &buf[2];
	p("cp[1]", cp[1]);
	p("cmp", (cp > buf) + (tp == &tab[4]) * 2);
	return (len("abc"));
}
