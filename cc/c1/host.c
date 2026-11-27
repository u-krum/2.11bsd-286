/*
 * Host (cross) build of c1: the pieces of the PDP-11 runtime that c1
 * relies on and a modern host does not provide in the same form.
 */

#include "c1.h"

/*
 * c1 allocates tree nodes upward from the break, 1K at a time, and
 * resets to funcbase after each expression (getblk in c12.c, getree in
 * c11.c).  A fixed arena gives it the contiguous break it expects.
 */
#define	ARENA	(64L*1024*1024)

static	char	*arena;
static	char	*brk;

char *
hsbrk(int incr)
{
	char *old;

	if (arena == NULL) {
		if ((arena = malloc(ARENA)) == NULL)
			return((char *)-1);
		brk = arena;
	}
	if (incr < 0 || brk + incr > arena + ARENA)
		return((char *)-1);
	old = brk;
	brk += incr;
	return(old);
}

/*
 * PDP-11 floating point.
 *
 * D format, 64 bits: sign, an 8-bit exponent excess 128, and a 55-bit
 * fraction with a hidden leading bit, the value being 0.1fff... (binary)
 * times 2^(exp-128).  An exponent of 0 means zero.  The words are stored
 * high word first.
 *
 * IEEE double is 1.fff... times 2^(e-1023) with a 52-bit fraction, so
 * the exponent moves by 1023 - 1 - 128 = 894 and the fraction gains three
 * low zero bits.  The target's atof works to 56 bits and may set those
 * three bits where the host's cannot: a constant that is not exact in
 * binary can differ from the native c1's in its last word.
 *
 * F format is the high 32 bits of D, rounded (the FPU's FT bit clear):
 * add half of the lowest kept bit, letting any carry reach the exponent.
 */
static uint64_t
pdp64(double d)
{
	uint64_t u, sign, frac;
	int e;

	memcpy(&u, &d, sizeof u);
	sign = u >> 63;
	e = (int)((u >> 52) & 03777);
	frac = u & ((1ULL << 52) - 1);
	if (e == 0)				/* zero, or below the PDP-11's range */
		return(0);
	e -= 894;
	if (e <= 0)				/* underflow */
		return(0);
	if (e > 0377) {				/* overflow, infinity, NaN: largest */
		e = 0377;
		frac = (1ULL << 52) - 1;
	}
	return(sign << 63 | (uint64_t)e << 55 | frac << 3);
}

void
fp11d(double d, tuint *w)
{
	uint64_t u;

	u = pdp64(d);
	w[0] = u >> 48;
	w[1] = u >> 32;
	w[2] = u >> 16;
	w[3] = u;
}

void
fp11f(double d, tuint *w)
{
	uint64_t u, sign, mag;

	u = pdp64(d);
	sign = u & (1ULL << 63);
	mag = u & ~(1ULL << 63);
	if (mag != 0) {
		mag += 1ULL << 31;
		if ((mag >> 55) > 0377)		/* rounded past the largest */
			mag = 0x7fffffffULL << 32;
	}
	u = sign | mag;
	w[0] = u >> 48;
	w[1] = u >> 32;
}

/*
 * IEEE words, low word first: what a 286 float or double constant is.
 * The host is little-endian where this matters, and the target is too.
 */
void
ieeed(double d, tuint *w)
{
	unsigned char b[8];
	int i;

	memcpy(b, &d, sizeof(b));
	for (i = 0; i < 4; i++)
		w[i] = b[2*i] | b[2*i+1] << 8;
}

void
ieeef(double d, tuint *w)
{
	float f;
	unsigned char b[4];
	int i;

	f = d;
	memcpy(b, &f, sizeof(b));
	for (i = 0; i < 2; i++)
		w[i] = b[2*i] | b[2*i+1] << 8;
}
