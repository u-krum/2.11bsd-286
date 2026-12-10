/*
 * ahci.c - the SATA disk, an AHCI HBA on QEMU's q35, in the shape of
 * ia16/hd.c (which this replaces entry for entry): block major 1 and
 * raw major 3, partitions from the disklabel in sector 1 of partition
 * a, an unlabelled disk all partition a. One port, one outstanding
 * command, completion polled (phase 1: no IOAPIC/ACPI routing yet);
 * the register/FIS/PRDT machinery is tools/probe64's proven 0.3 probe.
 * A buffer's b_blkno is in 512-byte sectors; with B_PHYS its data is
 * at the physical address b_phys (identity-mapped, so used directly).
 */

#include <stdint.h>
#include "param.h"

int	hdstrategy();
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
#include <machine/machine.h>
#include "kernel.h"

static inline void outl_(uint16_t port, uint32_t v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(port)); }
static inline uint32_t inl_(uint16_t port){ uint32_t v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(port)); return v; }

struct ahci_cmd_header {
	uint16_t flags;		/* CFL | W<<6 */
	uint16_t prdtl;
	uint32_t prdbc;
	uint32_t ctba, ctbau;
	uint32_t reserved[4];
};
struct ahci_fis {
	uint8_t fis_type, pmport_c, command, featurel;
	uint8_t lba0, lba1, lba2, dev;
	uint8_t lba3, lba4, lba5, featureh;
	uint16_t count;
	uint8_t icc, control;
	uint32_t reserved2;
};
struct ahci_prd {
	uint32_t dba, dbau, reserved, dbc;	/* dbc: bytes-1 | I<<31 */
};

static struct ahci_cmd_header ahci_cmdlist[32] __attribute__((aligned(1024)));
static uint8_t ahci_fisarea[256] __attribute__((aligned(1024)));
static uint8_t ahci_cmdtable[1024] __attribute__((aligned(1024)));
static uint16_t ahci_ident[256] __attribute__((aligned(1024)));

static volatile uint8_t *ahci_abar;
static long ahci_sectors = -1;	/* LBA48 sector count, -1 = no disk */

static uint32_t
ahci_rd(off)
	uint32_t off;
{
	return (*(volatile uint32_t *)(ahci_abar + off));
}
static void
ahci_wr(off, v)
	uint32_t off;
	uint32_t v;
{
	*(volatile uint32_t *)(ahci_abar + off) = v;
}
#define	PREG(r)	(0x100 + (r))	/* port 0: 0x100 + register offset */

static uint32_t
pci_read32(bus, dev, fn, off)
	uint8_t bus, dev, fn;
	uint32_t off;
{
	outl_(0xCF8, 0x80000000U | ((uint32_t)bus<<16) | ((uint32_t)dev<<11) |
	    ((uint32_t)fn<<8) | (off & 0xFC));
	return (inl_(0xCFC));
}
static void
pci_write32(bus, dev, fn, off, v)
	uint8_t bus, dev, fn;
	uint32_t off, v;
{
	outl_(0xCF8, 0x80000000U | ((uint32_t)bus<<16) | ((uint32_t)dev<<11) |
	    ((uint32_t)fn<<8) | (off & 0xFC));
	outl_(0xCFC, v);
}

/*
 * One polled command on slot 0: FIS at cmdtable+0, one PRDT entry at
 * +0x80. Returns 0 on success, EIO on error/timeout.
 */
static int
ahci_issue(cmd, physbuf, bytes, lba, is_write)
	uint8_t cmd;
	unsigned long physbuf;
	uint32_t bytes;
	uint64_t lba;
	int is_write;
{
	struct ahci_cmd_header *h = &ahci_cmdlist[0];
	struct ahci_fis *fis = (struct ahci_fis *)(ahci_cmdtable + 0);
	struct ahci_prd *prd = (struct ahci_prd *)(ahci_cmdtable + 128);
	uint32_t spin;

	bzero((caddr_t)h, sizeof(*h));
	bzero((caddr_t)ahci_cmdtable, sizeof(ahci_cmdtable));
	h->flags = 5 | (is_write ? 0x40 : 0);
	h->prdtl = 1;
	h->ctba = (uint32_t)(unsigned long)ahci_cmdtable;
	prd->dba = (uint32_t)physbuf;
	prd->dbau = (uint32_t)(physbuf >> 32);
	prd->dbc = (bytes - 1) | 0x80000000U;
	fis->fis_type = 0x27;		/* REGISTER H2D */
	fis->pmport_c = 0x80;		/* C bit */
	fis->command = cmd;
	if (cmd != 0xEC) {		/* DMA EXT commands carry LBA+count */
		fis->lba0 = lba; fis->lba1 = lba >> 8; fis->lba2 = lba >> 16;
		fis->lba3 = lba >> 24; fis->lba4 = lba >> 32; fis->lba5 = lba >> 40;
		fis->dev = 0x40;
		fis->count = bytes >> 9;
	}
	ahci_wr(PREG(0x30), 0xFFFFFFFFU);	/* SERR clear */
	ahci_wr(PREG(0x38), 1);		/* PxCI slot 0 */
	for (spin = 0; spin < 3000000U; spin++) {
		if (!(ahci_rd(PREG(0x38)) & 1)) {
			if (ahci_rd(PREG(0x30)) || (ahci_rd(PREG(0x20)) & 1))
				return (EIO);	/* SERR or ERR in TFD */
			if (h->prdbc != bytes)
				return (EIO);
			return (0);
		}
	}
	return (EIO);
}

