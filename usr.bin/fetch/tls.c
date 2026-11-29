/*
 * The TLS 1.3 client of tls.h.
 *
 * A record is read whole into rec[] and decrypted there: its tag has to
 * be checked before any of it is used.  The server's certificates can be
 * many kilobytes and several records; handshake messages are taken from
 * the records as a stream and hashed as they pass, so none has to be held
 * but the two that are looked at.
 */

#include "crypto.h"
#include "tls.h"

/* record types */
#define	R_CCS		20
#define	R_ALERT		21
#define	R_HANDSHAKE	22
#define	R_DATA		23

/* handshake messages */
#define	H_CLIENTHELLO	1
#define	H_SERVERHELLO	2
#define	H_TICKET	4
#define	H_EXTENSIONS	8
#define	H_CERTIFICATE	11
#define	H_CERTREQUEST	13
#define	H_CERTVERIFY	15
#define	H_FINISHED	20
#define	H_KEYUPDATE	24

#define	MAXPLAIN	16384		/* a record's contents */
#define	MAXCIPHER	(MAXPLAIN + 256)	/* and as they travel */
#define	MAXSEND		1024		/* what we put in one */

/* One direction's keys. */
struct side {
	u8	secret[32];
	u8	key[32];
	u8	iv[12];
	word32	seq;
	int	on;			/* records are encrypted */
};

char	*tls_error;

static	int sock;
static	struct side in, out;
static	struct sha256 transcript;
static	u8 private[32], public[32];

static	u8 rec[MAXCIPHER];
static	u8 *hsp;		/* handshake bytes not yet taken, in rec */
static	unsigned hsleft;
static	u8 sendbuf[5 + MAXSEND + 1 + 16];
static	int closed;		/* the server has said it will send no more */

/* The handshake message that after() is part of the way through. */
static	u8 post_head[4];
static	unsigned post_have;
static	word32 post_left;

static
fail(why)
	char *why;
{
	tls_error = why;
	return (-1);
}

static
put16(p, v)
	register u8 *p;
	unsigned v;
{
	p[0] = v >> 8;
	p[1] = v;
}

static unsigned
get16(p)
	register u8 *p;
{
	return ((unsigned)p[0] << 8 | p[1]);
}

/* ------------------------------------------------------------- keys */

static
traffic_keys(s)
	struct side *s;
{
	hkdf_label(s->secret, "key", (u8 *)"", 0, s->key, 32);
	hkdf_label(s->secret, "iv", (u8 *)"", 0, s->iv, 12);
	s->seq = 0;
	s->on = 1;
}

/* KeyUpdate: the next secret of one direction. */
static
next_keys(s)
	struct side *s;
{
	u8 t[32];

	hkdf_label(s->secret, "traffic upd", (u8 *)"", 0, t, 32);
	bcopy((char *)t, (char *)s->secret, 32);
	traffic_keys(s);
}

/* A record's nonce: the iv with the record's number into its end. */
static
nonce(s, n)
	struct side *s;
	u8 *n;
{
	word32 seq;
	register int i;

	bcopy((char *)s->iv, (char *)n, 12);
	seq = s->seq++;
	for (i = 11; i > 7; i--) {
		n[i] ^= (u8)seq;
		seq >>= 8;
	}
}

/*
 * From a secret of the schedule (RFC 8446 section 7.1) to the next:
 * HKDF-Extract of ikm under the secret's "derived" value.
 */
static
next_secret(secret, ikm)
	u8 *secret, *ikm;
{
	u8 empty[32], derived[32];

	sha256((u8 *)"", 0, empty);
	hkdf_label(secret, "derived", empty, 32, derived, 32);
	hmac_sha256(derived, 32, ikm, 32, secret);
}

/* The Finished message's contents under a side's handshake secret. */
static
finished(s, hash, verify)
	struct side *s;
	u8 *hash, *verify;
{
	u8 key[32];

	hkdf_label(s->secret, "finished", (u8 *)"", 0, key, 32);
	hmac_sha256(key, 32, hash, 32, verify);
}

/* ------------------------------------------------------------- records */

