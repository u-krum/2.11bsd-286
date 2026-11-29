/*
 * The driver of cryptotest.py: it runs each case of a table that the test
 * generates (cases.h) and prints each result in hex, a line a case.  K&R,
 * for the host and for a bare 286 under tools/run286, where out() writes a
 * byte and there is no library.
 *
 * A case is an operation's number, then its arguments, each a length of
 * two bytes, low first, and that many bytes.  Operation 0 ends the table.
 */

#include "crypto.h"
#include "cases.h"			/* u8 cases[] */

#ifdef i286
bcopy(a, b, n)
	register char *a, *b;
	register unsigned n;
{
	while (n--)
		*b++ = *a++;
}

bzero(p, n)
	register char *p;
	register unsigned n;
{
	while (n--)
		*p++ = 0;
}

strlen(s)
	register char *s;
{
	register int n;

	for (n = 0; *s++; n++)
		;
	return (n);
}
#else
#define	out(c)	putchar(c)
#endif

static u8 *next = cases;
static u8 *arg[4];
static unsigned len[4];
static u8 result[1100];

static
hex(p, n)
	register u8 *p;
	unsigned n;
{
	static char digit[] = "0123456789abcdef";

	while (n--) {
		out(digit[(*p >> 4) & 15]);
		out(digit[*p & 15]);
		p++;
	}
}

int	fe_add(), fe_sub(), fe_mul(), fe_pack();	/* x25519.c */

static
element(r, n)
	u16 *r;
	int n;
{
	register int i;

	for (i = 0; i < 16; i++)
		r[i] = arg[n][2*i] | (u16)arg[n][2*i+1] << 8;
}

static
elhex(a)
	u16 *a;
{
	u8 b[32];

	fe_pack(b, a);
	hex(b, 32);
}

static
get(n)
	int n;
{
	register int i;

	for (i = 0; i < n; i++) {
		len[i] = next[0] | (unsigned)next[1] << 8;
		arg[i] = next + 2;
		next += 2 + len[i];
	}
}

main()
{
	struct sha256 c;
	word32 counter;
	u16 x[16], y[16], z[16];
	unsigned n, k;
	int op;

	while ((op = *next++) != 0) {
		switch (op) {
		case 1:			/* SHA-256: message, step */
			get(2);
			k = arg[1][0];
			sha256_init(&c);
			for (n = 0; n < len[0]; n += k) {
				/* the transcript is read as it goes */
				sha256_final(&c, result);
				sha256_update(&c, arg[0] + n,
				    len[0] - n < k ? len[0] - n : k);
			}
			sha256_final(&c, result);
			hex(result, 32);
			break;
		case 2:			/* HMAC: key, message */
			get(2);
			hmac_sha256(arg[0], len[0], arg[1], len[1], result);
			hex(result, 32);
			break;
		case 3:		/* label: secret, label with NUL, context, olen */
			get(4);
			hkdf_label(arg[0], (char *)arg[1], arg[2], len[2],
			    result, (unsigned)arg[3][0]);
			hex(result, arg[3][0]);
			break;
		case 4:		/* ChaCha20: key, nonce, counter, data */
			get(4);
			counter = (word32)arg[2][0] | (word32)arg[2][1] << 8 |
			    (word32)arg[2][2] << 16 | (word32)arg[2][3] << 24;
			chacha_xor(arg[0], arg[1], counter, arg[3], len[3]);
			hex(arg[3], len[3]);
			break;
		case 5:			/* Poly1305: key, message */
			get(2);
			poly1305(arg[0], arg[1], len[1], result);
			hex(result, 16);
			break;
		case 6:			/* X25519: scalar, point */
			get(2);
			x25519(result, arg[0], arg[1]);
			hex(result, 32);
			break;
		case 7:		/* AEAD: key, nonce, additional data, plaintext */
			get(4);
			n = len[3];
			bcopy((char *)arg[3], (char *)result, n);
			aead_seal(arg[0], arg[1], arg[2], len[2], result, n,
			    result + n);
			hex(result, n + 16);
			/* a flipped bit is refused, and nothing decrypted */
			k = (n + 16) / 2;
			result[k] ^= 4;
			if (aead_open(arg[0], arg[1], arg[2], len[2], result,
			    n, result + n) != -1)
				hex((u8 *)"\1", 1);
			result[k] ^= 4;
			if (aead_open(arg[0], arg[1], arg[2], len[2], result,
			    n, result + n) != 0)
				hex((u8 *)"\2", 1);
			for (k = 0; k < n; k++)
				if (result[k] != arg[3][k]) {
					hex((u8 *)"\3", 1);
					break;
				}
			break;
		case 8:		/* the field's arithmetic: a, b */
			get(2);
			element(x, 0);
			element(y, 1);
			fe_add(z, x, y);
			elhex(z);
			fe_sub(z, x, y);
			elhex(z);
			fe_mul(z, x, y);
			elhex(z);
			/* the result may be either operand, or both */
			fe_add(x, x, y);
			fe_sub(y, x, y);
			fe_mul(x, x, y);
			elhex(x);
			fe_mul(y, y, y);
			elhex(y);
			break;
		}
		out('\n');
	}
	return (0);
}
