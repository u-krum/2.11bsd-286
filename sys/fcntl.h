/*
 * Copyright (c) 1983 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)fcntl.h	5.2 (Berkeley) 1/8/86
 */

/*
 * 286 port: the snapshot's fcntl.h is 4.3BSD's, and 2.11BSD's kernel
 * sources are written against the 4.4BSD one: they use FREAD, FWRITE,
 * FNONBLOCK, FFSYNC, FMARK, FDEFER, FSHLOCK, FEXLOCK, FFLAGS(), FMASK and
 * FCNTLFLAGS, and O_FSYNC, O_SHLOCK and O_EXLOCK, none of which it defines.
 * They are added here with 4.4BSD's values, which agree with every value
 * the 4.3BSD file already had (FNDELAY 4, FAPPEND 010, FASYNC 0100,
 * FCREAT 01000, FTRUNC 02000, FEXCL 04000). An open mode is one less than
 * its kernel f_flag: O_RDONLY 0 is FREAD, O_WRONLY 1 is FWRITE, O_RDWR 2
 * is both (FFLAGS()).
 */

/*
 * Flag values accessible to open(2) and fcntl(2)-- copied from
 * <sys/file.h>.  (The first three can only be set by open.)
 */
#define	O_RDONLY	000		/* open for reading */
#define	O_WRONLY	001		/* open for writing */
#define	O_RDWR		002		/* open for read & write */
#define	O_ACCMODE	003		/* mask for the above */
#define	O_NDELAY	FNDELAY		/* non-blocking open */
					/* really non-blocking I/O for fcntl */
#define	O_NONBLOCK	FNDELAY		/* POSIX's name for O_NDELAY */
#define	O_APPEND	FAPPEND		/* append on each write */
#define	O_SHLOCK	FSHLOCK		/* open with shared file lock */
#define	O_EXLOCK	FEXLOCK		/* open with exclusive file lock */
#define	O_ASYNC		FASYNC		/* signal pgrp when data ready */
#define	O_FSYNC		FFSYNC		/* synchronous writes */
#define	O_CREAT		FCREAT		/* open with file create */
#define	O_TRUNC		FTRUNC		/* open with truncation */
#define	O_EXCL		FEXCL		/* error on create if file exists */

/* The kernel's f_flag: an open mode plus one, so reading and writing are
 * separate bits. Outside the kernel too, because TIOCFLUSH takes them. */
#define	FREAD		00001		/* descriptor read/receive'able */
#define	FWRITE		00002		/* descriptor write/send'able */

#ifndef	F_DUPFD
/* fcntl(2) requests */
#define	F_DUPFD	0	/* Duplicate fildes */
#define	F_GETFD	1	/* Get fildes flags */
#define	F_SETFD	2	/* Set fildes flags */
#define	F_GETFL	3	/* Get file flags */
#define	F_SETFL	4	/* Set file flags */
#define	F_GETOWN 5	/* Get owner */
#define F_SETOWN 6	/* Set owner */

/* flags for F_GETFL, F_SETFL-- copied from <sys/file.h> */
#define	FNDELAY		00004		/* non-blocking reads */
#define	FAPPEND		00010		/* append on each write */
#define	FASYNC		00100		/* signal pgrp when data ready */
#define	FCREAT		01000		/* create if nonexistant */
#define	FTRUNC		02000		/* truncate to zero length */
#define	FEXCL		04000		/* error if already created */
#endif

#define	FNONBLOCK	FNDELAY		/* kernel: no delay */
#define	FSHLOCK		00020		/* kernel: shared lock present */
#define	FEXLOCK		00040		/* kernel: exclusive lock present */
#define	FFSYNC		00200		/* kernel: synchronous writes */

#ifdef KERNEL
#define	FMARK		010000		/* mark during gc() */
#define	FDEFER		020000		/* defer for next gc pass */

/* open() flags to f_flag and back: O_RDONLY..O_RDWR become FREAD|FWRITE */
#define	FFLAGS(oflags)	((oflags) + 1)
#define	OFLAGS(fflags)	((fflags) - 1)

/* the bits kept after open */
#define	FMASK		(FREAD|FWRITE|FAPPEND|FASYNC|FFSYNC|FNONBLOCK)
/* the bits fcntl(F_SETFL) may change */
#define	FCNTLFLAGS	(FAPPEND|FASYNC|FFSYNC|FNONBLOCK)
#endif

/*
 * 286 port: flock() operations, which kern_descrip.c, sys_inode.c and
 * ufs_syscalls.c use and the snapshot defines nowhere; 4.4BSD's values.
 */
#ifndef	LOCK_SH
#define	LOCK_SH		0x01		/* shared file lock */
#define	LOCK_EX		0x02		/* exclusive file lock */
#define	LOCK_NB		0x04		/* don't block when locking */
#define	LOCK_UN		0x08		/* unlock file */
#endif
