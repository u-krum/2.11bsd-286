/*
 * physio.c - raw disk read/write for the amd64 port, in place of
 * vm_swp.c's physio()/rawrw() (not linked on amd64: the swapper is
 * out of scope). Upstream physios straight into the user buffer
 * (B_PHYS, DMA to a locked process); here the transfer bounces
 * through a buffer-cache block instead: same 512-sector device
 * semantics via hdstrategy, no user-page pinning needed, and
 * partial DEV_BSIZE blocks read-modify-write like the block path.
 * Offsets are byte offsets within the partition.
 */

#include "param.h"
#include "user.h"
#include "conf.h"
#include "uio.h"
#include "systm.h"
#include "buf.h"
#include "errno.h"
#include <machine/seg.h>

int uiomove();

rawrw(dev, uio, flag)
	dev_t dev;
	register struct uio *uio;
	int flag;
{
	register struct buf *bp;
	dev_t bdev;
	int error = 0;

	bdev = chrtoblk(dev);
	if (bdev == NODEV)
		return (ENXIO);
	while (uio->uio_resid > 0 && error == 0) {
		long blk = uio->uio_offset >> DEV_BSHIFT;
		int inblk = (int)(uio->uio_offset & (DEV_BSIZE - 1));
		int chunk = DEV_BSIZE - inblk;
		struct iovec *iov = uio->uio_iov;

		if (chunk > iov->iov_len)
			chunk = iov->iov_len;
		if (uio->uio_rw == UIO_READ) {
			bp = bread(bdev, (daddr_t)blk);
			if (bp->b_flags & B_ERROR) {
				brelse(bp);
				error = EIO;
				break;
			}
			if (bp->b_resid) {
				int avail = DEV_BSIZE - bp->b_resid;
				if (avail <= inblk) {
					brelse(bp);
					break;	/* EOF at partition end */
				}
				if (chunk > avail - inblk)
					chunk = avail - inblk;
			}
			error = uiomove(mapin(bp) + inblk, chunk, uio);
			brelse(bp);
		} else {
			bp = bread(bdev, (daddr_t)blk);
			if (bp->b_flags & B_ERROR) {
				/* beyond partition end: a full-block
				 * write needs no read-modify */
				brelse(bp);
				if (inblk != 0 || chunk != DEV_BSIZE) {
					error = EIO;
					break;
				}
				bp = getblk(bdev, (daddr_t)blk);
				bp->b_flags &= ~(B_DONE | B_DELWRI);
			}
			error = uiomove(mapin(bp) + inblk, chunk, uio);
			if (error == 0)
				bwrite(bp);	/* writes and releases */
			else
				brelse(bp);
		}
	}
	return (error);
}