/* Send n bytes, at most MAXSEND, as a record of type. */
static
send_record(type, p, n)
	int type;
	u8 *p;
	unsigned n;
{
	u8 iv[12];
	register u8 *b;
	unsigned len;

	b = sendbuf;
	bcopy((char *)p, (char *)b + 5, n);
	b[1] = 3;
	b[2] = 3;
	if (out.on) {
		b[0] = R_DATA;
		b[5 + n] = type;
		len = n + 1 + 16;
		put16(b + 3, len);
		nonce(&out, iv);
		aead_seal(out.key, iv, b, 5, b + 5, n + 1, b + 5 + n + 1);
	} else {
		b[0] = type;
		if (type == R_HANDSHAKE)
			b[2] = 1;	/* the first ClientHello's */
		len = n;
		put16(b + 3, len);
	}
	if (io_write(sock, b, 5 + len) < 0)
		return (fail(io_error));
	return (0);
}

static char *
alert_name(a)
	int a;
{
	static char other[] = "the server sent TLS alert 000";

	switch (a) {
	case 10:
		return ("the server sent alert: unexpected message");
	case 20:
		return ("the server sent alert: bad record MAC");
	case 40:
		return ("the server sent alert: handshake failure (it may not offer TLS 1.3 with ChaCha20 and X25519)");
	case 47:
		return ("the server sent alert: illegal parameter");
	case 50:
		return ("the server sent alert: decode error");
	case 70:
		return ("the server sent alert: protocol version (it may not speak TLS 1.3)");
	case 80:
		return ("the server sent alert: internal error");
	case 109:
		return ("the server sent alert: missing extension");
	case 112:
		return ("the server sent alert: unrecognized name");
	case 116:
		return ("the server sent alert: it requires a client certificate");
	}
	other[sizeof(other) - 4] = '0' + a / 100;
	other[sizeof(other) - 3] = '0' + a / 10 % 10;
	other[sizeof(other) - 2] = '0' + a % 10;
	return (other);
}

/*
 * The next record, decrypted, in rec: its type, with *lenp its length.
 * The dummy change_cipher_spec records of compatibility are passed over,
 * and alerts are dealt with here: 0 for the server's close_notify, -1 for
 * the others and for errors.
 */
static
read_record(lenp)
	unsigned *lenp;
{
	u8 head[5], iv[12];
	register unsigned n;
	int type, r;

	for (;;) {
		r = io_read(sock, head, 5);
		if (r == -2)
			return (fail("the connection closed without TLS's close_notify"));
		if (r < 0)
			return (fail(io_error));
		type = head[0];
		n = get16(head + 3);
		if (type < R_CCS || type > R_DATA || head[1] != 3 ||
		    n > MAXCIPHER)
			return (fail("what the server sent is not TLS"));
		r = io_read(sock, rec, n);
		if (r < 0)
			return (fail(r == -2 ?
			    "the connection closed within a record" : io_error));
		if (type == R_CCS)
			continue;
		if (in.on && type == R_DATA) {
			if (n < 17)
				return (fail("a record is too short"));
			n -= 16;
			nonce(&in, iv);
			if (aead_open(in.key, iv, head, 5, rec, n, rec + n))
				return (fail("a record failed its authentication"));
			while (n && rec[n - 1] == 0)	/* padding */
				n--;
			if (n == 0)
				return (fail("a record has no type"));
			type = rec[--n];
		} else if (in.on && type != R_ALERT)
			return (fail("a record that should be encrypted is not"));
		if (n > MAXPLAIN)
			return (fail("a record is too long"));
		if (type == R_ALERT) {
			if (n != 2)
				return (fail("a bad alert"));
			if (rec[1] == 0) {
				closed = 1;
				return (0);
			}
			if (rec[1] == 90)	/* user_canceled */
				continue;
			return (fail(alert_name(rec[1])));
		}
		*lenp = n;
		return (type);
	}
}

/* ------------------------------------------------------------- handshake */

/*
 * The next n bytes of the handshake, into p unless it is null, and into
 * the transcript.
 */
