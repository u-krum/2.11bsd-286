/*
 * conf.c - the device switches, as pdp/conf.c, for the devices the 286
 * port has. Block: 1 the IDE disk (hd.c). Character: 0 the console, 1
 * memory, 2 the controlling terminal, 3 the IDE disk's raw device (open
 * only, so far: there is no physio yet).
 */

#include "param.h"
#include "conf.h"
#include "buf.h"
#include "ioctl.h"
#include "tty.h"
#include "inode.h"
#include "stat.h"

extern	struct tty cons[];
int	nulldev(), nodev(), seltrue(), ttselect();
int	hdopen(), hdstrategy();
daddr_t	hdsize();
int	cnopen(), cnclose(), cnread(), cnwrite(), cnioctl();
int	mmrw();
int	syopen(), syread(), sywrite(), syioctl(), syselect();

struct bdevsw bdevsw[] = {
/* 0 */	nodev,		nodev,		nodev,		nulldev,
	nodev,		0,
/* 1 */	hdopen,		nulldev,	hdstrategy,	nulldev,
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
	hdopen,		nulldev,	nodev,		nodev,
	nodev,		nulldev,	0,		seltrue,
	hdstrategy,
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
		return (major(dev) == 1);
	if (type == IFCHR)
		return (major(dev) == 3);
	return (0);
}

/* The block device of a raw one, and back. */
chrtoblk(dev)
	register dev_t dev;
{
	if (major(dev) != 3)
		return (NODEV);
	return (makedev(1, minor(dev)));
}

blktochr(dev)
	register dev_t dev;
{
	if (major(dev) != 1)
		return (NODEV);
	return (makedev(3, minor(dev)));
}
