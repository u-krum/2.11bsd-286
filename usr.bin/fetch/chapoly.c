/*
 * ChaCha20, Poly1305 and the AEAD made of them (RFC 8439).
 */

#include "crypto.h"

#define	LE32(p)	((word32)(p)[0] | (word32)(p)[1] << 8 | (word32)(p)[2] << 16 | \
		(word32)(p)[3] << 24)

#ifdef ASM286
int	chacha_core(), xor_bytes(), poly_block();	/* crypto286.s */
#else

#define	ROL(x, n)	(((x) << (n)) | ((x) >> (32 - (n))))
#define	QR(a, b, c, d) { \
	x[a] += x[b]; x[d] ^= x[a]; x[d] = ROL(x[d], 16); \
	x[c] += x[d]; x[b] ^= x[c]; x[b] = ROL(x[b], 12); \
	x[a] += x[b]; x[d] ^= x[a]; x[d] = ROL(x[d], 8); \
	x[c] += x[d]; x[b] ^= x[c]; x[b] = ROL(x[b], 7); }

/* The 20 rounds of in, plus in, in out; out is not in. */
static
chacha_core(out, in)
	word32 *out, *in;
{
	register word32 *x;
	register int i;

	x = out;
	for (i = 0; i < 16; i++)
		x[i] = in[i];
	for (i = 0; i < 10; i++) {
		QR(0, 4, 8, 12)
		QR(1, 5, 9, 13)
		QR(2, 6, 10, 14)
		QR(3, 7, 11, 15)
		QR(0, 5, 10, 15)
		QR(1, 6, 11, 12)
		QR(2, 7, 8, 13)
		QR(3, 4, 9, 14)
	}
	for (i = 0; i < 16; i++)
		x[i] += in[i];
}

static
xor_bytes(p, q, n)
	register u8 *p, *q;
	unsigned n;
{
	while (n--)
		*p++ ^= *q++;
}
#endif

/* The state: constants, key, block counter and nonce. */
static
chacha_setup(s, key, nonce, counter)
	word32 *s, counter;
	u8 *key, *nonce;
{
	register int i;

	s[0] = 0x61707865L;
	s[1] = 0x3320646eL;
	s[2] = 0x79622d32L;
	s[3] = 0x6b206574L;
	for (i = 0; i < 8; i++)
		s[4 + i] = LE32(key + 4 * i);
	s[12] = counter;
	for (i = 0; i < 3; i++)
		s[13 + i] = LE32(nonce + 4 * i);
}

/* Both machines here are little endian: a word32's bytes are in order. */
chacha_block(key, nonce, counter, out)
	u8 *key, *nonce, *out;
	word32 counter;
{
	word32 s[16], k[16];

	chacha_setup(s, key, nonce, counter);
	chacha_core(k, s);
	bcopy((char *)k, (char *)out, 64);
}

/* XOR n bytes at p with the key stream from block counter on. */
chacha_xor(key, nonce, counter, p, n)
	u8 *key, *nonce, *p;
	word32 counter;
	unsigned n;
{
	word32 s[16], k[16];
	register unsigned m;

	chacha_setup(s, key, nonce, counter);
	while (n) {
		chacha_core(k, s);
		s[12]++;
		m = n < 64 ? n : 64;
		xor_bytes(p, (u8 *)k, m);
		p += m;
		n -= m;
	}
}

/*
 * Poly1305.  h and r are 16-bit words, least significant first; h has a
 * ninth for what is over 128 bits.  The assembly knows this layout.
 */
struct poly {
	u16	po_r[8];
	u16	po_h[9];
};

#ifndef ASM286
/*
 * h = (h + m + hibit * 2^128) * r, reduced modulo 2^130 - 5 only as far
 * as keeps h under 2^132.
 */
static
poly_block(st, m, hibit)
	struct poly *st;
	u8 *m;
	int hibit;
{
	u16 t[18], *h, *r;
	register int i, k;
	word32 c, lo, p;
	u16 hi;

	h = st->po_h;
	r = st->po_r;
	c = 0;
	for (i = 0; i < 8; i++) {
		c += (word32)h[i] + m[2*i] + ((word32)m[2*i+1] << 8);
		h[i] = c;
		c >>= 16;
	}
	h[8] += (u16)c + hibit;

	/* the product, a column at a time, in 48 bits */
	lo = 0;
	hi = 0;
	for (k = 0; k < 17; k++) {
		for (i = 0; i < 9; i++) {
			if (k - i < 0 || k - i > 7)
				continue;
			p = (word32)h[i] * r[k - i];
			lo += p;
			if (lo < p)
				hi++;
		}
		t[k] = lo;
		lo = lo >> 16 | (word32)hi << 16;
		hi = 0;
	}

	/*
	 * 2^130 is 5: with H the bits from 130 up, add 4H (t[8..15] with
	 * the low two bits clear) and H to the low 130.
	 */
	c = 0;
	for (i = 0; i < 8; i++) {
		c += (word32)t[i] + (i == 0 ? t[8] & ~3 : t[8 + i]);
		h[i] = c;
		c >>= 16;
	}
	h[8] = (t[8] & 3) + (u16)c;
	for (i = 8; i < 15; i++)
		t[i] = t[i] >> 2 | t[i + 1] << 14;
	t[15] >>= 2;
	c = 0;
	for (i = 0; i < 8; i++) {
		c += (word32)h[i] + t[8 + i];
		h[i] = c;
		c >>= 16;
	}
	h[8] += (u16)c;
}
#endif

