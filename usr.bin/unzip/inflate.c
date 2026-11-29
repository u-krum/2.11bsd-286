/*
 * inflate - undo deflate (RFC 1951).
 *
 * Output goes through window[], which holds the last 32K of it, and is
 * given to put_output() each time it fills and at the end.  Codes of up
 * to FASTBITS bits are looked up in a table; longer ones are walked a bit
 * at a time through the canonical code's counts.  Bits are held 16 at
 * most, in an int: the 286's compiler shifts a long a bit at a time.
 */

#include "unzip.h"

#define	MAXBITS		15
#define	MAXLIT		288
#define	MAXDIST		32
#define	FASTBITS	9
#define	FASTSIZE	(1 << FASTBITS)

struct huffman {
	u16	h_count[MAXBITS + 1];	/* codes of each length */
	u16	h_symbol[MAXLIT];	/* symbols in the order of codes */
	u16	h_fast[FASTSIZE];	/* length << 9 | symbol, or 0 */
};

u8	window[WSIZE];

static	struct huffman lit, dist;
static	u8 *inp;			/* compressed bytes not yet taken */
static	unsigned inleft;
static	u16 bitbuf;			/* the next bits, first lowest */
static	int bitcount;			/* how many */
static	int padding;			/* zero bits made up past the end */
static	unsigned wpos;			/* where in window[] we are */
static	word32 total;			/* output so far */
static	word32 limit;			/* output expected */

/* Have at least 9 bits in bitbuf, with zeros if the input has ended. */
static
fill()
{
	while (bitcount <= 8) {
		if (inleft == 0)
			inleft = more_input(&inp);
		if (inleft) {
			bitbuf |= (u16)*inp++ << bitcount;
			inleft--;
		} else if (padding < 64)
			padding += 8;
		bitcount += 8;
	}
}

static
drop(n)
	int n;
{
	bitbuf >>= n;
	bitcount -= n;
}

/* The next n bits, 0 to 16, the first the lowest. */
static unsigned
bits(n)
	int n;
{
	register unsigned v;
	unsigned low;

	if (n > 8) {
		low = bits(8);
		return (low | bits(n - 8) << 8);
	}
	fill();
	v = bitbuf & ((1 << n) - 1);
	drop(n);
	return (v);
}

/*
 * Make h from the code lengths of n symbols.  -1 if there are more codes
 * of some length than there is room for; else how many codes are left
 * unused, 0 for a complete code.
 */
static
build(h, length, n)
	register struct huffman *h;
	u8 *length;
	int n;
{
	u16 offset[MAXBITS + 1], next[MAXBITS + 1];
	register int i;
	int len, left;
	unsigned code, rev, k;

	for (len = 0; len <= MAXBITS; len++)
		h->h_count[len] = 0;
	for (i = 0; i < n; i++)
		h->h_count[length[i]]++;
	left = 1;
	for (len = 1; len <= MAXBITS; len++) {
		/*
		 * With more left over than there are symbols the code cannot
		 * be completed: hold it there, within an int.
		 */
		if (left > 0x2000)
			left = 0x2000;
		left <<= 1;
		left -= h->h_count[len];
		if (left < 0)
			return (-1);
	}
	offset[1] = 0;
	for (len = 1; len < MAXBITS; len++)
		offset[len + 1] = offset[len] + h->h_count[len];
	for (i = 0; i < n; i++)
		if (length[i])
			h->h_symbol[offset[length[i]]++] = i;

	/* the table of the short codes, which come with their bits reversed */
	for (i = 0; i < FASTSIZE; i++)
		h->h_fast[i] = 0;
	code = 0;
	for (len = 1; len <= FASTBITS; len++) {
		if (len > 1)
			code = (code + h->h_count[len - 1]) << 1;
		next[len] = code;
	}
	for (i = 0; i < n; i++) {
		len = length[i];
		if (len == 0 || len > FASTBITS)
			continue;
		code = next[len]++;
		rev = 0;
		for (k = 0; k < len; k++) {
			rev = rev << 1 | (code & 1);
			code >>= 1;
		}
		for (k = rev; k < FASTSIZE; k += 1 << len)
			h->h_fast[k] = len << 9 | i;
	}
	return (left);
}

/* The next symbol of h, or -1 if the bits are no code of it. */
static
decode(h)
	register struct huffman *h;
{
	register unsigned e;
	unsigned code, first, index, count;
	int len;

	fill();
	e = h->h_fast[bitbuf & (FASTSIZE - 1)];
	if (e) {
		drop(e >> 9);
		return (e & 511);
	}
	code = first = index = 0;
	for (len = 1; len <= MAXBITS; len++) {
		code |= bits(1);
		count = h->h_count[len];
		if (code - first < count)
			return (h->h_symbol[index + (code - first)]);
		index += count;
		first += count;
		first <<= 1;
		code <<= 1;
	}
	return (-1);
}

