/*
 * Host (cross) build of c0: the pieces of the PDP-11 runtime that c0
 * relies on and a modern host does not provide in the same form.
 */

#include "c0.h"

/*
 * c0 allocates declarations upward from the break and expression trees
 * above them, and grows the break 1K at a time as it goes (see Tblock
 * and Dblock in c01.c).  A fixed arena gives it the contiguous break it
 * expects.  The target's whole data space is 64K; 64M is many times
 * what any input could use at host structure sizes.
 */
#define	ARENA	(64L*1024*1024)

static	char	*arena;
static	char	*brk;

char *
hsbrk(int incr)
{
	char *old;

	if (arena == NULL) {
		if ((arena = malloc(ARENA)) == NULL)
			return((char *)-1);
		brk = arena;
	}
	if (incr < 0 || brk + incr > arena + ARENA)
		return((char *)-1);
	old = brk;
	brk += incr;
	return(old);
}
