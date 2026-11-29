/*
 * X25519 (RFC 7748): the Montgomery ladder on Curve25519.
 *
 * A field element is 16 words of 16 bits, least significant first: any
 * value under 2^256, congruent to the element modulo p = 2^255 - 19.
 * 2^256 is 38 modulo p, so what overflows the top comes back in at the
 * bottom times 38.  Only fe_pack() reduces fully.  The arithmetic and
 * fe_pack() are not static so that the test can reach them.
 */

#include "crypto.h"

typedef u16 fe[16];

int	fe_add(), fe_sub(), fe_mul(), fe_pack();

#ifdef ASM286
int	fe_swap();			/* these but fe_pack are in crypto286.s */
#else

/* r = a + c * 38, where c * 38 fits 32 bits and r may be a. */
static
fe_fold(r, c)
	u16 *r;
	word32 c;
{
	register int i;

	c *= 38;
	do {
		for (i = 0; i < 16; i++) {
			c += r[i];
			r[i] = c;
			c >>= 16;
		}
		c *= 38;
	} while (c);
}

fe_add(r, a, b)
	u16 *r, *a, *b;
{
	register int i;
	word32 c;

	c = 0;
	for (i = 0; i < 16; i++) {
		c += (word32)a[i] + b[i];
		r[i] = c;
		c >>= 16;
	}
	fe_fold(r, c);
}

fe_sub(r, a, b)
	u16 *r, *a, *b;
{
	register int i;
	word32 c;
	int borrow;

	borrow = 0;
	for (i = 0; i < 16; i++) {
		c = (word32)a[i] - b[i] - borrow;
		r[i] = c;
		borrow = (c >> 16) != 0;
	}
	/* a borrow out added 2^256, which is 38 too much */
	while (borrow) {
		borrow = 38;
		for (i = 0; i < 16; i++) {
			c = (word32)r[i] - borrow;
			r[i] = c;
			borrow = (c >> 16) != 0;
		}
	}
}

fe_mul(r, a, b)
	u16 *r, *a, *b;
{
	u16 t[32];
	register int i, k;
	word32 lo, p, c;
	u16 hi;

	lo = 0;
	hi = 0;
	for (k = 0; k < 31; k++) {
		for (i = 0; i < 16; i++) {
			if (k - i < 0 || k - i > 15)
				continue;
			p = (word32)a[i] * b[k - i];
			lo += p;
			if (lo < p)
				hi++;
		}
		t[k] = lo;
		lo = lo >> 16 | (word32)hi << 16;
		hi = 0;
	}
	t[31] = lo;
	c = 0;
	for (i = 0; i < 16; i++) {
		c += (word32)t[16 + i] * 38 + t[i];
		r[i] = c;
		c >>= 16;
	}
	fe_fold(r, c);
}

/* Exchange a and b if bit is 1, in the same time either way. */
static
fe_swap(a, b, bit)
	u16 *a, *b;
	int bit;
{
	register int i;
	u16 mask, t;

	mask = -bit;
	for (i = 0; i < 16; i++) {
		t = mask & (a[i] ^ b[i]);
		a[i] ^= t;
		b[i] ^= t;
	}
}
#endif

static
fe_copy(r, a)
	u16 *r, *a;
{
	bcopy((char *)a, (char *)r, sizeof(fe));
}

/* r = a^(2^n). */
static
fe_sqn(r, a, n)
	u16 *r, *a;
	int n;
{
	fe_mul(r, a, a);
	while (--n)
		fe_mul(r, r, r);
}

