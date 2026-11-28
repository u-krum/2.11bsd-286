/*
 * conf.c - the device switches, as pdp/conf.c, for the devices the 286
 * port has. Block: 0 the floppies (fd.c), 1 the IDE disk (hd.c). Character:
 * 0 the console, 1 memory, 2 the controlling terminal, 3 and 4 the raw
 * devices of the IDE disk and the floppies, 5 the kernel's logs
 * (subr_log.c), 6 /dev/fd (kern_descrip.c), 7 and 8 the pseudo-terminals'
 * master and slave sides (tty_pty.c).
 */

#include "param.h"
#include "conf.h"
#include "buf.h"
#include "ioctl.h"
#include "tty.h"
#include "inode.h"
#include "stat.h"
#include "pty.h"

#if NPTY > 0
int	ptsopen(), ptsclose(), ptsread(), ptswrite(), ptsstop();
int	ptcopen(), ptcclose(), ptcread(), ptcwrite(), ptyioctl();
int	ptcselect();
extern	struct tty pt_tty[];
#else
#define	ptsopen		nodev
#define	ptsclose	nodev
#define	ptsread		nodev
#define	ptswrite	nodev
#define	ptsstop		nodev
#define	ptcopen		nodev
#define	ptcclose	nodev
#define	ptcread		nodev
#define	ptcwrite	nodev
#define	ptyioctl	nodev
#define	ptcselect	nodev
#define	pt_tty		((struct tty *)0)
#endif

extern	struct tty cons[];
int	nulldev(), nodev(), seltrue(), ttselect();
int	hdopen(), hdclose(), hdstrategy(), hdioctl(), rawrw();
int	Fdopen(), fdclose(), fdstrategy();
daddr_t	fdsize();
int	logopen(), logclose(), logread(), logioctl(), logselect();
int	fdopen();
daddr_t	hdsize();
int	cnopen(), cnclose(), cnread(), cnwrite(), cnioctl();
int	mmrw();
int	syopen(), syread(), sywrite(), syioctl(), syselect();

struct bdevsw bdevsw[] = {
/* 0 */	Fdopen,		fdclose,	fdstrategy,	nulldev,
	fdsize,		0,
/* 1 */	hdopen,		hdclose,	hdstrategy,	nulldev,
	hdsize,		0,
};
int	nblkdev = sizeof(bdevsw) / sizeof(bdevsw[0]);

struct cdevsw cdevsw[] = {
/* 0 console */
	cnopen,		cnclose,	cnread,		cnwrite,
	cnioctl,	nulldev,	cons,		ttselect,
	nodev,
/* 1 mem */
	nulldev,	nulldev,	mmrw,		mmrw,
	nodev,		nulldev,	0,		seltrue,
	nodev,
/* 2 tty */
	syopen,		nulldev,	syread,		sywrite,
	syioctl,	nulldev,	0,		syselect,
	nodev,
/* 3 hd, raw */
	hdopen,		hdclose,	rawrw,		rawrw,
	hdioctl,	nulldev,	0,		seltrue,
	hdstrategy,
/* 4 fd, raw */
	Fdopen,		fdclose,	rawrw,		rawrw,
	nodev,		nulldev,	0,		seltrue,
	fdstrategy,
/* 5 log */
	logopen,	logclose,	logread,	nodev,
	logioctl,	nulldev,	0,		logselect,
	nulldev,
/* 6 fd, the file descriptors */
	fdopen,		nodev,		nodev,		nodev,
	nodev,		nodev,		0,		nodev,
	nodev,
/* 7 ptc */
	ptcopen,	ptcclose,	ptcread,	ptcwrite,
	ptyioctl,	nulldev,	pt_tty,		ptcselect,
	nulldev,
/* 8 pts */
	ptsopen,	ptsclose,	ptsread,	ptswrite,
	ptyioctl,	ptsstop,	pt_tty,		ttselect,
	nulldev,
};
int	nchrdev = sizeof(cdevsw) / sizeof(cdevsw[0]);

/* /dev/mem and /dev/kmem, which only root may write. */
iskmemdev(dev)
	register dev_t dev;
{
	return (major(dev) == 1 && minor(dev) < 2);
}

/* A disk, which only root may open for writing as a device. */
isdisk(dev, type)
	dev_t dev;
	register int type;
{
	if (type == IFBLK)
		return (major(dev) == 0 || major(dev) == 1);
	if (type == IFCHR)
		return (major(dev) == 3 || major(dev) == 4);
	return (0);
}

/*
 * The block device of a raw one: 3 and 1, 4 and 0.  The other way,
 * blktochr() answers with the raw device's major number alone, as
 * upstream's does: its callers index cdevsw with it.
 */
chrtoblk(dev)
	register dev_t dev;
{
	switch (major(dev)) {
	case 3:
		return (makedev(1, minor(dev)));
	case 4:
		return (makedev(0, minor(dev)));
	}
	return (NODEV);
}

blktochr(dev)
	register dev_t dev;
{
	switch (major(dev)) {
	case 0:
		return (4);
	case 1:
		return (3);
	}
	return (NODEV);
}
