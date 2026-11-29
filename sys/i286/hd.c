/*
 * hd.c - the IDE disk, through ata.c: the block device, and
 * the raw one (conf.c's majors).  Written for the 286 in the shape of
 * 2.11BSD's disk drivers (pdpuba/ra.c): the partitions are the disk
 * label's, in sector 1 of partition a; an unlabelled disk is partition a,
 * the whole of it.  A minor is dkminor(unit, partition) (disk.h).
 *
 * The strategy routine queues the buffer, in the order it comes; the drive's
 * interrupts move it a sector at a time and call biodone() at its end, so
 * that other processes run while the disk works.  A buffer's b_blkno is in
 * 512-byte sectors (fs.h's fsbtodb()), and so is a partition's size.  A B_PHYS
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
#include "kernel.h"
#include "ata.h"

long	ata_size();
int	hdstrategy();

static	struct dkdevice hd_dk;
static	struct disklabel hd_label;
static	char hd_sector[512];		/* each sector passes through it */

#define	HDWAIT	10			/* seconds */

static	struct buf *hd_first, *hd_last;	/* the queue, by av_forw */
static	int hd_busy;			/* the drive has hd_first */
static	long hd_pa;			/* where its next sector is, in core */
static	u_int hd_left;			/* and its bytes still to move */
static	int hd_waited;			/* seconds without an interrupt */
static	int hd_watching;		/* hdwatch() is running */
static	hdstart(), hddone(), hdput(), hdwatch();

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
	u_int asked;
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
	bunmap(bp);		/* every buffer's data is outside (seg.h) */
	/* what was cut off the end of the partition is not transferred */
	bp->b_resid = asked - bp->b_bcount;
	bp->av_forw = NULL;
	s = splbio();
	if (!hd_watching) {
		hd_watching = 1;
		timeout(hdwatch, (caddr_t)0, hz);
	}
	if (hd_first == NULL)
		hd_first = bp;
	else
		hd_last->av_forw = bp;
	hd_last = bp;
	if (!hd_busy)
		hdstart();
	splx(s);
	return;
bad:
	bp->b_flags |= B_ERROR;
done:
	biodone(bp);
}

/*
 * The first buffer in the queue is over, with hd_left bytes of it not
 * transferred.
 */
static
hddone()
{
	register struct buf *bp;

	bp = hd_first;
	hd_first = bp->av_forw;		/* biodone() may free it */
	hd_busy = 0;
	bp->b_resid += hd_left;
	if (hd_left != 0) {
		bp->b_flags |= B_ERROR;
		bp->b_error = EIO;
	}
	biodone(bp);
}

/* Give the drive a write's next sector: 0 if it will not take it. */
static
hdput()
{
	dkcopyin(hd_pa, (caddr_t)hd_sector, 512);
	return (ata_putsect(hd_sector));
}

/*
 * Start the first buffer in the queue that the drive will take.  Called at
 * splbio() or from the interrupt, with the drive idle.
 */
static
hdstart()
{
	register struct buf *bp;
	long lba;
	int reading;

	while ((bp = hd_first) != NULL) {
		lba = hd_dk.dk_parts[dkpart(bp->b_dev)].p_offset + bp->b_blkno;
		reading = bp->b_flags & B_READ;
		hd_pa = bp->b_phys;
		hd_left = bp->b_bcount;
		if (hd_left != 0 &&
		    ata_start(lba, (int)(hd_left >> 9), reading) &&
		    (reading || hdput())) {
			hd_busy = 1;
			hd_waited = 0;
			return;
		}
		hddone();
	}
}

/* IRQ 14: a sector has come in, or has gone to the disk. */
hdintr()
{
	register int st;
	int reading;

	st = ata_status();
	if (!hd_busy || st == ATA_BUSY)
		return;
	reading = hd_first->b_flags & B_READ;
	if (st == ATA_FAILED || (reading && st != ATA_DATAREQ))
		goto over;
	hd_waited = 0;
	if (reading) {
		ata_getsect(hd_sector);
		dkcopyout((caddr_t)hd_sector, hd_pa, 512);
	}
	hd_pa += 512;
	hd_left -= 512;
	if (hd_left != 0 && (reading || hdput()))
		return;
over:
	hddone();
	hdstart();
}

/*
 * Once a second, from the first transfer on: a drive that has not
 * interrupted for HDWAIT seconds is not going to.
 */
static
hdwatch()
{
	register int s;

	s = splbio();
	if (hd_busy && ++hd_waited > HDWAIT) {
		printf("hd0: no interrupt\n");
		hddone();
		hdstart();
	}
	timeout(hdwatch, (caddr_t)0, hz);
	splx(s);
}

hdioctl(dev, cmd, data, flag)
	dev_t dev;
	u_int cmd;
	caddr_t data;
	int flag;
{
	return (ioctldisklabel(dev, cmd, data, flag, &hd_dk, hdstrategy));
}
