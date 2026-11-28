/*
 * cc.c - what the boot test compiles on the 286: cpp, c0 and c1 must write
 * there exactly the assembly they write on the build's host.  Macros,
 * conditionals, long and floating arithmetic and constants (which c0 and
 * c1 convert themselves), structures, bit-fields and a switch.
 */
#include "cc.h"

#if N > 8 && defined(MAX)
int	size = MAX(N, 4) * 2;
#else
int	size = 0;
#endif

long	big = 100000L * 3;
double	tenth = 0.1, pi = 3.14159265358979, tiny = 1.5e-7, huge = 6.02e23;
float	third = 0.333333343;
struct	point points[N];
char	*names[] = { "none", "one", "many" };

long
total(p, n)
	register struct point *p;
	int n;
{
	long sum = 0;

	while (n-- > 0) {
		sum += p->weight * p->x / (p->y | 1);
		p->seen = 1;
		p++;
	}
	return (sum);
}

double
scale(x)
	double x;
{
	return (x * 2.7182818 + tenth - 1.0 / 3.0 + 12345.678);
}

char *
name(n)
	unsigned n;
{
	switch (n % 7) {
	case 0:
		return (names[0]);
	case 1:
		return (names[1]);
	case 2: case 3: case 4: case 5:
		return (names[2]);
	}
	return (n > 40000 ? "huge" : (char *)0);
}
