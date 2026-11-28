/*
 * main.c - with cc.c, a program the boot test compiles and links on the
 * 286 with cc, headers and libraries and all; it must come out as cc286
 * made it on the build's host.
 */
#include <sys/types.h>
#include <stdio.h>
#include <math.h>
#include "cc.h"

extern	struct	point points[];
long	total();
double	scale();
char	*name();

main()
{
	register int i;

	for (i = 0; i < N; i++) {
		points[i].x = i + 1;
		points[i].y = 2 * i;
		points[i].weight = 100000L + i;
	}
	printf("total %ld\n", total(points, N));
	printf("scale %.6g sqrt %.6g\n", scale(2.0), sqrt(2.0));
	printf("%s %s %s\n", name(0), name(8), name(12345));
	exit(0);
}
