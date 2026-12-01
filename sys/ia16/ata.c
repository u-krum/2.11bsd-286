/*
 * ata.c - the primary channel's master drive, IDE or the PC AT's own
 * (ST506 on a WD1003), by PIO, with an interrupt (IRQ 14) for each sector;
 * hd.c's hdintr() takes them.  Only the drive's answers to ata_init() are
 * polled for.
 *
 * A drive that gives its size to IDENTIFY is addressed by 28-bit LBA.  One
 * that does not, as the AT's controller does not know the command, is
 * addressed by cylinder, head and sector, with the geometry the BIOS has
 * for it: the AT's fixed disk parameter table, to which the BIOS points
 * interrupt vector 41h.
 */

#include "param.h"
#include "machine.h"
#include "ata.h"

#define	ATA_DATA	0x1f0
#define	ATA_PRECOMP	0x1f1		/* written: write precompensation */
#define	ATA_COUNT	0x1f2
#define	ATA_LBA0	0x1f3		/* or the sector, from 1 */
#define	ATA_LBA1	0x1f4
#define	ATA_LBA2	0x1f5		/* LBA1 and 2, or the cylinder */
#define	ATA_DRIVE	0x1f6
#define	ATA_STATUS	0x1f7
#define	ATA_CMD		0x1f7
#define	ATA_CTL		0x3f6

#define	ST_BSY		0x80
#define	ST_DRQ		0x08
#define	ST_DF		0x20
#define	ST_ERR		0x01

#define	CMOS_HDTYPE	0x12		/* high four bits: drive 0's type */
#define	BIOS_HD0	0x104L		/* vector 41h: offset, segment */
#define	FDPT_SIZE	16		/* the table it points to */
#define	CTL_NIEN	0x02		/* no interrupts */
#define	CTL_HEAD3	0x08		/* more than 8 heads */

static int ata_ok;
static long ata_sectors;
static int ata_heads;			/* 0: the drive takes an LBA */
static int ata_spt;			/* sectors a track */
static int ata_ctl;			/* what the control register keeps */
static int ata_wpcom;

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
	int cyl, sec;

	if (!ata_ok || lba + count > ata_sectors || !wait_nbsy())
		return (0);
	if (ata_heads == 0) {
		outb(ATA_DRIVE, 0xe0 | ((int)(lba >> 24) & 0x0f));
		outb(ATA_LBA0, (int)lba & 0xff);
		outb(ATA_LBA1, (int)(lba >> 8) & 0xff);
		outb(ATA_LBA2, (int)(lba >> 16) & 0xff);
	} else {
		i = ata_heads * ata_spt;	/* sectors a cylinder */
		cyl = lba / i;
		sec = lba % i;
		outb(ATA_PRECOMP, ata_wpcom);
		outb(ATA_DRIVE, 0xa0 | (sec / ata_spt));
		outb(ATA_LBA0, sec % ata_spt + 1);
		outb(ATA_LBA1, cyl & 0xff);
		outb(ATA_LBA2, cyl >> 8);
	}
	outb(ATA_COUNT, count & 0xff);
	outb(ATA_CMD, reading ? 0x20 : 0x30);
	for (i = 0; i < 4; i++)		/* 400ns, before the status is true */
		(void) inb(ATA_CTL);
	return (1);
}

/*
 * The drive's status, which also takes back its interrupt: ATA_BUSY,
 * ATA_FAILED, or else ATA_DATAREQ or ATA_READY.  The drive may still say
 * it is busy when its interrupt arrives (PCjs's AT controller does between
 * a read's sectors), so it is given a little while.
 */
ata_status()
{
	register int st;
	register u_int i;

	for (i = 0; ((st = inb(ATA_STATUS)) & ST_BSY) && i < 1000; i++)
		;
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

/* The size IDENTIFY gives: 0 if the drive will not say. */
static
ata_identify()
{
	register u_int i, w;

	ata_sectors = 0;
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
	return (ata_sectors != 0);
}

/*
 * The BIOS's geometry for the drive, which the controller is told
 * (INITIALIZE DRIVE PARAMETERS): 0 if the CMOS memory says there is no
 * drive, or the table makes no sense.
 */
static
ata_geometry()
{
	u_char t[FDPT_SIZE];
	u_int vec[2];
	register int i, cyls, heads;

	outb(0x70, CMOS_HDTYPE);
	if ((inb(0x71) & 0xf0) == 0)
		return (0);
	kcopyin(BIOS_HD0, (caddr_t)vec, sizeof (vec));
	kcopyin(((long)vec[1] << 4) + vec[0], (caddr_t)t, FDPT_SIZE);
	cyls = t[0] | (t[1] << 8);
	heads = t[2];
	ata_spt = t[14];
	if (cyls <= 0 || cyls > 1024 || heads == 0 || heads > 16 ||
	    ata_spt == 0 || ata_spt > 63)
		return (0);
	ata_ctl = t[8] & CTL_HEAD3;
	ata_wpcom = (t[5] | (t[6] << 8)) >> 2;
	outb(ATA_CTL, CTL_NIEN | ata_ctl);
	outb(ATA_DRIVE, 0xa0 | (heads - 1));
	if (!wait_nbsy())
		return (0);
	outb(ATA_COUNT, ata_spt);
	outb(ATA_CMD, 0x91);
	for (i = 0; i < 4; i++)
		(void) inb(ATA_CTL);
	if (!wait_nbsy() || (inb(ATA_STATUS) & ST_ERR))
		return (0);
	ata_heads = heads;
	ata_sectors = (long)cyls * heads * ata_spt;
	return (1);
}

/* Find the drive, and how it is to be addressed: 1 if it is there. */
ata_init()
{
	ata_ok = ata_heads = ata_ctl = 0;
	if (inb(ATA_STATUS) == 0xff)
		return (0);
	outb(ATA_CTL, CTL_NIEN);
	ata_ok = ata_identify() || ata_geometry();
	if (ata_ok) {
		(void) inb(ATA_STATUS);
		outb(ATA_CTL, ata_ctl);		/* interrupts, from now on */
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
