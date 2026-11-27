/*
 * Constant folding at target width.  Each initializer is folded by c0
 * and written to the intermediate file as one SINIT word; the comment
 * after it is the 16-bit value a PDP-11 (or 286) compiler produces,
 * which fold.sh checks.  Most of these give a different answer if c0
 * folds at host width.
 */
int	a1 = 0177777;			/* 0177777  octal fits a word: -1 */
int	a2 = 0177777 >> 1;		/* 0177777  signed shift of -1 */
int	a3 = (unsigned)0177777 >> 1;	/* 0077777  unsigned shift */
int	a4 = 1 << 15;			/* 0100000 */
int	a5 = 1 << 16;			/* 0000000  shifted out */
int	a6 = 077777 + 1;		/* 0100000  wraps negative */
int	a7 = (0077777 + 1) / 2;		/* 0140000  -32768 / 2 */
int	a8 = (unsigned)0100000 / 2;	/* 0040000  unsigned divide */
int	a9 = (unsigned)0177777 % 10;	/* 0000005  65535 % 10 */
int	a10 = 0177777 % 10;		/* 0177777  -1 % 10 */
int	a11 = 0400 * 0400;		/* 0000000  65536 wraps */
int	a12 = ~0;			/* 0177777 */
int	a13 = -0100000;			/* 0100000  -(-32768) */
int	a14 = 'a';			/* 0000141 */
int	a15 = 'ab';			/* 0061141  low byte first */
int	a16 = '\377';			/* 0177777  char is signed */
int	a17 = 0177777 == -1;		/* 0000001 */
int	a18 = (unsigned)0177777 > 1;	/* 0000001  unsigned compare */
int	a19 = 0177777 > 1;		/* 0000000  signed compare */
int	a20 = 0x7fff + 0x7fff;		/* 0177776 */
int	a21 = 1 << 20;			/* 0000000  count past the word */
int	a22 = 0100000 >> 20;		/* 0177777  sign fills */
int	a23 = sizeof(long);		/* 0000004 */
int	a24 = sizeof(char *);		/* 0000002 */
int	a25 = sizeof(int[100][100]);	/* 0047040  20000 */
