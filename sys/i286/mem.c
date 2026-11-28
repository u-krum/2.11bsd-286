/*
 * mem.c - /dev/mem, /dev/kmem and /dev/null, from pdp/mem.c: minor 0 is
 * physical memory, 1 the kernel's data segment, 2 the bit bucket.
 */

#include "param.h"
#include "user.h"
#include "conf.h"
#include "uio.h"
#include "systm.h"
#include "machine.h"

mmrw(dev, uio, flag)
	dev_t dev;
	register struct uio *uio;
	int flag;
{
	register struct iovec *iov;
	register u_int c;
	int error;
	char buf[128];

	error = 0;
	while (uio->uio_resid && error == 0) {
		iov = uio->uio_iov;
		if (iov->iov_len == 0) {
			uio->uio_iov++;
			uio->uio_iovcnt--;
			continue;
		}
		switch (minor(dev)) {
		case 0:		/* mem: a bounce buffer at a time */
			c = iov->iov_len;
			if (c > sizeof(buf))
				c = sizeof(buf);
			if (uio->uio_rw == UIO_READ) {
				kcopyin(uio->uio_offset, buf, c);
				error = uiomove(buf, c, uio);
			} else {
				error = uiomove(buf, c, uio);
				if (error == 0)
					kcopyout(buf, uio->uio_offset - c, c);
			}
			continue;
		case 1:		/* kmem */
			if (uio->uio_offset >= 0x10000L)
				return (0);
			c = iov->iov_len;
			if ((long)c > 0x10000L - uio->uio_offset)
				c = 0x10000L - uio->uio_offset;
			error = uiomove((caddr_t)(u_int)uio->uio_offset, c, uio);
			continue;
		case 2:		/* null */
			if (uio->uio_rw == UIO_READ)
				return (0);
			c = iov->iov_len;
			iov->iov_base += c;
			iov->iov_len -= c;
			uio->uio_offset += c;
			uio->uio_resid -= c;
			continue;
		default:
			return (ENXIO);
		}
	}
	return (error);
}