static
hs_get(p, n)
	u8 *p;
	word32 n;
{
	unsigned m, len;
	int type;

	while (n) {
		if (hsleft == 0) {
			type = read_record(&len);
			if (type < 0)
				return (-1);
			if (type != R_HANDSHAKE || len == 0)
				return (fail(type == 0 ?
				    "the server closed during the handshake" :
				    "an unexpected record in the handshake"));
			hsp = rec;
			hsleft = len;
		}
		m = n < hsleft ? (unsigned)n : hsleft;
		sha256_update(&transcript, hsp, m);
		if (p) {
			bcopy((char *)hsp, (char *)p, m);
			p += m;
		}
		hsp += m;
		hsleft -= m;
		n -= m;
	}
	return (0);
}

/* A message's type and length. */
static
hs_header(lenp)
	word32 *lenp;
{
	u8 h[4];

	if (hs_get(h, (word32)4) < 0)
		return (-1);
	*lenp = (word32)h[1] << 16 | (word32)h[2] << 8 | h[3];
	return (h[0]);
}

static
client_hello(name, session)
	char *name;
	u8 *session;
{
	/* groups, signature algorithms, versions, and the key share's head */
	static u8 fixed[] = {
		0, 10, 0, 4, 0, 2, 0, 29,
		0, 13, 0, 24, 0, 22,
		4, 3, 5, 3, 6, 3, 8, 4, 8, 5, 8, 6, 8, 7, 8, 8,
		4, 1, 5, 1, 6, 1,
		0, 43, 0, 3, 2, 3, 4,
		0, 16, 0, 11, 0, 9, 8, 'h', 't', 't', 'p', '/', '1', '.', '1',
		0, 51, 0, 38, 0, 36, 0, 29, 0, 32
	};
	u8 m[512];
	register u8 *p;
	u8 *extlen;
	unsigned n, len;

	p = m + 4;
	*p++ = 3;
	*p++ = 3;
	random_bytes(p, 32);
	p += 32;
	*p++ = 32;
	bcopy((char *)session, (char *)p, 32);
	p += 32;
	put16(p, 2);
	put16(p + 2, 0x1303);		/* TLS_CHACHA20_POLY1305_SHA256 */
	p += 4;
	*p++ = 1;			/* no compression */
	*p++ = 0;
	extlen = p;
	p += 2;
	/* the server's name, unless it is a dotted address */
	n = strlen(name);
	if (n > 255)
		return (fail("the host name is too long"));
	if (name[strspn(name, "0123456789.")] != '\0') {
		put16(p, 0);
		put16(p + 2, n + 5);
		put16(p + 4, n + 3);
		p[6] = 0;
		put16(p + 7, n);
		bcopy(name, (char *)p + 9, n);
		p += 9 + n;
	}
	bcopy((char *)fixed, (char *)p, sizeof(fixed));
	p += sizeof(fixed);
	bcopy((char *)public, (char *)p, 32);
	p += 32;
	put16(extlen, (unsigned)(p - extlen - 2));
	len = p - m;
	m[0] = H_CLIENTHELLO;
	m[1] = 0;
	put16(m + 2, len - 4);
	sha256_update(&transcript, m, len);
	return (send_record(R_HANDSHAKE, m, len));
}

