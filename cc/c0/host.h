/*
 * Host (cross) build of c0.
 *
 * Included by c0.h only when CCHOST is defined, which the host Makefile
 * does and the native build never does.  Everything here exists so that
 * c0 built on a 64-bit host behaves exactly as c0 built for a 16-bit
 * target: the same intermediate file, byte for byte, from the same input.
 *
 * Three host facts would otherwise leak into c0's behaviour:
 *
 *  - int is 32 bits and long is 64.  A value that is an int or long on the
 *    target is declared tint / tlong instead, so it wraps where the
 *    target's would.
 *  - pointers are 64 bits.  c0's varargs routines (outcode, error, werror)
 *    walk the argument list by taking the address of the first argument;
 *    on the host they use stdarg instead.
 *  - c0 allocates from a contiguous break (sbrk).  The host gets a fixed
 *    arena, and allocations are rounded so host structures stay aligned.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef int16_t		tint;	/* target int */
typedef uint16_t	tuint;	/* target unsigned */
typedef int32_t		tlong;	/* target long */

/*
 * Host structures are 3-4 times the target's; see DCLSLOP in c0.h.  This
 * makes "Too much declaring in an expression" fire near, not exactly at,
 * the point the target's does: a limit of the 64K machine, not emulated.
 */
#define	HOSTSCALE	4

/* keep every Tblock/Dblock allocation aligned for host pointers */
#define	ALLOCROUND(n)	(((n) + 7) & ~7)

#define	sbrk	hsbrk
char	*hsbrk(int);

int	outcode(char *, ...);
int	error(char *, ...);
int	werror(char *, ...);
