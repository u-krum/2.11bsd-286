/*
 * if_nereg.h - the NE2000: a National DP8390 Ethernet controller with
 * 16K or more of its own memory, on the ISA bus. What QEMU's ne2k_isa
 * emulates, at the address and interrupt it gives it.
 */
#define	NE_IOBASE	0x300
#define	NE_IRQ		9

#define	NE_DATA		0x10		/* the remote DMA data port */
#define	NE_RESET	0x1f		/* read, then write, to reset */

/* registers, page 0 */
#define	NE_CR		0x00		/* command, on every page */
#define	NE_PSTART	0x01		/* receive ring: first page */
#define	NE_PSTOP	0x02		/* receive ring: page past it */
#define	NE_BNRY		0x03		/* receive ring: read up to */
#define	NE_TPSR		0x04		/* (write) transmit page */
#define	NE_TSR		0x04		/* (read) transmit status */
#define	NE_TBCR0	0x05		/* transmit byte count */
#define	NE_TBCR1	0x06
#define	NE_ISR		0x07		/* interrupt status */
#define	NE_RSAR0	0x08		/* remote DMA address */
#define	NE_RSAR1	0x09
#define	NE_RBCR0	0x0a		/* remote DMA byte count */
#define	NE_RBCR1	0x0b
#define	NE_RCR		0x0c		/* receive configuration */
#define	NE_TCR		0x0d		/* transmit configuration */
#define	NE_DCR		0x0e		/* data configuration */
#define	NE_IMR		0x0f		/* interrupt mask */
/* page 1 */
#define	NE_PAR0		0x01		/* station address, 6 bytes */
#define	NE_CURR		0x07		/* receive ring: filling this page */
#define	NE_MAR0		0x08		/* multicast filter, 8 bytes */

/* command */
#define	CR_STP		0x01		/* stop */
#define	CR_STA		0x02		/* start */
#define	CR_TXP		0x04		/* transmit */
#define	CR_RREAD	0x08		/* remote DMA read */
#define	CR_RWRITE	0x10		/* remote DMA write */
#define	CR_NODMA	0x20		/* no remote DMA, or end it */
#define	CR_PAGE1	0x40

/* interrupt status and mask */
#define	ISR_PRX		0x01		/* packet received */
#define	ISR_PTX		0x02		/* packet sent */
#define	ISR_RXE		0x04		/* receive error */
#define	ISR_TXE		0x08		/* transmit error */
#define	ISR_OVW		0x10		/* receive ring full */
#define	ISR_CNT		0x20		/* error counter */
#define	ISR_RDC		0x40		/* remote DMA done */
#define	ISR_RST		0x80		/* in reset */

#define	DCR_INIT	0x49		/* word transfers, normal, FIFO 8 */
#define	RCR_AB		0x04		/* accept broadcasts */
#define	RCR_MON		0x20		/* monitor: accept nothing */
#define	TCR_LOOP	0x02		/* internal loopback */

/* the card's memory, in 256-byte pages: one transmit buffer, then the ring */
#define	NE_TXPAGE	0x40
#define	NE_RXSTART	0x46
#define	NE_RXSTOP	0x80
