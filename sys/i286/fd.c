/*
 * fd.c - the floppy drives on the PC's NEC765 controller: the block device,
 * and the raw one (conf.c's majors).  The controller's sequences are the
 * earlier port's (old-bsd-port/bsd/sys/i286/fdc.c), written again for this
 * compiler as one 2.11BSD driver.
 *
 * Only the 1.44MB format: 80 cylinders, 2 heads, 18 sectors of 512 bytes.
 * A floppy has no label; it is one partition, 'a', the whole disk, and a
 * minor is dkminor(unit, 0), so main()'s `rootdev | 1' names nothing.
 * The open routine is Fdopen: fdopen is the file descriptor device's
 * (kern_descrip.c).
 *
 * The controller takes a command a byte at a time through its FIFO,
 * interrupts (IRQ 6) when it has done it, and moves the data by itself
 * through channel 2 of the 8237, to or from fd_dma: one sector, which must
 * not cross a 64K boundary of physical memory.
 *
 * The strategy routine is synchronous, as hd.c's: it waits for each
 * interrupt with the processor idle, and calls biodone() before it
 * returns.  Nothing else runs meanwhile, so the driver needs no queue.
 */

#include "fd.h"
#include "param.h"
#include "systm.h"
#include "kernel.h"
#include "buf.h"
#include "conf.h"
#include "ioctl.h"
#include "disklabel.h"
#include "disk.h"
#include "errno.h"
#include "stat.h"
#include "machine.h"

#define	FD_DOR		0x3f2		/* digital output: motors, select */
#define	FD_MSR		0x3f4		/* main status */
#define	FD_FIFO		0x3f5
#define	FD_CCR		0x3f7		/* data rate */

#define	DOR_ON		0x0c		/* not reset; DMA and IRQ enabled */
#define	DOR_MOTOR(u)	(0x10 << (u))
#define	MSR_RQM		0x80		/* ready for a byte */
#define	MSR_DIO		0x40		/* it is the controller's to give */

#define	C_SPECIFY	0x03
#define	C_RECAL		0x07
#define	C_SENSE		0x08
#define	C_SEEK		0x0f
#define	C_WRITE		0xc5		/* multi-track, MFM */
#define	C_READ		0xe6		/* and skip deleted sectors */

#define	ST1_NW		0x02		/* the disk is write protected */

#define	DMA_ADDR	0x04		/* channel 2's */
#define	DMA_COUNT	0x05
#define	DMA_MASK	0x0a
#define	DMA_MODE	0x0b
#define	DMA_CLEAR	0x0c		/* the byte pointer */
#define	DMA_PAGE	0x81
#define	DMA_TOMEM	0x46		/* single transfers, channel 2 */
#define	DMA_FROMMEM	0x4a

#define	SPT		18
#define	HEADS		2
#define	FDSECTORS	2880L

#define	TRIES		3

long	kvtophys();
int	fdmotoroff();

static	struct dkdevice fd_dk[NFD];
static	char fd_room[1024];
static	char *fd_dma;			/* the half of it the 8237 can use */
static	long fd_dmapa;			/* and its physical address */
static	int fd_ready;			/* the controller has been reset */
static	int fd_motor;			/* the DOR's motor bits */
static	int fd_done;			/* set by the interrupt */
static	u_char fd_st[7];		/* a command's result bytes */

/* The interrupt: a command, or a reset, is over. */
fdintr()
{
	fd_done = 1;
}

/* Clock ticks since boot, near enough for a timeout. */
static long
fdticks()
{
	return ((long)time.tv_sec * hz + lbolt);
}

static
fddelay(n)
	int n;
{
	long end;

	end = fdticks() + n;
	while (fdticks() < end)
		cpu_idle();
}

/* Wait for the interrupt: 1, or 0 if it has not come in two seconds. */
static
fdwait()
{
	long end;

	end = fdticks() + 2 * hz;
	while (fd_done == 0) {
		if (fdticks() >= end)
			return (0);
		cpu_idle();
	}
	return (1);
}

/* Wait until the controller wants (dio 0) or has (MSR_DIO) a byte. */
static
fdrqm(dio)
	int dio;
{
	register u_int i;

	for (i = 0; i < 60000; i++)
		if ((inb(FD_MSR) & (MSR_RQM|MSR_DIO)) == (MSR_RQM|dio))
			return (1);
	return (0);
}

/* Give the controller the n bytes of a command: 1 if it took them. */
static
fdcmd(p, n)
	register u_char *p;
	register int n;
{
	fd_done = 0;
	while (n--) {
		if (!fdrqm(0))
			return (0);
		outb(FD_FIFO, *p++);
	}
	return (1);
}