/* The ServerHello: check what it chose, and give its key share in share. */
static
server_hello(session, share)
	u8 *session, *share;
{
	/* the random that makes it a HelloRetryRequest begins so */
	static u8 retry[] = { 0xcf, 0x21, 0xad, 0x74, 0xe5, 0x9a, 0x61, 0x11 };
	static u8 m[1024];
	register u8 *p;
	u8 *end;
	word32 len;
	unsigned type, n;
	int have_version, have_share;

	type = hs_header(&len);
	if (type == -1)
		return (-1);
	if (type != H_SERVERHELLO || len < 40 || len > sizeof(m))
		return (fail("the server did not send a ServerHello"));
	if (hs_get(m, len) < 0)
		return (-1);
	end = m + (unsigned)len;
	if (bcmp((char *)m + 2, (char *)retry, sizeof(retry)) == 0)
		return (fail("the server asked for another ClientHello: it will not use X25519 as offered"));
	p = m + 34;
	/* the session, the suite, compression and the extensions' length */
	if (*p != 32 || len < 34 + 33 + 5 ||
	    bcmp((char *)p + 1, (char *)session, 32))
		return (fail("the server does not speak TLS 1.3"));
	p += 33;
	if (get16(p) != 0x1303 || p[2] != 0)
		return (fail("the server chose what was not offered"));
	p += 5;
	have_version = have_share = 0;
	while (p + 4 <= end) {
		type = get16(p);
		n = get16(p + 2);
		p += 4;
		if (n > (unsigned)(end - p))
			return (fail("a bad ServerHello"));
		if (type == 43 && n == 2 && get16(p) == 0x0304)
			have_version = 1;
		if (type == 51 && n == 36 && get16(p) == 29 &&
		    get16(p + 2) == 32) {
			bcopy((char *)p + 4, (char *)share, 32);
			have_share = 1;
		}
		p += n;
	}
	if (!have_version)
		return (fail("the server does not speak TLS 1.3"));
	if (!have_share)
		return (fail("the server sent no X25519 key"));
	if (hsleft)
		return (fail("data follows the ServerHello in its record"));
	return (0);
}

/* Make the key pair for the handshake to come. */
tls_start()
{
	random_bytes(private, 32);
	x25519_base(public, private);
	return (0);
}

tls_handshake(fd, name)
	int fd;
	char *name;
{
	static u8 ccs[1] = { 1 };
	u8 session[32], share[32], shared[32], secret[32];
	u8 hash[32], before[32], want[32], got[32];
	u8 reply[4 + 1 + 255 + 3];	/* an empty Certificate */
	u8 fin[4 + 32];
	word32 len;
	unsigned n;
	int type, seen, context;
	register int i, any;

	sock = fd;
	in.on = out.on = 0;
	hsleft = 0;
	closed = 0;
	post_have = 0;		/* nothing left of a last connection's */
	sha256_init(&transcript);
	random_bytes(session, 32);
	if (client_hello(name, session) < 0 ||
	    server_hello(session, share) < 0)
		return (-1);

	/* the handshake's keys */
	x25519(shared, private, share);
	for (any = i = 0; i < 32; i++)
		any |= shared[i];
	if (!any)
		return (fail("the server's key is unusable"));
	bzero((char *)secret, 32);
	bzero((char *)hash, 32);
	hmac_sha256(secret, 32, hash, 32, secret);	/* the early secret */
	next_secret(secret, shared);		/* the handshake secret */
	sha256_final(&transcript, hash);
	hkdf_label(secret, "s hs traffic", hash, 32, in.secret, 32);
	hkdf_label(secret, "c hs traffic", hash, 32, out.secret, 32);
	traffic_keys(&in);

	/* the server's flight, up to its Finished */
	seen = 0;
	context = -1;		/* no certificate has been asked for */
	for (;;) {
		sha256_final(&transcript, before);
		type = hs_header(&len);
		if (type == -1)
			return (-1);
		if (!seen && type != H_EXTENSIONS)
			return (fail("an unexpected handshake message"));
		if (type == H_FINISHED)
			break;
		switch (type) {
		case H_EXTENSIONS:
			if (seen)
				return (fail("an unexpected handshake message"));
			seen = 1;
			break;
		case H_CERTREQUEST:
			/* its context comes back in our answer */
			if (len < 1 || hs_get(reply + 4, (word32)1) < 0)
				return (fail("a bad CertificateRequest"));
			context = reply[4];
			if (context > len - 1 ||
			    hs_get(reply + 5, (word32)context) < 0)
				return (fail("a bad CertificateRequest"));
			len -= 1 + context;
			break;
		case H_CERTIFICATE:	/* not looked at: see above */
		case H_CERTVERIFY:
			break;
		default:
			return (fail("an unexpected handshake message"));
		}
		if (hs_get((u8 *)0, len) < 0)
			return (-1);
	}
	if (len != 32 || hs_get(got, len) < 0)
		return (fail("a bad Finished message"));
	finished(&in, before, want);
	if (bcmp((char *)want, (char *)got, 32))
		return (fail("the server's Finished message is wrong"));
	if (hsleft)
		return (fail("data follows the Finished in its record"));

	/* the application's secrets cover the transcript to here */
	bzero((char *)want, 32);
	next_secret(secret, want);	/* the master secret */
	sha256_final(&transcript, hash);

	/* our flight, under the handshake's keys */
	if (send_record(R_CCS, ccs, 1) < 0)
		return (-1);
	traffic_keys(&out);
	if (context >= 0) {
		n = 1 + context + 3;
		reply[0] = H_CERTIFICATE;
		reply[1] = 0;
		put16(reply + 2, n);
		reply[4] = context;
		bzero((char *)reply + 5 + context, 3);
		sha256_update(&transcript, reply, 4 + n);
		if (send_record(R_HANDSHAKE, reply, 4 + n) < 0)
			return (-1);
	}
	sha256_final(&transcript, before);
	fin[0] = H_FINISHED;
	fin[1] = fin[2] = 0;
	fin[3] = 32;
	finished(&out, before, fin + 4);
	if (send_record(R_HANDSHAKE, fin, sizeof(fin)) < 0)
		return (-1);

	hkdf_label(secret, "s ap traffic", hash, 32, in.secret, 32);
	hkdf_label(secret, "c ap traffic", hash, 32, out.secret, 32);
	traffic_keys(&in);
	traffic_keys(&out);
	bzero((char *)private, sizeof(private));
	bzero((char *)shared, sizeof(shared));
	bzero((char *)secret, sizeof(secret));
	return (0);
}

