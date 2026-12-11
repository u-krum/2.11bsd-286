/*
 * conf.c - the device switches, as ia16/conf.c: block major 1 and raw
 * major 3 are the AHCI disk (ahci.c); the raw read/write entries stay
 * nodev until Phase 4's physio. Character majors keep ia16's numbers
 * so blktochr() agrees.
 */

#include "param.h"
#include "conf.h"
#include "buf.h"
#include "ioctl.h"
#include "tty.h"
#include "inode.h"
#include "stat.h"
#include "errno.h"

int	nulldev(), nodev(), seltrue();
int	hdopen(), hdclose(), hdstrategy(), hdioctl();
daddr_t	hdsize();
int	cnopen(), cnclose(), cnread(), cnwrite(), cnioctl(), cnstart();
int	mmrw();
int	rawrw();
int	syopen(), syread(), sywrite(), syioctl(), syselect();
int	logopen(), logclose(), logread(), logioctl(), logselect();
int	ttselect();
extern	struct tty cons[];

struct bdevsw bdevsw[] = {
/* 0 (no floppy on amd64) */
	nodev,	nodev,	nodev,	nulldev,
	nodev,	0,
/* 1 hd: AHCI SATA disk (ahci.c) */
	hdopen,	hdclose,	hdstrategy,	nulldev,
	hdsize,		0,
};
int	nblkdev = sizeof(bdevsw) / sizeof(bdevsw[0]);

struct cdevsw cdevsw[] = {
/* 0 console (cons.c: serial for now) */
	cnopen,	cnclose,	cnread,	cnwrite,
	cnioctl,	nulldev,	cons,		ttselect,
	nodev,
/* 1 mem (mem.c: /dev/mem, /dev/kmem, /dev/null) */
	nulldev,	nulldev,	mmrw,		mmrw,
	nodev,	nulldev,	0,		seltrue,
	nodev,
/* 2 tty (tty_tty.c indirect driver: /dev/tty -> controlling tty) */
	syopen,	nulldev,	syread,		sywrite,
	syioctl,	nulldev,	0,		syselect,
	nodev,
/* 3 hd, raw: physio.c bounce rawrw; the label ioctl is real now
	 * (mountfs asks it via blktochr) */
	hdopen,	hdclose,	rawrw,		rawrw,
	hdioctl,	nulldev,	0,		seltrue,
	hdstrategy,
/* 4 (was fd, raw; no floppy) */
	nodev,	nulldev,	nodev,	nodev,
	nodev,	nulldev,	0,		seltrue,
	nodev,
/* 5 log (subr_log.c: /dev/klog kernel message ring) */
	logopen,	logclose,	logread,	nodev,
	logioctl,	nulldev,	0,		logselect,
	nodev,
/* 6 fd / descriptors */
	nodev,	nodev,	nodev,	nodev,
	nodev,	nulldev,	0,		nodev,
	nodev,
/* 7 ptc, 8 pts (Phase 4 tty layer) */
	nodev,	nodev,	nodev,	nodev,
	nodev,	nulldev,	0,		nodev,
	nodev,
	nodev,	nodev,	nodev,	nodev,
	nodev,	nulldev,	0,		nodev,
	nodev,
};
int	nchrdev = sizeof(cdevsw) / sizeof(cdevsw[0]);

/* /dev/mem and /dev/kmem, which only root may write (ia16/conf.c). */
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
		return (major(dev) == 1);
	if (type == IFCHR)
		return (major(dev) == 3);
	return (0);
}

/*
 * The block device of a raw one: 3 and 1. blktochr() answers with the
 * raw device's major number alone, as upstream's does: its callers
 * index cdevsw with it (ia16/conf.c).
 */
chrtoblk(dev)
	register dev_t dev;
{
	switch (major(dev)) {
	case 3:
		return (makedev(1, minor(dev)));
	}
	return (NODEV);
}

blktochr(dev)
	register dev_t dev;
{
	switch (major(dev)) {
	case 1:
		return (3);
	}
	return (NODEV);
}
