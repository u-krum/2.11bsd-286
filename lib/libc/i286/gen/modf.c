/*
 * modf and ldexp for the 286's IEEE doubles (docs/ABI.md section 5),
 * which upstream has only as PDP-11 assembly (pdp/gen/modf.s, ldexp.s).
 * A double is four words in memory, the low word of the fraction first;
 * the last holds the sign, the 11-bit exponent and the fraction's top
 * four bits.
 */

#include <errno.h>

union	dbl {
	double	d;
	unsigned w[4];
};

#define	EXP(u)		(((u).w[3] >> 4) & 0x7ff)
#define	BIAS		1023
#define	TWO54		18014398509481984.0

/*
 * modf(value, iptr): the fractional part of value, and its integral part
 * at iptr, both with value's sign.
 */
double
modf(value, iptr)
	double value, *iptr;
{
	union dbl u;
	register int e, bits, i;

	u.d = value;
	e = EXP(u) - BIAS;
	if (e < 0) {			/* no integral part */
		u.w[0] = u.w[1] = u.w[2] = 0;
		u.w[3] &= 0x8000;
		*iptr = u.d;
		return (value);
	}
	if (e >= 52) {			/* no fraction, or an infinity */
		*iptr = value;
		u.w[0] = u.w[1] = u.w[2] = 0;
		u.w[3] &= 0x8000;
		return (u.d);
	}
	bits = 52 - e;			/* the fraction's bits to clear */
	for (i = 0; bits > 0; i++) {
		if (bits >= 16) {
			u.w[i] = 0;
			bits -= 16;
		} else {
			u.w[i] &= ~((1 << bits) - 1);
			bits = 0;
		}
	}
	*iptr = u.d;
	return (value - u.d);
}

/*
 * ldexp(value, exp): value times 2 to the exp; on overflow an infinity
 * and ERANGE, on underflow a subnormal or zero.
 */
double
ldexp(value, exp)
	double value;
	int exp;
{
	union dbl u;
	register int e;

	if (value == 0)
		return (value);
	u.d = value;
	e = EXP(u);
	if (e == 0x7ff)			/* an infinity */
		return (value);
	if (e == 0) {			/* a subnormal: normalise it first */
		u.d *= TWO54;
		e = EXP(u) - 54;
	}
	if (exp > 4096)
		exp = 4096;
	else if (exp < -4096)
		exp = -4096;
	e += exp;
	if (e >= 0x7ff) {
		errno = ERANGE;
		u.w[0] = u.w[1] = u.w[2] = 0;
		u.w[3] = (u.w[3] & 0x8000) | 0x7ff0;
		return (u.d);
	}
	if (e <= 0) {			/* the result is subnormal, or 0 */
		if (e <= -54) {
			errno = ERANGE;
			u.w[0] = u.w[1] = u.w[2] = 0;
			u.w[3] &= 0x8000;
			return (u.d);
		}
		u.w[3] = (u.w[3] & 0x800f) | ((e + 54) << 4);
		return (u.d / TWO54);
	}
	u.w[3] = (u.w[3] & 0x800f) | (e << 4);
	return (u.d);
}
