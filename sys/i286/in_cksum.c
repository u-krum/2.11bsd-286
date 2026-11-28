/*
 * in_cksum.c - the checksum of Internet Protocol family headers and data
 * over an mbuf chain: pdp/in_cksum.c for the 286, whose inner loop,
 * in_ckbuf(), is in netasm.asm.
 */

#include "param.h"
#ifdef INET
#include "mbuf.h"

u_int	in_ckbuf();

in_cksum(m, len)
	register struct mbuf *m;
	int len;
{
	register u_char *w;
	register int mlen;
	u_int sum = 0, word;
	int plen = 0;

	for (;;) {
		/* each trip around adds in one mbuf's words */
		w = mtod(m, u_char *);
		mlen = m->m_len;
		if (mlen > len)
			mlen = len;
		len -= mlen;
		if ((plen & 1) && mlen > 0) {
			/*
			 * The data before was an odd length: this byte is
			 * the high one of the word that one was low in.
			 */
			word = *w++ << 8;
			sum += word;
			if (sum < word)		/* end-around carry */
				sum++;
			mlen--;
			plen = 0;
		}
		if (mlen > 0) {
			sum = in_ckbuf(sum, w, mlen);
			plen = mlen;
		}
		m = m->m_next;
		if (len == 0)
			break;
		/* the next block with some data */
		for (;;) {
			if (m == 0) {
				printf("cksum: out of data\n");
				return (~sum);
			}
			if (m->m_len)
				break;
			m = m->m_next;
		}
	}
	return (~sum);
}
#endif
