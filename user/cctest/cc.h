/* cc.h - for cc.c */
#define	N		16
#define	MAX(a, b)	((a) > (b) ? (a) : (b))

struct point {
	int	x, y;
	long	weight;
	unsigned kind : 3, seen : 1;
};
