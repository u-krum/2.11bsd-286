/*
 * Machine-dependent sysctl names (CTL_MACHDEP), as ia16/cpu.h.
 */
#ifndef _AMD64_CPU_H_
#define _AMD64_CPU_H_

#define	CPU_CONSDEV		1	/* dev_t: console terminal device */
#define	CPU_MAXID		2	/* number of valid machdep ids */

#ifndef	KERNEL
#define CTL_MACHDEP_NAMES { \
	{ 0, 0 }, \
	{ "console_device", CTLTYPE_STRUCT }, \
}
#endif

#endif
