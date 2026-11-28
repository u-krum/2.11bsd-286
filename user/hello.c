/*
 * hello.c - a child for the boot test: it says who it is and what it was
 * given, and exits with a status init reports.
 */

int	counter = 3;		/* initialized data */
char	buf[64];		/* bss */

puts(s)
	register char *s;
{
	register char *p;

	for (p = s; *p; p++)
		;
	write(1, s, p - s);
}

putn(n)
	register int n;
{
	char b[8];
	register char *p;

	p = &b[7];
	*p = 0;
	do {
		*--p = '0' + n % 10;
		n /= 10;
	} while (n);
	puts(p);
}

main(argc, argv)
	int argc;
	char **argv;
{
	register int i;
	long big;

	puts("hello: pid ");
	putn(getpid());
	puts(", parent ");
	putn(getppid());
	puts(", args:");
	for (i = 0; i < argc; i++) {
		puts(" ");
		puts(argv[i]);
	}
	puts("\n");
	big = 100000L;
	big = big * 7 + buf[10];
	puts("hello: 700000 is ");
	putn((int)(big / 1000));
	puts(" thousand\n");
	return (counter + 39);
}
