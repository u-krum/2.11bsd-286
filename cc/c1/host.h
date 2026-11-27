/*
 * Host (cross) build of c1.
 *
 * Included by c1.h only when CCHOST is defined; the native build never
 * does.  As for c0 (see ../c0/host.h), everything here exists so that c1
 * built on a 64-bit host writes exactly the assembly that c1 built for
 * the target writes, from the same intermediate files.
 *
 * <stdlib.h> is left out on purpose: c13.c defines a table string named
 * div, which its div() would collide with.
 */

#include <stdint.h>
#include <string.h>
#include <stdarg.h>

typedef int16_t		tint;	/* target int */
typedef uint16_t	tuint;	/* target unsigned */
typedef int32_t		tlong;	/* target long */
typedef uint32_t	tulong;	/* target unsigned long */

/* keep every getblk allocation aligned for host pointers and doubles */
#define	ALLOCROUND(n)	(((n) + 7) & ~7)

#define	sbrk	hsbrk
char	*hsbrk(int);
void	*malloc(size_t);
void	exit(int);
double	atof(const char *);

int	error(char *, ...);

/*
 * The PDP-11's floating formats: c1 prints float and double constants as
 * the 16-bit words the target stores, high word first.  The native c1
 * reinterpreted its own doubles; the host converts its IEEE ones.
 */
void	fp11d(double, tuint *);		/* 4 words, D format */
void	fp11f(double, tuint *);		/* 2 words, F format */
