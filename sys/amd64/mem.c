/*
 * mem.c - /dev/mem, /dev/kmem, /dev/null and /dev/entropy, from
 * ia16/mem.c: minor 0 is physical memory, 1 the kernel's bytes
 * (its VA), 2 the bit bucket, 3 the entropy pool (stirred from
 * the PIT counter on each read; no interrupt stirring yet).
 */

#include "param.h"
#include "user.h"
#include "conf.h"
#include "uio.h"
#include "systm.h"
#include <machine/seg.h>
#include <machine/machine.h>

extern char _end[];
extern unsigned long bootmem_top;

static u_int entropy[16];
static int entropy_next;

/* Called with interrupts off. */
static void
entropy_stir(source)
	int source;
{
	register u_int count, old;

	outb(0x43, 0);		/* hold counter 0's count to be read */
	count = inb(0x40);
	count |= inb(0x40) << 8;
	old = entropy[entropy_next];
	entropy[entropy_next] = ((old << 5) | (old >> 11)) ^ count ^
	    (source << 12);
	entropy_next = (entropy_next + 1) & 15;
}

mmrw(dev, uio, flag)
	dev_t dev;
	register struct uio *uio;
	int flag;
{
	register struct iovec *iov;
	register u_int c;
	int error, s;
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
			if (uio->uio_offset < 0 ||
			    uio->uio_offset + c > (off_t)bootmem_top)
				return (EIO);
			if (uio->uio_rw == UIO_READ) {
				kcopyin(uio->uio_offset, buf, c);
				error = uiomove(buf, c, uio);
			} else {
				error = uiomove(buf, c, uio);
				if (error == 0)
					kcopyout(buf, uio->uio_offset - c, c);
			}
			continue;
		case 1:		/* kmem: offset is a kernel VA */
			if (uio->uio_offset >= (off_t)_end)
				return (0);
			c = iov->iov_len;
			if (uio->uio_offset + c > (off_t)_end)
				c = (u_int)((off_t)_end - uio->uio_offset);
			error = uiomove((caddr_t)(unsigned long)uio->uio_offset, c, uio);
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
		case 3:		/* entropy */
			if (uio->uio_rw != UIO_READ)
				return (EINVAL);
			s = splhigh();
			entropy_stir(0);
			bcopy((caddr_t)entropy, buf, sizeof(entropy));
			splx(s);
			c = iov->iov_len;
			if (c > sizeof(entropy))
				c = sizeof(entropy);
			return (uiomove(buf, c, uio));
		default:
			return (ENXIO);
		}
	}
	return (error);
}