/* r = 1/z = z^(p-2), p - 2 being 2^255 - 21. */
static
fe_invert(r, z)
	u16 *r, *z;
{
	fe z2, z9, z11, a, b, c, t;

	fe_mul(z2, z, z);
	fe_sqn(t, z2, 2);
	fe_mul(z9, t, z);
	fe_mul(z11, z9, z2);
	fe_mul(t, z11, z11);
	fe_mul(a, t, z9);		/* z^(2^5 - 1) */
	fe_sqn(t, a, 5);
	fe_mul(a, t, a);		/* z^(2^10 - 1) */
	fe_sqn(t, a, 10);
	fe_mul(b, t, a);		/* z^(2^20 - 1) */
	fe_sqn(t, b, 20);
	fe_mul(b, t, b);		/* z^(2^40 - 1) */
	fe_sqn(t, b, 10);
	fe_mul(a, t, a);		/* z^(2^50 - 1) */
	fe_sqn(t, a, 50);
	fe_mul(b, t, a);		/* z^(2^100 - 1) */
	fe_sqn(t, b, 100);
	fe_mul(c, t, b);		/* z^(2^200 - 1) */
	fe_sqn(t, c, 50);
	fe_mul(a, t, a);		/* z^(2^250 - 1) */
	fe_sqn(t, a, 5);
	fe_mul(r, t, z11);		/* z^(2^255 - 21) */
}

/* The 32 bytes of a, fully reduced. */
fe_pack(out, a)
	u8 *out;
	u16 *a;
{
	fe t, g;
	register int i, n;
	word32 c;

	fe_copy(t, a);
	/* bit 255 is 19; twice brings anything under 2^255 */
	for (n = 0; n < 2; n++) {
		c = (word32)(t[15] >> 15) * 19;
		t[15] &= 0x7fff;
		for (i = 0; i < 16; i++) {
			c += t[i];
			t[i] = c;
			c >>= 16;
		}
	}
	/* t >= p if t + 19 reaches 2^255, and t - p is then the rest */
	c = 19;
	for (i = 0; i < 16; i++) {
		c += t[i];
		g[i] = c;
		c >>= 16;
	}
	if (g[15] & 0x8000) {
		g[15] &= 0x7fff;
		fe_copy(t, g);
	}
	for (i = 0; i < 16; i++) {
		out[2*i] = t[i];
		out[2*i+1] = t[i] >> 8;
	}
}

/* out = scalar times the point whose u coordinate is point. */
x25519(out, scalar, point)
	u8 *out, *scalar, *point;
{
	static fe x1, x2, z2, x3, z3, a, aa, b, bb, e, c, d, da, cb, a24;
	u8 k[32];
	register int t, i;
	int bit, swap;

	bcopy((char *)scalar, (char *)k, 32);
	k[0] &= 248;
	k[31] &= 127;
	k[31] |= 64;
	for (i = 0; i < 16; i++) {
		x1[i] = point[2*i] | (u16)point[2*i+1] << 8;
		x2[i] = z2[i] = z3[i] = a24[i] = 0;
	}
	x1[15] &= 0x7fff;
	x2[0] = 1;
	fe_copy(x3, x1);
	z3[0] = 1;
	a24[0] = 0xdb41;		/* 121665 */
	a24[1] = 1;

	swap = 0;
	for (t = 254; t >= 0; t--) {
		bit = (k[t >> 3] >> (t & 7)) & 1;
		swap ^= bit;
		fe_swap(x2, x3, swap);
		fe_swap(z2, z3, swap);
		swap = bit;
		fe_add(a, x2, z2);
		fe_mul(aa, a, a);
		fe_sub(b, x2, z2);
		fe_mul(bb, b, b);
		fe_sub(e, aa, bb);
		fe_add(c, x3, z3);
		fe_sub(d, x3, z3);
		fe_mul(da, d, a);
		fe_mul(cb, c, b);
		fe_add(a, da, cb);
		fe_mul(x3, a, a);
		fe_sub(b, da, cb);
		fe_mul(b, b, b);
		fe_mul(z3, x1, b);
		fe_mul(x2, aa, bb);
		fe_mul(c, a24, e);
		fe_add(c, aa, c);
		fe_mul(z2, e, c);
	}
	fe_swap(x2, x3, swap);
	fe_swap(z2, z3, swap);
	fe_invert(z3, z2);
	fe_mul(x2, x2, z3);
	fe_pack(out, x2);
}

/* The public key of a private one: scalar times the base point, u = 9. */
x25519_base(out, scalar)
	u8 *out, *scalar;
{
	u8 nine[32];

	bzero((char *)nine, 32);
	nine[0] = 9;
	x25519(out, scalar, nine);
}