/* Poll one buffer's worth of sectors through ahci_issue(), in chunks
 * a single PRDT entry can carry (4MB-1 bytes, sector multiples). */
static int
ahci_rw(lba, addr, bytes, writing)
	uint64_t lba;
	unsigned long addr;
	uint32_t bytes;
	int writing;
{
	while (bytes) {
		uint32_t chunk = bytes > 0x400000 ? 0x400000 : bytes;
		int e = ahci_issue(writing ? 0x35 : 0x25, addr, chunk, lba, writing);
		if (e)
			return (e);
		addr += chunk;
		lba += chunk >> 9;
		bytes -= chunk;
	}
	return (0);
}

int
ahci_present()
{
	return (ahci_sectors >= 0);
}

long
ahci_size()
{
	return (ahci_sectors);
}

/* Find the AHCI HBA (class 01:06:01), bring port 0 up, IDENTIFY. */
int
ahci_init()
{
	int bus, dev, fn;

	for (bus = 0; bus < 256; bus++)
	for (dev = 0; dev < 32; dev++)
	for (fn = 0; fn < 8; fn++) {
		uint32_t id, cls, bar5, ghc, cmdreg, spin;
		if (fn && bus == 0 && dev == 0)
			break;
		id = pci_read32(bus, dev, fn, 0);
		if ((id & 0xFFFF) == 0xFFFF)
			continue;
		cls = pci_read32(bus, dev, fn, 0x08);
		if (((cls >> 24) & 0xFF) != 0x01 || ((cls >> 16) & 0xFF) != 0x06 ||
		    ((cls >> 8) & 0xFF) != 0x01)
			continue;
		bar5 = pci_read32(bus, dev, fn, 0x24);
		if (bar5 & 1)
			continue;	/* IO BAR: not AHCI MMIO */
		ahci_abar = (volatile uint8_t *)(unsigned long)(bar5 & ~0xFULL);
		cmdreg = pci_read32(bus, dev, fn, 0x04);
		pci_write32(bus, dev, fn, 0x04, cmdreg | 0x06);	/* MEM + BM */
		ghc = ahci_rd(0x04);
		ahci_wr(0x04, ghc | 0x80000002U);	/* AE + IE */
		if ((ahci_rd(PREG(0x28)) & 0x0F) != 3)
			return (0);	/* no device on port 0 */
		/* stop the port before reprogramming CLB/FB (spec 10.4) */
		ahci_wr(PREG(0x18), ahci_rd(PREG(0x18)) & ~1U);
		for (spin = 0; spin < 1000000 && (ahci_rd(PREG(0x18)) & 0x4000); spin++)
			;
		ahci_wr(PREG(0x00), (uint32_t)(unsigned long)ahci_cmdlist);
		ahci_wr(PREG(0x04), 0);
		ahci_wr(PREG(0x08), (uint32_t)(unsigned long)ahci_fisarea);
		ahci_wr(PREG(0x0C), 0);
		ahci_wr(PREG(0x10), 0xFFFFFFFFU);	/* IS clear */
		ahci_wr(PREG(0x18), 0x10 | 0x01);	/* FRE | ST */
		for (spin = 0; spin < 1000000; spin++)
			if (!(ahci_rd(PREG(0x20)) & 0x88))
				break;
		ahci_wr(PREG(0x30), 0xFFFFFFFFU);
		if (ahci_issue(0xEC, (unsigned long)ahci_ident, 512, 0, 0))
			return (0);
		ahci_sectors = (long)(((uint64_t)ahci_ident[103] << 48) |
		    ((uint64_t)ahci_ident[102] << 32) |
		    ((uint64_t)ahci_ident[101] << 16) | ahci_ident[100]);
		if (ahci_sectors <= 0)
			ahci_sectors = -1;
		return (ahci_present());
	}
	return (0);
}

static	struct dkdevice hd_dk;
static	struct disklabel hd_label;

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
	lp->d_secperunit = ahci_size();
	lp->d_npartitions = 1;
	pi->p_size = ahci_size();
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

	if (dkunit(dev) != 0 || !ahci_present())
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

	if (dkunit(dev) != 0 || !ahci_present())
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

/*
 * The strategy routine, polling: the transfer runs to completion
 * here and biodone() wakes bread()'s waiter (its B_DONE check comes
 * after the strategy call, so synchronous completion is seen).
 */
hdstrategy(bp)
	register struct buf *bp;
{
	u_int asked;
	int s, e;

	if (dkunit(bp->b_dev) != 0 || !(hd_dk.dk_flags & DKF_ALIVE)) {
		bp->b_error = ENXIO;
		goto bad;
	}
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
	bp->b_resid = asked - bp->b_bcount;
	e = ahci_rw(hd_dk.dk_parts[dkpart(bp->b_dev)].p_offset + bp->b_blkno,
	    (unsigned long)bp->b_phys,	/* buffers live at b_phys (286 port) */
	    bp->b_bcount, (bp->b_flags & B_READ) == 0);
	if (e) {
		bp->b_error = e;
		goto bad;
	}
done:
	biodone(bp);
	return;
bad:
	bp->b_flags |= B_ERROR;
	biodone(bp);
}

hdioctl(dev, cmd, data, flag)
	dev_t dev;
	u_int cmd;
	caddr_t data;
	int flag;
{
	return (ioctldisklabel(dev, cmd, data, flag, &hd_dk, hdstrategy));
}