/* Take n result bytes into fd_st: 1 if it gave them. */
static
fdresult(n)
	int n;
{
	register int i;

	for (i = 0; i < n; i++) {
		if (!fdrqm(MSR_DIO))
			return (0);
		fd_st[i] = inb(FD_FIFO);
	}
	return (1);
}

/* Sense interrupt: ST0 and the cylinder, after a seek or a reset. */
static
fdsense()
{
	u_char c;

	c = C_SENSE;
	return (fdcmd(&c, 1) && fdresult(2));
}

/*
 * Reset the controller and give it its timings, rather than trust what the
 * BIOS left: a step every 3ms, head load 2ms, with DMA; 500K bits a second.
 */
static
fdreset()
{
	u_char c[3];
	register int i;

	fd_done = 0;
	outb(FD_DOR, 0x08);		/* reset */
	for (i = 0; i < 4; i++)
		outb(0x80, 0);		/* a bus cycle each */
	fd_motor = 0;
	outb(FD_DOR, DOR_ON);
	if (!fdwait())
		return (0);
	for (i = 0; i < 4; i++)		/* one for each drive */
		fdsense();
	outb(FD_CCR, 0);
	c[0] = C_SPECIFY;
	c[1] = 0xdf;
	c[2] = 0x02;
	fd_ready = fdcmd(c, 3);
	return (fd_ready);
}

/* Select a drive and have its motor up to speed. */
static
fdselect(unit)
	int unit;
{
	int running;

	untimeout(fdmotoroff, (caddr_t)0);
	running = fd_motor & DOR_MOTOR(unit);
	fd_motor |= DOR_MOTOR(unit);
	outb(FD_DOR, DOR_ON | fd_motor | unit);
	if (!running)
		fddelay(hz / 2);
}

/* Two seconds after the last access, as the BIOS does. */
fdmotoroff()
{
	fd_motor = 0;
	outb(FD_DOR, DOR_ON);
}

/* Back to cylinder 0, which one command may not reach from the far end. */
static
fdrecal(unit)
	int unit;
{
	u_char c[2];
	register int i;

	c[0] = C_RECAL;
	c[1] = unit;
	for (i = 0; i < 2; i++)
		if (fdcmd(c, 2) && fdwait() && fdsense() &&
		    (fd_st[0] & 0x30) == 0x20)
			return (1);
	return (0);
}

static
fdseek(unit, cyl, head)
	int unit, cyl, head;
{
	u_char c[3];

	c[0] = C_SEEK;
	c[1] = (head << 2) | unit;
	c[2] = cyl;
	return (fdcmd(c, 3) && fdwait() && fdsense() &&
	    (fd_st[0] & 0x20) != 0 && fd_st[1] == cyl);
}

/* Aim channel 2 at fd_dma for one sector. */
static
fddmasetup(mode)
	int mode;
{
	int lo;

	lo = loint(fd_dmapa);
	outb(DMA_MASK, 0x06);		/* mask channel 2 */
	outb(DMA_CLEAR, 0);
	outb(DMA_ADDR, lo & 0xff);
	outb(DMA_ADDR, (lo >> 8) & 0xff);
	outb(DMA_PAGE, (int)(fd_dmapa >> 16));
	outb(DMA_CLEAR, 0);
	outb(DMA_COUNT, 511 & 0xff);
	outb(DMA_COUNT, 511 >> 8);
	outb(DMA_MODE, mode);
	outb(DMA_MASK, 0x02);
}

/* One sector between the disk and fd_dma: 0 or an error number. */
static
fdio(unit, sector, reading)
	int unit;
	int sector, reading;
{
	u_char c[9];
	int cyl, head, try;

	cyl = sector / (SPT * HEADS);
	head = sector / SPT % HEADS;
	for (try = 0; try < TRIES; try++) {
		if (!fd_ready && !fdreset())
			return (EIO);
		fdselect(unit);
		if (!fdseek(unit, cyl, head)) {
			if (!fdrecal(unit))
				fd_ready = 0;
			continue;
		}
		fddmasetup(reading ? DMA_TOMEM : DMA_FROMMEM);
		c[0] = reading ? C_READ : C_WRITE;
		c[1] = (head << 2) | unit;
		c[2] = cyl;
		c[3] = head;
		c[4] = sector % SPT + 1;
		c[5] = 2;		/* 512 bytes */
		c[6] = SPT;		/* the track's last sector */
		c[7] = 0x1b;		/* the gap */
		c[8] = 0xff;
		if (!fdcmd(c, 9) || !fdwait() || !fdresult(7)) {
			fd_ready = 0;	/* it is lost: reset it */
			continue;
		}
		if ((fd_st[0] & 0xc0) == 0)
			return (0);
		if (!reading && (fd_st[1] & ST1_NW))
			return (EROFS);
		(void) fdrecal(unit);
	}
	return (EIO);
}

