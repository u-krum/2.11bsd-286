/*
 * hd.c - the IDE disk as a block device, through ata.c's polled PIO.
 *
 * Until there is a disk label, the disk has a fixed layout: partition a,
 * the root, is the first HD_ROOT_SECTORS sectors, and partition b, swap,
 * the next HD_SWAP_SECTORS. A buffer's b_blkno is in 512-byte sectors
 * (fs.h's fsbtodb()), and so is hdsize().
 */

#include "param.h"
#include "buf.h"
#include "conf.h"
#include "disk.h"
#include "errno.h"
#include "machine.h"

#define	HD_ROOT_SECTORS	8192L
#define	HD_SWAP_SECTORS	8192L

static long
hdbase(dev)
	dev_t dev;
{
	if (dkunit(dev) != 0)
		return (-1L);
	switch (dkpart(dev)) {
	case 0:
		return (0L);
	case 1:
		return (HD_ROOT_SECTORS);
	}
	return (-1L);
}

hdopen(dev, flag, mode)
	dev_t dev;
	int flag, mode;
{
	if (hdbase(dev) < 0 || !ata_present())
		return (ENXIO);
	return (0);
}

daddr_t
hdsize(dev)
	dev_t dev;
{
	if (hdbase(dev) < 0 || !ata_present())
		return (-1L);
	return (dkpart(dev) == 0 ? HD_ROOT_SECTORS : HD_SWAP_SECTORS);
}

hdstrategy(bp)
	register struct buf *bp;
{
	long base, lba, n;
	register u_int left;
	register char *p;

	base = hdbase(bp->b_dev);
	n = ((long)bp->b_bcount + 511) >> 9;
	if (base < 0 || bp->b_blkno < 0 ||
	    bp->b_blkno + n > hdsize(bp->b_dev)) {
		bp->b_flags |= B_ERROR;
		bp->b_error = ENXIO;
		biodone(bp);
		return;
	}
	p = bp->b_un.b_addr;
	lba = base + bp->b_blkno;
	for (left = bp->b_bcount; left >= 512; left -= 512) {
		if (bp->b_flags & B_READ) {
			if (!ata_read(lba, p))
				break;
		} else if (!ata_write(lba, p))
			break;
		p += 512;
		lba++;
	}
	bp->b_resid = left;
	if (left != 0) {
		bp->b_flags |= B_ERROR;
		bp->b_error = EIO;
	}
	biodone(bp);
}
