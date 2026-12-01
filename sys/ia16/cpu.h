/*
 * Machine-dependent sysctl names (CTL_MACHDEP): pdp/cpu.h's, less the
 * MSCP and TMSCP controllers the 286 does not have.
 */
#ifndef _I286_CPU_H_
#define _I286_CPU_H_

#define	CPU_CONSDEV		1	/* dev_t: console terminal device */
#define	CPU_MAXID		2	/* number of valid machdep ids */

#ifndef	KERNEL
#define CTL_MACHDEP_NAMES { \
	{ 0, 0 }, \
	{ "console_device", CTLTYPE_STRUCT }, \
}
#endif

#endif