static
poly_init(st, key)
	struct poly *st;
	u8 *key;
{
	u8 r[16];
	register int i;

	bcopy((char *)key, (char *)r, 16);
	for (i = 3; i < 16; i += 4)
		r[i] &= 15;
	for (i = 4; i < 16; i += 4)
		r[i] &= 252;
	for (i = 0; i < 8; i++)
		st->po_r[i] = r[2*i] | (u16)r[2*i+1] << 8;
	for (i = 0; i < 9; i++)
		st->po_h[i] = 0;
}

/* The tag: h modulo 2^130 - 5, plus the key's second half. */
static
poly_final(st, key, tag)
	struct poly *st;
	u8 *key, *tag;
{
	u16 g[9], *h;
	register int i;
	word32 c;

	h = st->po_h;
	c = (word32)(h[8] >> 2) * 5;
	h[8] &= 3;
	for (i = 0; i < 9; i++) {
		c += h[i];
		h[i] = c;
		c >>= 16;
	}
	/* h is under 2p now: take p off if h + 5 reaches 2^130 */
	c = 5;
	for (i = 0; i < 9; i++) {
		c += h[i];
		g[i] = c;
		c >>= 16;
	}
	if (g[8] >= 4)
		for (i = 0; i < 9; i++)
			h[i] = g[i];
	c = 0;
	for (i = 0; i < 8; i++) {
		c += (word32)h[i] + key[16 + 2*i] + ((word32)key[17 + 2*i] << 8);
		tag[2*i] = c;
		tag[2*i+1] = c >> 8;
		c >>= 16;
	}
}

/* n bytes, the last block short ones filled out with zeros (the AEAD's). */
static
poly_padded(st, p, n)
	struct poly *st;
	u8 *p;
	unsigned n;
{
	u8 last[16];

	for (; n >= 16; p += 16, n -= 16)
		poly_block(st, p, 1);
	if (n) {
		bzero((char *)last, 16);
		bcopy((char *)p, (char *)last, n);
		poly_block(st, last, 1);
	}
}

/* Poly1305 of a whole message under a one-time key. */
poly1305(key, p, n, tag)
	u8 *key, *p, *tag;
	unsigned n;
{
	struct poly st;
	u8 last[16];

	poly_init(&st, key);
	for (; n >= 16; p += 16, n -= 16)
		poly_block(&st, p, 1);
	if (n) {
		bzero((char *)last, 16);
		bcopy((char *)p, (char *)last, n);
		last[n] = 1;
		poly_block(&st, last, 0);
	}
	poly_final(&st, key, tag);
}

static
aead_tag(key, nonce, aad, alen, p, n, tag)
	u8 *key, *nonce, *aad, *p, *tag;
	unsigned alen, n;
{
	struct poly st;
	u8 otk[64], lens[16];

	chacha_block(key, nonce, (word32)0, otk);
	poly_init(&st, otk);
	poly_padded(&st, aad, alen);
	poly_padded(&st, p, n);
	bzero((char *)lens, 16);
	lens[0] = alen;
	lens[1] = alen >> 8;
	lens[8] = n;
	lens[9] = n >> 8;
	poly_block(&st, lens, 1);
	poly_final(&st, otk, tag);
}

/* Encrypt n bytes at p in place and write their tag. */
aead_seal(key, nonce, aad, alen, p, n, tag)
	u8 *key, *nonce, *aad, *p, *tag;
	unsigned alen, n;
{
	chacha_xor(key, nonce, (word32)1, p, n);
	aead_tag(key, nonce, aad, alen, p, n, tag);
}

/* Check the tag and decrypt in place; -1, with p untouched, if it is bad. */
aead_open(key, nonce, aad, alen, p, n, tag)
	u8 *key, *nonce, *aad, *p, *tag;
	unsigned alen, n;
{
	u8 want[16];
	register int i, diff;

	aead_tag(key, nonce, aad, alen, p, n, want);
	diff = 0;
	for (i = 0; i < 16; i++)
		diff |= want[i] ^ tag[i];
	if (diff)
		return (-1);
	chacha_xor(key, nonce, (word32)1, p, n);
	return (0);
}
