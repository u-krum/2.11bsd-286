/*
 * malloc.c - a small LP64 arena allocator over sbrk, for init and
 * the simple utilities. lib/libc/gen/malloc.c's word arithmetic
 * (unsigned casts of pointers) truncates at UTEXT and returns NULL
 * on amd64; sh uses its own blok.c allocator and does not link
 * this. First-fit with splitting; freed blocks are reused, never
 * returned to the kernel.
 */

extern char *sbrk(long);

struct blk {
	unsigned long size;	/* usable size, or 0 if free-list link is next */
	struct blk *next;	/* free list (when size==0) */
};

static struct blk *freelist;
static char *arena_end;

static struct blk *
morecore(unsigned long n)
{
	char *base = (char *)sbrk((long)n);
	struct blk *b;

	if ((long)base == -1)
		return ((struct blk *)0);
	b = (struct blk *)(((unsigned long)base + 15) & ~(unsigned long)15);
	arena_end = base + n;
	return (b);
}

void *
malloc(unsigned long nbytes)
{
	struct blk **pp, *b;
	unsigned long need = (nbytes + 15 & ~(unsigned long)15) +
	    sizeof(struct blk);

	for (pp = &freelist; (b = *pp) != 0; pp = &b->next) {
		if (b->size >= need) {
			if (b->size >= need + sizeof(struct blk) + 16) {
				struct blk *r = (struct blk *)((char *)b + need);
				r->size = b->size - need;
				r->next = b->next;
				*pp = r;
				b->size = need;
			} else
				*pp = b->next;
			return ((char *)(b + 1));
		}
	}
	b = morecore(need + 4096);
	if (b == 0)
		return ((void *)0);
	b->size = need + 4096;
	/* split off the excess as a free block */
	{
		struct blk *r = (struct blk *)((char *)b + need);
		r->size = b->size - need;
		b->size = need;
		r->next = freelist;
		freelist = r;
	}
	return ((char *)(b + 1));
}

void
free(void *ap)
{
	struct blk *b;

	if (ap == 0)
		return;
	b = (struct blk *)ap - 1;

	b->next = freelist;
	freelist = b;
}

void *
realloc(void *ap, unsigned long nbytes)
{
	void *np = malloc(nbytes);
	if (np && ap) {
		char *d = np, *s = ap;
		unsigned long n = ((struct blk *)ap - 1)->size -
		    sizeof(struct blk);
		if (n > nbytes)
			n = nbytes;
		while (n--)
			*d++ = *s++;
		free(ap);
	}
	return (np);
}

void *
calloc(unsigned long n1, unsigned long n2)
{
	unsigned long n = n1 * n2;
	char *p = (char *)malloc(n);
	unsigned long i;
	if (p)
		for (i = 0; i < n; i++)
			p[i] = 0;
	return ((void *)p);
}
