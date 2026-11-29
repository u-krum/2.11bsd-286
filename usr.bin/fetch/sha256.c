/*
 * SHA-256 (FIPS 180-4), HMAC (RFC 2104) and TLS 1.3's HKDF-Expand-Label
 * (RFC 8446 section 7.1).  HKDF-Extract is hmac_sha256() with the salt
 * as the key.
 */

#include "crypto.h"

#ifdef ASM286
int	sha_block();			/* crypto286.s */
#else

static word32 K[64] = {
	0x428a2f98L, 0x71374491L, 0xb5c0fbcfL, 0xe9b5dba5L,
	0x3956c25bL, 0x59f111f1L, 0x923f82a4L, 0xab1c5ed5L,
	0xd807aa98L, 0x12835b01L, 0x243185beL, 0x550c7dc3L,
	0x72be5d74L, 0x80deb1feL, 0x9bdc06a7L, 0xc19bf174L,
	0xe49b69c1L, 0xefbe4786L, 0x0fc19dc6L, 0x240ca1ccL,
	0x2de92c6fL, 0x4a7484aaL, 0x5cb0a9dcL, 0x76f988daL,
	0x983e5152L, 0xa831c66dL, 0xb00327c8L, 0xbf597fc7L,
	0xc6e00bf3L, 0xd5a79147L, 0x06ca6351L, 0x14292967L,
	0x27b70a85L, 0x2e1b2138L, 0x4d2c6dfcL, 0x53380d13L,
	0x650a7354L, 0x766a0abbL, 0x81c2c92eL, 0x92722c85L,
	0xa2bfe8a1L, 0xa81a664bL, 0xc24b8b70L, 0xc76c51a3L,
	0xd192e819L, 0xd6990624L, 0xf40e3585L, 0x106aa070L,
	0x19a4c116L, 0x1e376c08L, 0x2748774cL, 0x34b0bcb5L,
	0x391c0cb3L, 0x4ed8aa4aL, 0x5b9cca4fL, 0x682e6ff3L,
	0x748f82eeL, 0x78a5636fL, 0x84c87814L, 0x8cc70208L,
	0x90befffaL, 0xa4506cebL, 0xbef9a3f7L, 0xc67178f2L
};

#define	ROR(x, n)	(((x) >> (n)) | ((x) << (32 - (n))))

