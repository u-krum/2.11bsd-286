/*
 * amd64 machine declarations for the 2.11BSD kernel (LP64, long mode).
 *
 * The CPU is always in long mode, ring 0 kernel / ring 3 user, identity
 * mapped (phys == virt). There are no segments with limits and no
 * segment windows: GDT entries exist only to give the CPU code/data
 * descriptors with the right L (long) bit and privilege. The layout is
 * shared with sys/amd64/locore.S (SEL_* numbers must match).
 *
 *	0x00	null
 *	0x08	kernel code (64-bit, DPL 0)	SEL_KCODE
 *	0x10	kernel data (DPL 0)		SEL_KDATA
 *	0x18	unused (padding; see STAR note below)
 *	0x20	user data (DPL 3)		SEL_UDATA
 *	0x28	user code (64-bit, DPL 3)	SEL_UCODE (RPL added on load)
 *	0x30	TSS (DPL 0, 16 bytes)		SEL_TSS
 *
 * STAR's sysret selector field is 0x1B: CS = field+16 = 0x2B (SEL_UCODE|3)
 * and SS = field+8 = 0x23 (SEL_UDATA|3) on this QEMU (its sysret SS is
 * field+8, where the SDM says +24; observed 0x13 with field 0x0B). The
 * layout above makes both land on user descriptors here.
 */
#ifndef _AMD64_MACHINE_H_
#define _AMD64_MACHINE_H_

typedef unsigned char u8;
typedef unsigned short u16;
/* u32/s32/u64/s64 come from sys/h/types.h (fixed-width there on amd64). */

#define SEL_KCODE	0x08
#define SEL_KDATA	0x10
#define SEL_UCODE	0x28
#define SEL_UDATA	0x20
#define SEL_TSS		0x30
#define NGDT		6		/* indices 0..5 incl. the TSS's second slot */

#define USEL_CODE	(SEL_UCODE | 3)	/* as ring 3 loads it (sysret SS/CS) */
#define USEL_DATA	(SEL_UDATA | 3)
#define KSEL_CODE	SEL_KCODE
#define KSEL_DATA	SEL_KDATA

/* descriptor access bytes (for the .quad encodings locore.S builds) */
#define ACC_KCODE64	0x9a	/* present, DPL 0, code, readable; L set in flags */
#define ACC_KDATA	0x92	/* present, DPL 0, data, writable */
#define ACC_UCODE64	0xfa	/* present, DPL 3, code, readable */
#define ACC_UDATA	0xf2	/* present, DPL 3, data, writable */
#define ACC_TSS		0x89	/* present, DPL 0, available 64-bit TSS */

/* port I/O (inb/outb &c. as ia16/machine.h has them) */
#ifndef _AMD64_INB
#define _AMD64_INB
static __inline__ void outb(unsigned short port, unsigned char v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port)); }
static __inline__ unsigned char inb(unsigned short port){ unsigned char v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port)); return v; }
static __inline__ void outw(unsigned short port, unsigned short v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port)); }
static __inline__ unsigned short inw(unsigned short port){ unsigned short v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(port)); return v; }
static __inline__ void outl(unsigned short port, unsigned int v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(port)); }
static __inline__ unsigned int inl(unsigned short port){ unsigned int v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(port)); return v; }
#endif

#endif
