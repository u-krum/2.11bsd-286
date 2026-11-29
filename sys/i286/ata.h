/* ata.c's interface to hd.c, and its interrupt line to trap.c. */
#ifndef _I286_ATA_H_
#define _I286_ATA_H_

#define	ATA_IRQ		14

/* what ata_status() says */
#define	ATA_BUSY	0
#define	ATA_FAILED	1
#define	ATA_DATAREQ	2
#define	ATA_READY	3

#endif
