/*
 * The cryptography fetch's TLS needs, and no more: SHA-256 with HMAC and
 * TLS 1.3's HKDF labels (RFC 8446 section 7.1), ChaCha20-Poly1305
 * (RFC 8439) and X25519 (RFC 7748).
 *
 * K&R C for the 286's compiler.  It also builds on a host, which is
 * where the tests compare it with another implementation.  On the 286
 * the inner loops are in crypto286.s; with PORTABLE defined, or anywhere
 * else, they are the C beside their callers.
 */

typedef unsigned char u8;
#ifdef i286
typedef unsigned u16;
typedef unsigned long word32;
#ifndef PORTABLE
#define	ASM286
#endif
#else
typedef unsigned short u16;
typedef unsigned int word32;
#endif

struct sha256 {
	word32	sha_h[8];
	word32	sha_len;		/* bytes so far */
	u8	sha_buf[64];
};

int	sha256_init(), sha256_update(), sha256_final(), sha256();
int	hmac_sha256(), hkdf_label();

int	chacha_block(), chacha_xor();
int	poly1305(), aead_seal(), aead_open();

int	x25519(), x25519_base();
