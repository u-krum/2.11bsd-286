/*
 * formats.c - printf's floating point conversions, which upstream has in
 * PDP-11 assembly (pdp/stdio/fltpr.s) and the 286 has in C.
 */

#include "ktest.h"

formats()
{
	static double v[] = {
		0.0, 1.0, -1.0, 0.5, -4.25, 100.0, 300000.0, 1234567.0,
		12345678901.0, 0.0001, 0.00001234, -0.000000125, 0.6666666666666,
		1.5e20, 9.9999999, 31.0
	};
	register int i;

	part("formats");
	for (i = 0; i < sizeof (v) / sizeof (v[0]); i++) {
		printf("g %g|%.6g|%.1g|%.3g|%10.4g|%-9g|\n",
		    v[i], v[i], v[i], v[i], v[i], v[i]);
		printf("e %e|%.1e|%.3e|%14.4e|\n", v[i], v[i], v[i], v[i]);
		printf("f %f|%.0f|%.2f|%10.3f|\n", v[i], v[i], v[i], v[i]);
	}
}
