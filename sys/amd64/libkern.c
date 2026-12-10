/*
 * amd64 libkern: ia16/libkern.c verbatim (its loops are width-generic;
 * pointers are 64-bit here, lengths u_int). GCC may also emit calls to
 * memcpy/memset for structure copies; bcopy/bzero spellings are what
 * 2.11BSD calls, so wrappers are kept in step in the same file.
 */
#include "param.h"
#include "errno.h"

bcopy(src, dst, length)
char *src, *dst;
u_int length;
{
	if (length == 0 || src == dst)
		return 0;
	if (dst < src) {
		while (length--)
			*dst++ = *src++;
	} else {
		src += length;
		dst += length;
		while (length--)
			*--dst = *--src;
	}
	return 0;
}

bzero(p, length)
char *p;
u_int length;
{
	while (length--)
		*p++ = 0;
}

bcmp(a, b, length)
char *a, *b;
u_int length;
{
	while (length--)
		if (*a++ != *b++)
			return length + 1;
	return 0;
}

ffs(mask)
long mask;
{
	int n;

	if (mask == 0)
		return 0;
	for (n = 1; (mask & 1) == 0; n++)
		mask >>= 1;
	return n;
}

strlen(s)
char *s;
{
	char *p;

	for (p = s; *p; p++)
		;
	return p - s;
}

struct vaxque {
	struct vaxque *vq_next;
	struct vaxque *vq_prev;
};

insque(e, prev)
struct vaxque *e, *prev;
{
	e->vq_prev = prev;
	e->vq_next = prev->vq_next;
	prev->vq_next->vq_prev = e;
	prev->vq_next = e;
}

remque(e)
struct vaxque *e;
{
	e->vq_prev->vq_next = e->vq_next;
	e->vq_next->vq_prev = e->vq_prev;
}

copystr(from, to, maxlength, lencopied)
char *from, *to;
u_int maxlength, *lencopied;
{
	char *start;
	int error;

	start = to;
	error = ENOENT;
	while (maxlength) {
		if ((*to++ = *from++) == 0) {
			error = 0;
			break;
		}
		maxlength--;
	}
	if (lencopied)
		*lencopied = to - start;
	return error;
}

/* GCC-generated calls (struct assignment) in freestanding code. */
void *memcpy(void *dst, const void *src, unsigned long n)
{
	char *d = dst; const char *s = src;
	while (n--) *d++ = *s++;
	return (dst);
}
void *memset(void *dst, int c, unsigned long n)
{
	char *d = dst;
	while (n--) *d++ = (char)c;
	return (dst);
}

/* scanc(size, cp, table, mask): ia16/machdep.c's, for tty.c's output
 * processing; generic C, ported verbatim. */
scanc(size, cp, table, mask)
	register u_int size;
	register u_char *cp;
	u_char *table;
	int mask;
{
	while (size) {
		if (table[*cp++] & mask)
			break;
		size--;
	}
	return (size);
}