/* ------------------------------------------------------------- data */

/*
 * Handshake messages after the handshake: tickets, which are of no use
 * here, and KeyUpdate.  They may be split between records.
 */
static
after(p, n)
	register u8 *p;
	register unsigned n;
{
	static u8 first;
	static u8 update[5] = { H_KEYUPDATE, 0, 0, 1, 0 };

	while (n) {
		if (post_have < 4) {
			post_head[post_have++] = *p++;
			n--;
			if (post_have < 4)
				continue;
			post_left = (word32)post_head[1] << 16 |
			    (word32)post_head[2] << 8 | post_head[3];
			if (post_head[0] != H_TICKET &&
			    (post_head[0] != H_KEYUPDATE || post_left != 1))
				return (fail("an unexpected handshake message"));
		} else if (post_left) {
			unsigned m;

			m = post_left < n ? (unsigned)post_left : n;
			first = *p;
			p += m;
			n -= m;
			post_left -= m;
		}
		if (post_left == 0) {
			post_have = 0;
			if (post_head[0] != H_KEYUPDATE)
				continue;
			if (n || first > 1)
				return (fail("a bad KeyUpdate"));
			next_keys(&in);
			if (first) {	/* it wants ours changed too */
				if (send_record(R_HANDSHAKE, update, 5) < 0)
					return (-1);
				next_keys(&out);
			}
		}
	}
	return (0);
}

tls_read(pp)
	u8 **pp;
{
	unsigned n;
	int type;

	for (;;) {
		if (closed)
			return (0);
		type = read_record(&n);
		if (type <= 0)
			return (type);
		if (type == R_HANDSHAKE) {
			if (after(rec, n) < 0)
				return (-1);
			continue;
		}
		if (type != R_DATA)
			return (fail("an unexpected record"));
		if (n) {
			*pp = rec;
			return (n);
		}
	}
}

tls_write(p, n)
	u8 *p;
	unsigned n;
{
	unsigned m;

	while (n) {
		m = n < MAXSEND ? n : MAXSEND;
		if (send_record(R_DATA, p, m) < 0)
			return (-1);
		p += m;
		n -= m;
	}
	return (0);
}

/* Say that no more is coming. */
tls_close()
{
	static u8 bye[2] = { 1, 0 };

	if (!out.on)
		return (0);
	return (send_record(R_ALERT, bye, 2));
}