static
flush()
{
	if (wpos && put_output(wpos) < 0)
		return (-1);
	wpos = 0;
	return (0);
}

static
emit(c)
	int c;
{
	if (total >= limit)
		return (-1);
	total++;
	window[wpos++] = c;
	if (wpos == WSIZE)
		return (flush());
	return (0);
}

static
stored()
{
	unsigned n, check;

	drop(bitcount & 7);
	n = bits(16);
	check = bits(16);
	if (n != (u16)~check)
		return (-1);
	while (n--)
		if (emit(bits(8)) < 0 || padding > bitcount)
			return (-1);
	return (0);
}

/* A block's literals and matches, to its end code. */
static
codes()
{
	static u16 lbase[29] = {
		3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
		35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
	};
	static u8 lextra[29] = {
		0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
		3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
	};
	static u16 dbase[30] = {
		1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
		257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
		8193, 12289, 16385, 24577
	};
	static u8 dextra[30] = {
		0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
		7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
	};
	register int s;
	register unsigned len;
	unsigned d, from;

	for (;;) {
		s = decode(&lit);
		if (padding > bitcount)	/* the input ended within this */
			return (-1);
		if (s < 256) {
			if (s < 0 || emit(s) < 0)
				return (-1);
			continue;
		}
		if (s == 256)
			return (0);
		s -= 257;
		if (s >= 29)
			return (-1);
		len = lbase[s] + bits(lextra[s]);
		s = decode(&dist);
		if (s < 0 || s >= 30)
			return (-1);
		d = dbase[s] + bits(dextra[s]);
		if (d > total)
			return (-1);	/* from before the beginning */
		from = (wpos - d) & WMASK;
		while (len--) {
			if (emit(window[from]) < 0)
				return (-1);
			from = (from + 1) & WMASK;
		}
	}
}

static
fixed()
{
	u8 length[MAXLIT];
	register int i;

	for (i = 0; i < MAXLIT; i++)
		length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
	build(&lit, length, MAXLIT);
	for (i = 0; i < MAXDIST; i++)
		length[i] = 5;
	build(&dist, length, MAXDIST);
	return (codes());
}

/* A block that begins with its codes. */
static
dynamic()
{
	static u8 order[19] = {
		16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
	};
	u8 length[MAXLIT + MAXDIST];
	int nlit, ndist, ncode, i, s, prev, times, left;

	nlit = bits(5) + 257;
	ndist = bits(5) + 1;
	ncode = bits(4) + 4;
	if (nlit > 286 || ndist > 30)
		return (-1);
	for (i = 0; i < 19; i++)
		length[order[i]] = i < ncode ? bits(3) : 0;
	/* the code that the other two codes' lengths come in */
	if (build(&lit, length, 19) != 0)
		return (-1);
	for (i = 0; i < nlit + ndist; ) {
		s = decode(&lit);
		if (s < 0 || padding > bitcount)
			return (-1);
		if (s < 16) {
			length[i++] = s;
			continue;
		}
		prev = 0;
		if (s == 16) {
			if (i == 0)
				return (-1);
			prev = length[i - 1];
			times = 3 + bits(2);
		} else if (s == 17)
			times = 3 + bits(3);
		else
			times = 11 + bits(7);
		if (i + times > nlit + ndist)
			return (-1);
		while (times--)
			length[i++] = prev;
	}
	if (length[256] == 0)
		return (-1);
	/* a code with room to spare is only right with one symbol */
	left = build(&lit, length, nlit);
	if (left < 0 || (left && nlit != lit.h_count[0] + lit.h_count[1]))
		return (-1);
	left = build(&dist, length + nlit, ndist);
	if (left < 0 || (left && ndist != dist.h_count[0] + dist.h_count[1]))
		return (-1);
	return (codes());
}

/*
 * Inflate what more_input() gives, which should come to size bytes: 0
 * when it has, -1 if the data is bad or put_output() said to stop.
 */
inflate(size)
	word32 size;
{
	int last, type, r;

	inleft = 0;
	bitbuf = 0;
	bitcount = padding = 0;
	wpos = 0;
	total = 0;
	limit = size;
	do {
		last = bits(1);
		type = bits(2);
		if (type == 0)
			r = stored();
		else if (type == 1)
			r = fixed();
		else if (type == 2)
			r = dynamic();
		else
			r = -1;
		if (r < 0 || padding > bitcount)
			return (-1);
	} while (!last);
	if (flush() < 0 || total != limit)
		return (-1);
	return (0);
}