static
sha_block(h, p)
	word32 *h;
	u8 *p;
{
	word32 w[64], v[8], t1, t2, x;
	register int i, j;

	for (i = 0; i < 16; i++, p += 4)
		w[i] = (word32)p[0] << 24 | (word32)p[1] << 16 |
		    (word32)p[2] << 8 | (word32)p[3];
	for (; i < 64; i++) {
		x = w[i-15];
		t1 = ROR(x, 7) ^ ROR(x, 18) ^ (x >> 3);
		x = w[i-2];
		t2 = ROR(x, 17) ^ ROR(x, 19) ^ (x >> 10);
		w[i] = w[i-16] + t1 + w[i-7] + t2;
	}
	for (i = 0; i < 8; i++)
		v[i] = h[i];
	for (i = 0; i < 64; i++) {
		x = v[4];
		t1 = ROR(x, 6) ^ ROR(x, 11) ^ ROR(x, 25);
		t1 += v[7] + (v[6] ^ (x & (v[5] ^ v[6]))) + K[i] + w[i];
		x = v[0];
		t2 = ROR(x, 2) ^ ROR(x, 13) ^ ROR(x, 22);
		t2 += (x & v[1]) | (v[2] & (x | v[1]));
		for (j = 7; j > 0; j--)
			v[j] = v[j-1];
		v[4] += t1;
		v[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++)
		h[i] += v[i];
}
#endif

static word32 H0[8] = {
	0x6a09e667L, 0xbb67ae85L, 0x3c6ef372L, 0xa54ff53aL,
	0x510e527fL, 0x9b05688cL, 0x1f83d9abL, 0x5be0cd19L
};

sha256_init(c)
	struct sha256 *c;
{
	register int i;

	for (i = 0; i < 8; i++)
		c->sha_h[i] = H0[i];
	c->sha_len = 0;
}

sha256_update(c, p, n)
	register struct sha256 *c;
	register u8 *p;
	unsigned n;
{
	register unsigned have;

	have = (unsigned)c->sha_len & 63;
	c->sha_len += n;
	while (n) {
		if (have == 0 && n >= 64) {
			sha_block(c->sha_h, p);
			p += 64;
			n -= 64;
			continue;
		}
		c->sha_buf[have++] = *p++;
		n--;
		if (have == 64) {
			sha_block(c->sha_h, c->sha_buf);
			have = 0;
		}
	}
}

/*
 * The digest of what c has had.  c is left as it was, so that a running
 * transcript can be read and carried on.
 */
sha256_final(c, out)
	struct sha256 *c;
	u8 *out;
{
	struct sha256 t;
	u8 pad[72];
	register int i;
	unsigned n;
	word32 bytes;

	bcopy((char *)c, (char *)&t, sizeof(t));
	n = 64 - ((unsigned)t.sha_len & 63);
	if (n < 9)
		n += 64;
	bzero((char *)pad, sizeof(pad));
	pad[0] = 0x80;
	/* the length in bits, 64 of them, of which the low 35 can be set */
	bytes = t.sha_len;
	pad[n-5] = (u8)(bytes >> 29);
	pad[n-4] = (u8)(bytes >> 21);
	pad[n-3] = (u8)(bytes >> 13);
	pad[n-2] = (u8)(bytes >> 5);
	pad[n-1] = (u8)(bytes << 3);
	sha256_update(&t, pad, n);
	for (i = 0; i < 32; i++)
		out[i] = (u8)(t.sha_h[i >> 2] >> (24 - 8 * (i & 3)));
}

sha256(p, n, out)
	u8 *p, *out;
	unsigned n;
{
	struct sha256 c;

	sha256_init(&c);
	sha256_update(&c, p, n);
	sha256_final(&c, out);
}

/* The key is at most a block long: TLS's are 32 bytes. */
hmac_sha256(key, klen, data, dlen, out)
	u8 *key, *data, *out;
	unsigned klen, dlen;
{
	struct sha256 c;
	u8 pad[64], inner[32];
	register unsigned i;

	for (i = 0; i < 64; i++)
		pad[i] = (i < klen ? key[i] : 0) ^ 0x36;
	sha256_init(&c);
	sha256_update(&c, pad, 64);
	sha256_update(&c, data, dlen);
	sha256_final(&c, inner);
	for (i = 0; i < 64; i++)
		pad[i] ^= 0x36 ^ 0x5c;
	sha256_init(&c);
	sha256_update(&c, pad, 64);
	sha256_update(&c, inner, 32);
	sha256_final(&c, out);
}

/*
 * HKDF-Expand-Label(secret, label, context, olen).  olen is at most 32,
 * all TLS 1.3 asks of SHA-256 with ChaCha20, so one block of HKDF-Expand
 * is the whole of it.  The label is at most 12 characters, the context at
 * most 32 bytes.
 */
hkdf_label(secret, label, ctx, clen, out, olen)
	u8 *secret, *ctx, *out;
	char *label;
	unsigned clen, olen;
{
	u8 info[2 + 1 + 6 + 12 + 1 + 32 + 1], t[32];
	register u8 *p;
	register char *s;
	unsigned n;

	p = info;
	*p++ = 0;
	*p++ = olen;
	*p++ = 6 + strlen(label);
	for (s = "tls13 "; *s; )
		*p++ = *s++;
	for (s = label; *s; )
		*p++ = *s++;
	*p++ = clen;
	for (n = 0; n < clen; n++)
		*p++ = ctx[n];
	*p++ = 1;		/* HKDF-Expand's block counter */
	hmac_sha256(secret, 32, info, (unsigned)(p - info), t);
	bcopy((char *)t, (char *)out, olen);
}
