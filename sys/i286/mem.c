/*
 * mem.c - /dev/mem, /dev/kmem and /dev/null, from pdp/mem.c: minor 0 is
 * physical memory, 1 the kernel's data segment, 2 the bit bucket.  The 286
 * port adds 3, /dev/entropy: when the interrupts have come.
 */

#include "param.h"
#include "user.h"
#include "conf.h"
#include "uio.h"
#include "systm.h"
#include "machine.h"

/*
 * /dev/entropy.  Every interrupt folds the 8253's count at that moment, and
 * which interrupt it was, into a pool of 32 bytes.  A read gives the pool,
 * at most once a call.  This is raw material and not random numbers: its
 * bits are far from even, and nothing says how many cannot be guessed.  A
 * reader hashes what it gets (usr.bin/fetch/random.c).
 */
static u_int entropy[16];
static int entropy_next;

/* Called with interrupts off. */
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
