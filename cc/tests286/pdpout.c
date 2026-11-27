/* out(c) for the PDP-11 side of the tests: see lib.c */
out(c)
{
	char b;

	b = c;
	write(1, &b, 1);
}