/* Is there such a drive?  The CMOS memory says what is fitted. */
static
fdfitted(unit)
	int unit;
{
	register int types;

	outb(0x70, 0x10);
	types = inb(0x71);
	return ((unit == 0 ? types >> 4 : types & 0x0f) != 0);
}

/* A drive's open: there must be a disk in it that can be read. */
Fdopen(dev, flag, mode)
	dev_t dev;
	int flag, mode;
{
	register int unit = dkunit(dev);
	register struct dkdevice *disk;
	int error;

	if (unit >= NFD || dkpart(dev) != 0 || !fdfitted(unit))
		return (ENXIO);
	if (fd_dma == 0) {
		/* at most one of two adjacent halves crosses 64K */
		fd_dma = fd_room;
		fd_dmapa = kvtophys(fd_dma);
		if ((u_int)loint(fd_dmapa) > (u_int)(0x10000L - 512)) {
			fd_dma += 512;
			fd_dmapa += 512;
		}
		pic_enable(6);
	}
	disk = &fd_dk[unit];
	if (disk->dk_openmask == 0) {
		error = fdio(unit, 0, 1);
		timeout(fdmotoroff, (caddr_t)0, 2 * hz);
		if (error)
			return (error);
		disk->dk_parts[0].p_size = FDSECTORS;
		/* no label to protect from a write to sector 1 */
		disk->dk_flags = DKF_ALIVE | DKF_WLABEL;
	}
	if (mode == S_IFCHR)
		disk->dk_copenmask |= 1;
	else if (mode == S_IFBLK)
		disk->dk_bopenmask |= 1;
	else
		return (EINVAL);
	disk->dk_openmask = disk->dk_bopenmask | disk->dk_copenmask;
	return (0);
}

fdclose(dev, flag, mode)
	dev_t dev;
	int flag, mode;
{
	register struct dkdevice *disk = &fd_dk[dkunit(dev)];

	if (mode == S_IFCHR)
		disk->dk_copenmask = 0;
	else if (mode == S_IFBLK)
		disk->dk_bopenmask = 0;
	else
		return (EINVAL);
	disk->dk_openmask = disk->dk_bopenmask | disk->dk_copenmask;
	return (0);
}

daddr_t
fdsize(dev)
	dev_t dev;
{
	if (dkunit(dev) >= NFD || dkpart(dev) != 0 || !fdfitted(dkunit(dev)))
		return (-1L);
	return (FDSECTORS);
}

fdstrategy(bp)
	register struct buf *bp;
{
	int unit, sector, error;
	u_int asked, left;
	register char *p;
	register int s;
	long pa;

	unit = dkunit(bp->b_dev);
	if (unit >= NFD || !(fd_dk[unit].dk_flags & DKF_ALIVE)) {
		bp->b_error = ENXIO;
		goto bad;
	}
	if (bp->b_bcount & 511) {
		bp->b_error = EINVAL;
		goto bad;
	}
	asked = bp->b_bcount;
	s = partition_check(bp, &fd_dk[unit]);
	if (s < 0)
		goto bad;
	if (s == 0)
		goto done;
	sector = bp->b_blkno;
	p = bp->b_un.b_addr;
	pa = bp->b_phys;
	error = 0;
	for (left = bp->b_bcount; left != 0; left -= 512) {
		if (!(bp->b_flags & B_READ)) {
			if (bp->b_flags & B_PHYS)
				kcopyin(pa, (caddr_t)fd_dma, 512);
			else
				bcopy((caddr_t)p, (caddr_t)fd_dma, 512);
		}
		if (error = fdio(unit, sector, bp->b_flags & B_READ))
			break;
		if (bp->b_flags & B_READ) {
			if (bp->b_flags & B_PHYS)
				kcopyout((caddr_t)fd_dma, pa, 512);
			else
				bcopy((caddr_t)fd_dma, (caddr_t)p, 512);
		}
		p += 512;
		pa += 512;
		sector++;
	}
	timeout(fdmotoroff, (caddr_t)0, 2 * hz);
	bp->b_resid = left + (asked - bp->b_bcount);
	if (error) {
		bp->b_error = error;
		bp->b_flags |= B_ERROR;
	}
	goto done;
bad:
	bp->b_flags |= B_ERROR;
done:
	biodone(bp);
}
