/*
 * unzip: what unzip.c and inflate.c share.  K&R C for the 286's
 * compiler, which also builds on a host, where the tests try it.
 */

typedef unsigned char u8;
typedef unsigned short u16;
#ifdef i286
typedef unsigned long word32;		/* <sys/types.h> has a u32 */
#else
typedef unsigned int word32;
#endif

/*
 * Deflate's furthest distance.  To the 286's compiler this is an int, and
 * negative: it will do for a size and for == with an unsigned, and not for
 * arithmetic or comparing with a long.
 */
#define	WSIZE	0x8000
#define	WMASK	0x7fff

extern	u8 window[WSIZE];

int	inflate();

/*
 * What inflate() calls: more compressed data, its length or 0 when there
 * is no more or it cannot be read, in a buffer of the callee's; and the
 * next n bytes of the output, from window[], returning -1 to stop.
 */
int	more_input(), put_output();
