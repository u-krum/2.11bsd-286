/* chars, signed and unsigned, and their conversions */
char	c = -3, s[] = "Hello";
unsigned char uc = 200;

main()
{
	register char *q;
	char d;
	unsigned char e;
	int i;

	p("c", c);
	p("uc", uc);
	d = 130;
	p("d", d);
	e = 130;
	p("e", e);
	i = c + uc;
	p("c+uc", i);
	d = c * 2;
	p("d", d);
	e = uc + 100;
	p("e", e);
	for (q = s; *q; q++)
		*q += 1;
	prs(s);
	out('\n');
	p("s[1]", s[1]);
	i = (char)300;
	p("(char)300", i);
	i = (unsigned char)c;
	p("(uchar)c", i);
	c++;
	p("c++", c);
	uc += 60;
	p("uc+=60", uc);
	p("cmp", (c < 0) + (uc > 250) * 2 + (s[0] == 'I') * 4);
	return (0);
}
