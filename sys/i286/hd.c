/*
 * hd.c - the IDE disk, through ata.c's polled PIO: the block device, and
 * the raw one (conf.c's majors).  Written for the 286 in the shape of
 * 2.11BSD's disk drivers (pdpuba/ra.c): the partitions are the disk
 * label's, in sector 1 of partition a; an unlabelled disk is partition a,
 * the whole of it.  A minor is dkminor(unit, partition) (disk.h).
 *
 * The strategy routine is synchronous: it transfers the whole buffer and
 * calls biodone() before it returns.  A buffer's b_blkno is in 512-byte
 * sectors (fs.h's fsbtodb()), and so is a partition's size.  A B_PHYS
 * buffer (physio() and the swapper) is at the physical address b_phys,
 * which the kernel reaches a sector at a time.
 */

#include "param.h"
#include "systm.h"
#include "buf.h"
#include "conf.h"
#include "ioctl.h"
#include "disklabel.h"
#include "disk.h"
#include "errno.h"
#include "stat.h"
#include "syslog.h"
#include "file.h"
#include "machine.h"

long	ata_size();
int	hdstrategy();

static	struct dkdevice hd_dk;
static	struct disklabel hd_label;
static	char hd_sector[512];		/* for B_PHYS transfers */

/* The label of a disk that has none: partition a, the whole disk. */
static
hddfltlbl(lp)
	register struct disklabel *lp;
{
	register struct partition *pi = &lp->d_partitions[0];

	bzero((caddr_t)lp, sizeof (*lp));
	lp->d_type = DTYPE_ST506;
	lp->d_secsize = 512;
	lp->d_nsectors = 63;
	lp->d_ntracks = 16;
	lp->d_secpercyl = 16 * 63;
	lp->d_secperunit = ata_size();
	lp->d_npartitions = 1;
	pi->p_size = ata_size();
	pi->p_fstype = FS_V71K;
	pi->p_frag = 1;
	pi->p_fsize = 1024;
	/* where hdstrategy() looks, so that the label can be read */
	bzero((caddr_t)hd_dk.dk_parts, sizeof (hd_dk.dk_parts));
	bcopy((caddr_t)pi, (caddr_t)hd_dk.dk_parts, sizeof (*pi));
}

/* Read the disk's label, and take its partitions from it. */
static
hdgetinfo(dev)
	dev_t dev;
{
	struct disklabel label;
	register struct disklabel *lp = &label;
	char *msg;

	hddfltlbl(lp);
	msg = readdisklabel((dev & ~7) | 0, hdstrategy, lp);
	if (msg != 0) {
		log(LOG_NOTICE, "hd%da=entire disk: %s\n", dkunit(dev), msg);
		hddfltlbl(lp);
	}
	bcopy((caddr_t)lp, (caddr_t)&hd_label, sizeof (hd_label));
	bzero((caddr_t)hd_dk.dk_parts, sizeof (hd_dk.dk_parts));
	bcopy((caddr_t)lp->d_partitions, (caddr_t)hd_dk.dk_parts,
	    lp->d_npartitions * sizeof (struct partition));
}

hdopen(dev, flag, mode)
	dev_t dev;
	int flag, mode;
{
	register struct dkdevice *disk = &hd_dk;
	register int mask;

	if (dkunit(dev) != 0 || !ata_present())
		return (ENXIO);
	disk->dk_flags |= DKF_ALIVE;
	while (disk->dk_flags & DKF_OPENING)
		sleep((caddr_t)disk, PRIBIO);
	disk->dk_label = (caddr_t)&hd_label;
	if (disk->dk_openmask == 0) {
		disk->dk_flags |= DKF_OPENING;
		hdgetinfo(dev);
		disk->dk_flags &= ~DKF_OPENING;
		wakeup((caddr_t)disk);
	}
	if (dkpart(dev) >= hd_label.d_npartitions)
		return (ENXIO);
	mask = 1 << dkpart(dev);
	dkoverlapchk(disk->dk_openmask, dev, disk->dk_label, "hd");
	if (mode == S_IFCHR)
		disk->dk_copenmask |= mask;
	else if (mode == S_IFBLK)
		disk->dk_bopenmask |= mask;
	else
		return (EINVAL);
	disk->dk_openmask |= mask;
	return (0);
}

hdclose(dev, flag, mode)
	dev_t dev;
	int flag, mode;
{
	register struct dkdevice *disk = &hd_dk;
	register int mask = 1 << dkpart(dev);

	if (mode == S_IFCHR)
		disk->dk_copenmask &= ~mask;
	else if (mode == S_IFBLK)
		disk->dk_bopenmask &= ~mask;
	else
		return (EINVAL);
	disk->dk_openmask = disk->dk_bopenmask | disk->dk_copenmask;
	return (0);
}

daddr_t
hdsize(dev)
	dev_t dev;
{
	daddr_t psize;
	int didopen = 0;

	if (dkunit(dev) != 0 || !ata_present())
		return (-1L);
	if (hd_dk.dk_openmask == 0) {
		if (hdopen(dev, FREAD|FWRITE, S_IFBLK))
			return (-1L);
		didopen = 1;
	}
	psize = hd_dk.dk_parts[dkpart(dev)].p_size;
	if (didopen)
		hdclose(dev, FREAD|FWRITE, S_IFBLK);
	return (psize);
}

hdstrategy(bp)
	register struct buf *bp;
{
	long lba, pa;
	u_int asked, left;
	register char *p;
	register int s;

	if (dkunit(bp->b_dev) != 0 || !(hd_dk.dk_flags & DKF_ALIVE)) {
		bp->b_error = ENXIO;
		goto bad;
	}
	/* whole sectors only: a raw transfer may ask for anything */
	if (bp->b_bcount & 511) {
		bp->b_error = EINVAL;
		goto bad;
	}
	asked = bp->b_bcount;
	s = partition_check(bp, &hd_dk);	/* may shorten b_bcount */
	if (s < 0)
		goto bad;
	if (s == 0)
		goto done;
	lba = hd_dk.dk_parts[dkpart(bp->b_dev)].p_offset + bp->b_blkno;
	p = bp->b_un.b_addr;
	pa = bp->b_phys;
	for (left = bp->b_bcount; left != 0; left -= 512) {
		if (bp->b_flags & B_PHYS)
			p = hd_sector;
		if (bp->b_flags & B_READ) {
			if (!ata_read(lba, p))
				break;
			if (bp->b_flags & B_PHYS)
				kcopyout((caddr_t)p, pa, 512);
		} else {
			if (bp->b_flags & B_PHYS)
				kcopyin(pa, (caddr_t)p, 512);
			if (!ata_write(lba, p))
				break;
		}
		p += 512;
		pa += 512;
		lba++;
	}
	/* what was cut off the end of the partition was not transferred */
	bp->b_resid = left + (asked - bp->b_bcount);
	if (left != 0) {
		bp->b_flags |= B_ERROR;
		bp->b_error = EIO;
	}
	goto done;
bad:
	bp->b_flags |= B_ERROR;
done:
	biodone(bp);
}

hdioctl(dev, cmd, data, flag)
	dev_t dev;
	u_int cmd;
	caddr_t data;
	int flag;
{
	return (ioctldisklabel(dev, cmd, data, flag, &hd_dk, hdstrategy));
}
