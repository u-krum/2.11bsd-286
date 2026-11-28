/*
 * ata.c - the primary IDE channel's master drive, by polled PIO and 28-bit
 * LBA, one sector at a time. IRQ 14 stays masked.
 */

#include "param.h"
#include "machine.h"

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

static
ata_cmd(lba, cmd)
	long lba;
	int cmd;
{
	if (!wait_nbsy())
		return (0);
	outb(ATA_DRIVE, 0xe0 | ((int)(lba >> 24) & 0x0f));
	outb(ATA_COUNT, 1);
	outb(ATA_LBA0, (int)lba & 0xff);
	outb(ATA_LBA1, (int)(lba >> 8) & 0xff);
	outb(ATA_LBA2, (int)(lba >> 16) & 0xff);
	outb(ATA_CMD, cmd);
	return (1);
}

ata_read(lba, buf)
	long lba;
	char *buf;
{
	register u_int i, w;

	if (!ata_ok || !ata_cmd(lba, 0x20) || !wait_drq())
		return (0);
	for (i = 0; i < 512; i += 2) {
		w = inw(ATA_DATA);
		buf[i] = w;
		buf[i + 1] = w >> 8;
	}
	return (1);
}

ata_write(lba, buf)
	long lba;
	char *buf;
{
	register u_int i;

	if (!ata_ok || !ata_cmd(lba, 0x30) || !wait_drq())
		return (0);
	for (i = 0; i < 512; i += 2)
		outw(ATA_DATA, (buf[i] & 0xff) | (buf[i + 1] << 8));
	if (!wait_nbsy())
		return (0);
	return ((inb(ATA_STATUS) & ST_ERR) == 0);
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
