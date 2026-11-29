/*
 * ata.c - the primary IDE channel's master drive, by PIO and 28-bit LBA,
 * with an interrupt (IRQ 14) for each sector; hd.c's hdintr() takes them.
 * Only the drive's answer to ata_init() is polled for.
 */

#include "param.h"
#include "machine.h"
#include "ata.h"

#define	ATA_DATA	0x1f0
#define	ATA_COUNT	0x1f2
#define	ATA_LBA0	0x1f3
#define	ATA_LBA1	0x1f4
#define	ATA_LBA2	0x1f5
#define	ATA_DRIVE	0x1f6
#define	ATA_STATUS	0x1f7
#define	ATA_CMD		0x1f7
#define	ATA_CTL		0x3f6

#define	ST_BSY		0x80
#define	ST_DRQ		0x08
#define	ST_DF		0x20
#define	ST_ERR		0x01

static int ata_ok;
static long ata_sectors;

/* Wait for the drive not to be busy: 1, or 0 if it never is. */
static
wait_nbsy()
{
	register u_int i, j;

	for (i = 0; i < 1000; i++)
		for (j = 0; j < 1000; j++)
			if ((inb(ATA_STATUS) & ST_BSY) == 0)
				return (1);
	return (0);
}

/* Wait for data: 1, or 0 on an error or if it never comes. */
static
wait_drq()
{
	register int st;

	if (!wait_nbsy())
		return (0);
	st = inb(ATA_STATUS);
	if (st & ST_ERR)
		return (0);
	return ((st & ST_DRQ) != 0);
}

/*
 * Start a command for count sectors (1 to 256) from lba: 1, or 0 if the
 * drive stays busy.  It interrupts when it has a sector for a read, and
 * when it has put one of a write's on the disk; a write's first sector it
 * asks for without one (ata_putsect()).
 */
ata_start(lba, count, reading)
	long lba;
	int count, reading;
{
	register int i;

	if (!ata_ok || !wait_nbsy())
		return (0);
	outb(ATA_DRIVE, 0xe0 | ((int)(lba >> 24) & 0x0f));
	outb(ATA_COUNT, count & 0xff);
	outb(ATA_LBA0, (int)lba & 0xff);
	outb(ATA_LBA1, (int)(lba >> 8) & 0xff);
	outb(ATA_LBA2, (int)(lba >> 16) & 0xff);
	outb(ATA_CMD, reading ? 0x20 : 0x30);
	for (i = 0; i < 4; i++)		/* 400ns, before the status is true */
		(void) inb(ATA_CTL);
	return (1);
}

/*
 * The drive's status, which also takes back its interrupt: ATA_BUSY,
 * ATA_FAILED, or else ATA_DATAREQ or ATA_READY.
 */
ata_status()
{
	register int st;

	st = inb(ATA_STATUS);
	if (st & ST_BSY)
		return (ATA_BUSY);
	if (st & (ST_ERR | ST_DF))
		return (ATA_FAILED);
	return ((st & ST_DRQ) ? ATA_DATAREQ : ATA_READY);
}

/* The sector a read's interrupt says is there. */
ata_getsect(buf)
	register char *buf;
{
	register u_int i, w;

	for (i = 0; i < 512; i += 2) {
		w = inw(ATA_DATA);
		buf[i] = w;
		buf[i + 1] = w >> 8;
	}
}

/* A write's next sector, when the drive asks for it: 0 if it never does. */
ata_putsect(buf)
	register char *buf;
{
	register u_int i;

	if (!wait_drq())
		return (0);
	for (i = 0; i < 512; i += 2)
		outw(ATA_DATA, (buf[i] & 0xff) | (buf[i + 1] << 8));
	return (1);
}

/* Find the drive with IDENTIFY: 1 if it is there. */
ata_init()
{
	register u_int i, w;

	ata_ok = 0;
	if (inb(ATA_STATUS) == 0xff)
		return (0);
	outb(ATA_CTL, 0x02);			/* nIEN: no interrupts */
	outb(ATA_DRIVE, 0xe0);
	if (!wait_nbsy())
		return (0);
	outb(ATA_CMD, 0xec);
	if (inb(ATA_STATUS) == 0 || !wait_drq())
		return (0);
	for (i = 0; i < 256; i++) {
		w = inw(ATA_DATA);
		if (i == 60)
			ata_sectors = w;
		else if (i == 61)
			ata_sectors |= (long)w << 16;
	}
	ata_ok = ata_sectors != 0;
	if (ata_ok) {
		(void) inb(ATA_STATUS);
		outb(ATA_CTL, 0x00);		/* interrupts, from now on */
		pic_enable(ATA_IRQ);
	}
	return (ata_ok);
}

ata_present()
{
	return (ata_ok);
}

long
ata_size()
{
	return (ata_sectors);
}
