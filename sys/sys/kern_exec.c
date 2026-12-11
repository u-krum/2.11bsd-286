/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)kern_exec.c	1.8 (2.11BSD) 1999/9/6
 */

#include "param.h"
#if defined(__amd64__)
#include <machine/reg.h>
#else
#include "../machine/reg.h"
#endif
#include "../machine/seg.h"

#include "systm.h"
#include "map.h"
#include "user.h"
#include "proc.h"
#include "buf.h"
#include "inode.h"
#include "acct.h"
#include "namei.h"
#include "fs.h"
#include "mount.h"
#include "file.h"
#include "text.h"
#include "signalvar.h"
extern	char	sigprop[];	/* XXX */

/*
 * exec system call, with and without environments.
 */
struct execa {
	char	*fname;
	char	**argp;
	char	**envp;
};

execv()
{
	((struct execa *)u.u_ap)->envp = NULL;
	execve();
}


#if defined(__amd64__)
/*
 * ELF64 loader (amd64): the a.out path below is the 286's; amd64
 * userland is ELF (docs/AMD64.md). execve() has already vetted ip
 * (namei, access, IFREG) and read the first bytes; this loads
 * PT_LOAD segments into fresh vm64 tables, builds the stack
 * (argc, argv[], 0, envp[], 0 at rsp, strings above), and sets the
 * trap frame to the entry point. On failure the old image is
 * untouched. ip is iput by execve's bad: label, as upstream.
 * Text is not shared between processes (no xalloc text sharing in
 * phase 1); #! scripts fall through to upstream's handling, which
 * will then fail ENOEXEC on an ELF interpreter -- noted, accepted.
 */
struct elf_ehdr {
	unsigned char	e_ident[16];
	u_short		e_type, e_machine;
	u32		e_version;
	unsigned long	e_entry, e_phoff, e_shoff;
	u32		e_flags;
	u_short		e_ehsize, e_phentsize, e_phnum;
	u_short		e_shentsize, e_shnum, e_shstrndx;
};
struct elf_phdr {
	u32		p_type, p_flags;
	unsigned long	p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
};

#define	ELF_ET_EXEC	2
#define	ELF_PT_LOAD	1

extern unsigned long vm64_fresh_pml4(void);
extern unsigned long vm64_proc_pml4(struct proc *);
extern void vm64_set_proc_pml4(struct proc *, unsigned long);
extern void vm64_free_tables(struct proc *, unsigned long);
extern int vm64_map(struct proc *, unsigned long, unsigned long, unsigned long);
extern void vm64_set_entry(unsigned long, unsigned long);

static int
elfload(ip, uap, ndp, uid, gid)
	struct inode *ip;
	struct execa *uap;
	struct nameidata *ndp;
	int uid, gid;
{
	struct elf_ehdr eh;
	struct elf_phdr ph;
	struct proc *p = u.u_procp;
	unsigned long oldF, newF, oldtp, lo, hi, va, sp;
	unsigned long argvs[64], envps[64];
	unsigned long aoff[64], eoff[64];
	unsigned long *kbuf, kbytes;
	memaddr kframe = 0, vframe = 0;	/* frames behind kbuf/vec (free by frame, not by shifted pointer) */
	int na, ne, i, resid, e;
	char bounce[512];

	printf("PH elf-in pid=%d sz=%lx ad=%lx\n", p->p_pid, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	e = rdwri(UIO_READ, ip, (caddr_t)&eh, sizeof(eh), (off_t)0,
	    UIO_SYSSPACE, IO_UNIT, &resid);
	if (e || resid) {
		u.u_error = ENOEXEC;
		return (-1);
	}
	if (eh.e_type != ELF_ET_EXEC || eh.e_machine != 0x3e ||
	    eh.e_phentsize != sizeof(ph) || eh.e_phnum == 0 ||
	    eh.e_phnum > 32 || eh.e_entry == 0) {
		u.u_error = ENOEXEC;
		return (-1);
	}
	/*
	 * Collect argv/envp strings into a kernel buffer while the old
	 * image is still the live one (fuword/copyinstr walk its tables).
	 */
	{
		kframe = malloc(coremap, btoc(NCARGS + NBPG));
		if (kframe == 0) {
			{ extern void early_puts(const char *); extern void early_puthex(unsigned long);
			  struct mapent *bp; unsigned long nf=0, tf=0, mx=0;
			  for (bp = coremap[0].m_map; bp < coremap[0].m_limit; bp++) { if (bp->m_size) { nf++; tf += bp->m_size; if (bp->m_size > mx) mx = bp->m_size; } }
			  early_puts("kframe ENOMEM segs="); early_puthex(nf);
			  early_puts(" free="); early_puthex(tf);
			  early_puts(" maxrun="); early_puthex(mx);
			  early_puts(" headsz="); early_puthex((unsigned long)coremap[0].m_map[0].m_size);
			  early_puts(" headaddr="); early_puthex((unsigned long)coremap[0].m_map[0].m_addr);
			  early_puts("\n"); }
			swkill(p, "exec");
			u.u_error = ENOMEM;
			return (-1);
		}
		kbuf = (unsigned long *)(kframe << PGSHIFT);
	}
	na = 0;
	ne = 0;
	kbytes = 0;
	{
		unsigned long *ap = (unsigned long *)uap->argp;
		unsigned long *ep = (unsigned long *)uap->envp;
		int done = 0;
		while (!done) {
			unsigned long str;
			int isarg;
			if (ap) {
				if (na >= 64)
					break;
				str = (unsigned long)fuword((caddr_t)ap++);
				if (str == 0) {
					ap = NULL;
					continue;
				}
				isarg = 1;
				aoff[na] = kbytes;
			} else if (ep) {
				if (ne >= 64)
					break;
				str = (unsigned long)fuword((caddr_t)ep++);
				if (str == 0) {
					done = 1;
					break;
				}
				isarg = 0;
				eoff[ne] = kbytes;
			} else
				break;
			{
				unsigned len;
				int ce = copyinstr((caddr_t)str,
				    (caddr_t)kbuf + kbytes,
				    (unsigned)(NCARGS - kbytes), &len);
				if (ce) {
					u.u_error = (ce == ENOENT) ? E2BIG : ce;
					mfree(coremap, btoc(NCARGS + NBPG),
					    kframe);
					return (-1);
				}
				kbytes += len;
				if (isarg)
					argvs[na++] = str;
				else
					envps[ne++] = str;
			}
		}
	}
	/* image extent */
	lo = hi = 0;
	for (i = 0; i < eh.e_phnum; i++) {
		unsigned long b, t;
		e = rdwri(UIO_READ, ip, (caddr_t)&ph, sizeof(ph),
		    (off_t)(eh.e_phoff + i * sizeof(ph)),
		    UIO_SYSSPACE, IO_UNIT, &resid);
		if (e || resid)
			goto enoexec;
		if (ph.p_type != ELF_PT_LOAD || ph.p_memsz == 0)
			continue;
		if (ph.p_vaddr < UTEXT) {
			u.u_error = ENOEXEC;
			goto fail;
		}
		b = ph.p_vaddr & ~(NBPG - 1);
		t = (ph.p_vaddr + ph.p_memsz + NBPG - 1) & ~(NBPG - 1);
		if (lo == 0 || b < lo)
			lo = b;
		if (t > hi)
			hi = t;
	}
	if (lo == 0)
		goto enoexec;
	/* build fresh tables in the process's slot, old saved aside */
	oldtp = vm64_textpages(p);	/* old image text is shared with parent */
	oldF = vm64_proc_pml4(p);
	newF = vm64_fresh_pml4();
	if (newF == 0) {
		u.u_error = ENOMEM;
		goto fail;
	}
	vm64_set_proc_pml4(p, newF);
	for (i = 0; i < eh.e_phnum; i++) {
		unsigned long b, t, flags, cur, left, foff;
		e = rdwri(UIO_READ, ip, (caddr_t)&ph, sizeof(ph),
		    (off_t)(eh.e_phoff + i * sizeof(ph)),
		    UIO_SYSSPACE, IO_UNIT, &resid);
		if (e || resid)
			goto enoexec;
		if (ph.p_type != ELF_PT_LOAD || ph.p_memsz == 0)
			continue;
		b = ph.p_vaddr & ~(NBPG - 1);
		t = (ph.p_vaddr + ph.p_memsz + NBPG - 1) & ~(NBPG - 1);
		flags = 0x1 | 0x4;			/* P | U */
		if (ph.p_flags & 2)
			flags |= 0x2;		/* W */
		if (!(ph.p_flags & 1))
			flags |= (1UL << 63);	/* NX */
		for (va = b; va < t; va += NBPG) {
			memaddr f = malloc(coremap, 1);
			if (f == 0) {
				u.u_error = ENOMEM;
				goto fail;
			}
			clear(f, 1);
			if (vm64_map(p, va, (unsigned long)f, flags)) {
				u.u_error = ENOMEM;
				goto fail;
			}
		}
		/* file bytes: first page may start mid-page */
		cur = ph.p_vaddr;
		left = ph.p_filesz;
		foff = ph.p_offset;
		while (left) {
			unsigned chunk = left > sizeof(bounce) ?
			    sizeof(bounce) : (unsigned)left;
			e = rdwri(UIO_READ, ip, bounce, chunk, (off_t)foff,
			    UIO_SYSSPACE, IO_UNIT, &resid);
			if (e || resid) {
				u.u_error = EIO;
				goto fail;
			}
			if (copyout(bounce, (caddr_t)cur, chunk)) {
				u.u_error = EFAULT;
				goto fail;
			}
			cur += chunk;
			left -= chunk;
			foff += chunk;
		}
	}
	/* stack: strings at the top, then the pointer vector */
	{
		unsigned long needed = kbytes +
		    (na + ne + 3) * sizeof(long) + NBPG;
		unsigned long spages = (needed + NBPG - 1) >> PGSHIFT;
		unsigned long *vec;
		if (spages < 8)
			spages = 8;
		if (spages > 1024) {
			u.u_error = E2BIG;
			goto fail;
		}
		for (va = UADDRTOP - (spages << PGSHIFT); va < UADDRTOP;
		    va += NBPG) {
			memaddr f = malloc(coremap, 1);
			if (f == 0) {
				u.u_error = ENOMEM;
				goto fail;
			}
			clear(f, 1);
			if (vm64_map(p, va, (unsigned long)f,
			    0x1 | 0x2 | 0x4 | (1UL << 63))) {
				u.u_error = ENOMEM;
				goto fail;
			}
		}
		sp = UADDRTOP;
		for (i = ne - 1; i >= 0; i--) {
			unsigned len = 0;
			while (((char *)kbuf)[eoff[i] + len])
				len++;
			len++;
			sp -= len;
			if (copyout((caddr_t)kbuf + eoff[i], (caddr_t)sp, len))
				goto efault;
			envps[i] = sp;
		}
		for (i = na - 1; i >= 0; i--) {
			unsigned len = 0;
			while (((char *)kbuf)[aoff[i] + len])
				len++;
			len++;
			sp -= len;
			if (copyout((caddr_t)kbuf + aoff[i], (caddr_t)sp, len))
				goto efault;
			argvs[i] = sp;
		}
		{
			vframe = malloc(coremap,
			    btoc((na + ne + 3) * sizeof(long) + NBPG));
			if (vframe)
				vec = (unsigned long *)(vframe << PGSHIFT);
		}
		if (vec == 0) {
			u.u_error = ENOMEM;
			goto fail;
		}
		vec[0] = (unsigned long)na;
		for (i = 0; i < na; i++)
			vec[1 + i] = argvs[i];
		vec[1 + na] = 0;
		for (i = 0; i < ne; i++)
			vec[2 + na + i] = envps[i];
		vec[2 + na + ne] = 0;
		sp -= (na + ne + 3) * sizeof(long);
		sp &= ~0xFUL;
		if (copyout((caddr_t)vec, (caddr_t)sp,
		    (na + ne + 3) * sizeof(long))) {
			mfree(coremap,
			    btoc((na + ne + 3) * sizeof(long) + NBPG),
			    vframe);
			goto efault;
		}
		mfree(coremap, btoc((na + ne + 3) * sizeof(long) + NBPG),
		    vframe);
		p->p_ssize = spages;
		u.u_ssize = spages;	/* sendsig's stackbas() check uses this */
	}
	/* committed: free the old image, install the new */
	vm64_set_proc_pml4(p, oldF);
	vm64_free_tables(p, oldtp);
	printf("PH elf-freedold pid=%d sz=%lx ad=%lx\n", p->p_pid, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	xfree();
	vm64_set_proc_pml4(p, newF);
	sureg();
	if ((p->p_flag & P_TRACED) == 0) {
		u.u_uid = uid;
		p->p_uid = uid;
		u.u_groups[0] = gid;
	} else
		psignal(p, SIGTRAP);
	u.u_svuid = u.u_uid;
	u.u_svgid = u.u_groups[0];
	u.u_acflag &= ~ASUGID;
	u.u_tsize = (hi - UTEXT) >> PGSHIFT;
	u.u_dsize = 0;
	p->p_dsize = 0;	/* expand() trusts p_dsize; the parent's is stale here */
	execsigs(p);
	for (i = 0; i <= u.u_lastfile; i++) {
		if (u.u_pofile[i] & UF_EXCLOSE) {
			closef(u.u_ofile[i]);
			u.u_ofile[i] = NULL;
			u.u_pofile[i] = 0;
		}
	}
	while (u.u_lastfile >= 0 && u.u_ofile[u.u_lastfile] == NULL)
		u.u_lastfile--;
	u.u_acflag &= ~AFORK;
	bcopy((caddr_t)ndp->ni_dent.d_name, (caddr_t)u.u_comm, MAXCOMLEN);
	u.u_ar0[RIP] = eh.e_entry;
	u.u_ar0[RSP] = sp;
	vm64_set_entry(eh.e_entry, sp);	/* dispatch applies it (see vm64.c) */
	u.u_ar0[RAX] = 0;
	u.u_r.r_val1 = 0;
	u.u_r.r_val2 = 0;
	mfree(coremap, btoc(NCARGS + NBPG), kframe);
	return (0);
efault:
	u.u_error = EFAULT;
fail:
	vm64_set_proc_pml4(p, newF);
	vm64_free_tables(p, 0);
	vm64_set_proc_pml4(p, oldF);
	sureg();
	mfree(coremap, btoc(NCARGS + NBPG), kframe);
	return (-1);
enoexec:
	u.u_error = ENOEXEC;
	goto fail;
}
#endif /* __amd64__ */


execve()
{
	printf("PH execve-in pid=%d sz=%lx ad=%lx\n", u.u_procp->p_pid, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	int nc;
	register char *cp;
	register struct buf *bp;
	struct execa *uap = (struct execa *)u.u_ap;
	int na, ne, ucp, ap;
	register int cc;
	unsigned len;
	int indir, uid, gid;
	char *sharg;
	struct inode *ip;
	memaddr bno;
	char cfname[MAXCOMLEN + 1];
#define	SHSIZE	32
	char cfarg[SHSIZE];
	union {
		char	ex_shell[SHSIZE];	/* #! and name of interpreter */
		struct	exec ex_exec;
	} exdata;
	struct	nameidata nd;
	register struct	nameidata *ndp = &nd;
	int resid, error;

	NDINIT(ndp, LOOKUP, FOLLOW, UIO_USERSPACE, uap->fname);
	if ((ip = namei(ndp)) == NULL)
		return;
	printf("PH execve-named pid=%d sz=%lx ad=%lx\n", u.u_procp->p_pid, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	bno = 0;
	bp = 0;
	indir = 0;
	uid = u.u_uid;
	gid = u.u_groups[0];
	if (ip->i_fs->fs_flags & MNT_NOEXEC) {
		u.u_error = EACCES;
		goto bad;
	}
	if ((ip->i_fs->fs_flags & MNT_NOSUID) == 0) {
		if (ip->i_mode & ISUID)
			uid = ip->i_uid;
		if (ip->i_mode & ISGID)
			gid = ip->i_gid;
	}
  again:
	if (access(ip, IEXEC))
		goto bad;
	if ((u.u_procp->p_flag & P_TRACED) && access(ip, IREAD))
		goto bad;
	if ((ip->i_mode & IFMT) != IFREG ||
	    (ip->i_mode & (IEXEC|(IEXEC>>3)|(IEXEC>>6))) == 0) {
		u.u_error = EACCES;
		goto bad;
	}

	/*
	 * Read in first few bytes of file for segment sizes, magic number:
	 *	407 = plain executable
	 *	410 = RO text
	 *	411 = separated I/D
	 *	405 = text overlay
	 *	430 = auto-overlay (nonseparate)
	 *	431 = auto-overlay (separate)
	 * Also an ASCII line beginning with #! is
	 * the file name of a ``shell'' and arguments may be prepended
	 * to the argument list if given here.
	 *
	 * SHELL NAMES ARE LIMITED IN LENGTH.
	 *
	 * ONLY ONE ARGUMENT MAY BE PASSED TO THE SHELL FROM
	 * THE ASCII LINE.
	 */
	exdata.ex_shell[0] = '\0';	/* for zero length files */
	u.u_error = rdwri(UIO_READ, ip, &exdata, sizeof(exdata), (off_t)0,
				UIO_SYSSPACE, IO_UNIT, &resid);
	if (u.u_error)
		goto bad;
	if (resid > sizeof(exdata) - sizeof(exdata.ex_exec) &&
	    exdata.ex_shell[0] != '#') {
		u.u_error = ENOEXEC;
		goto bad;
	}

#if defined(__amd64__)
	if (exdata.ex_shell[0] == 0x7f && exdata.ex_shell[1] == 'E' &&
	    exdata.ex_shell[2] == 'L' && exdata.ex_shell[3] == 'F') {
		elfload(ip, uap, ndp, uid, gid);
		goto bad;
	}
#endif

	switch((int)exdata.ex_exec.a_magic) {

	/*
	 * 286 port: plain (0407) and separate (0411) images, and separate
	 * with several code segments (0431); exec.h
	 */
	case A_MAGIC1:
	case A_MAGIC3:
	case A_MAGIC6:
		break;

	default:
		if (exdata.ex_shell[0] != '#' ||
		    exdata.ex_shell[1] != '!' ||
		    indir) {
			u.u_error = ENOEXEC;
			goto bad;
		}
/*
 * If setuid/gid scripts were to be disallowed this is where it would
 * have to be done.
 *		u.u_uid = uid;
 *		u.u_gid = u_groups[0];
*/
		cp = &exdata.ex_shell[2];		/* skip "#!" */
		while (cp < &exdata.ex_shell[SHSIZE]) {
			if (*cp == '\t')
				*cp = ' ';
			else if (*cp == '\n') {
				*cp = '\0';
				break;
			}
			cp++;
		}
		if (*cp != '\0') {
			u.u_error = ENOEXEC;
			goto bad;
		}
		cp = &exdata.ex_shell[2];
		while (*cp == ' ')
			cp++;
		ndp->ni_dirp = cp;
		while (*cp && *cp != ' ')
			cp++;
		cfarg[0] = '\0';
		if (*cp) {
			*cp++ = '\0';
			while (*cp == ' ')
				cp++;
			if (*cp)
				bcopy((caddr_t)cp, (caddr_t)cfarg, SHSIZE);
		}
		indir = 1;
		iput(ip);
		ndp->ni_nameiop = LOOKUP | FOLLOW;
		ndp->ni_segflg = UIO_SYSSPACE;
		ip = namei(ndp);
		if (ip == NULL)
			return;
		bcopy((caddr_t)ndp->ni_dent.d_name, (caddr_t)cfname, MAXCOMLEN);
		cfname[MAXCOMLEN] = '\0';
		goto again;
	}

	/*
	 * Collect arguments on "file" in swap space.
	 *
	 * 286 port: there is no swap device. The arguments are collected in
	 * core instead, NCARGS of it at bno, a block at a time through one
	 * buffer, bp, which is copied out to it and back (vm286.c's window
	 * copies); ARGPA is where block number blk of them is.
	 */
#define	ARGBLK		(CLSIZE*NBPG)
#define	ARGPA(blk)	(((long)bno << 6) + (long)(blk) * ARGBLK)
	na = 0;
	ne = 0;
	nc = 0;
	cc = 0;
	bno = malloc(coremap, btoc(NCARGS + MAXBSIZE));
	if (bno == 0) {
		swkill(u.u_procp, "exec");
		goto bad;
	}
	bp = geteblk();
	/*
	 * Copy arguments into file in argdev area.
	 */
	if (uap->argp) for (;;) {
		ap = NULL;
		sharg = NULL;
		if (indir && na == 0) {
			sharg = cfname;
			ap = (int)sharg;
			uap->argp++;		/* ignore argv[0] */
		} else if (indir && (na == 1 && cfarg[0])) {
			sharg = cfarg;
			ap = (int)sharg;
		} else if (indir && (na == 1 || na == 2 && cfarg[0]))
			ap = (int)uap->fname;
		else if (uap->argp) {
			ap = fuword((caddr_t)uap->argp);
			uap->argp++;
		}
		if (ap == NULL && uap->envp) {
			uap->argp = NULL;
			if ((ap = fuword((caddr_t)uap->envp)) != NULL)
				uap->envp++, ne++;
		}
		if (ap == NULL)
			break;
		na++;
		if (ap == -1) {
			u.u_error = EFAULT;
			break;
		}
		do {
			if (cc <= 0) {
				/*
				 * We depend on NCARGS being a multiple of
				 * CLSIZE*NBPG.  This way we need only check
				 * overflow before each buffer allocation.
				 */
				if (nc >= NCARGS-1) {
					error = E2BIG;
					break;
				}
				if (nc)
					kcopyout(mapin(bp),
					    ARGPA(nc / ARGBLK - 1), ARGBLK);
				cc = ARGBLK;
				cp = mapin(bp);
			}
			if (sharg) {
				error = copystr(sharg, cp, (unsigned)cc, &len);
				sharg += len;
			} else {
				error = copyinstr((caddr_t)ap, cp, (unsigned)cc,
				    &len);
				ap += len;
			}
			cp += len;
			nc += len;
			cc -= len;
		} while (error == ENOENT);
		if (error) {
			u.u_error = error;
			goto bad;
		}
	}
	/* the last, partly filled, block */
	if (nc)
		kcopyout(mapin(bp), ARGPA((nc - 1) / ARGBLK), ARGBLK);
	mapout(bp);		/* getxfile() may sleep, and reads blocks */
	nc = (nc + NBPW-1) & ~(NBPW-1);
	getxfile(ip, &exdata.ex_exec, nc + (na+4)*NBPW, uid, gid);
	if (u.u_error)
		goto bad;
	iput(ip);
	ip = NULL;

	/*
	 * Copy back arglist.
	 */
	ucp = -nc - NBPW;
	ap = ucp - na*NBPW - 3*NBPW;
	u.u_ar0[R6] = ap;
	(void) suword((caddr_t)ap, na-ne);
	nc = 0;
	cc = 0;
	for (;;) {
		ap += NBPW;
		if (na == ne) {
			(void) suword((caddr_t)ap, 0);
			ap += NBPW;
		}
		if (--na < 0)
			break;
		(void) suword((caddr_t)ap, ucp);
		do {
			if (cc <= 0) {
				cc = ARGBLK;
				cp = mapin(bp);
				kcopyin(ARGPA(nc / ARGBLK), cp, ARGBLK);
			}
			error = copyoutstr(cp, (caddr_t)ucp, (unsigned)cc,
			    &len);
			ucp += len;
			cp += len;
			nc += len;
			cc -= len;
		} while (error == ENOENT);
		if (error == EFAULT)
			panic("exec: EFAULT");
	}
	mapout(bp);
	(void) suword((caddr_t)ap, 0);
	(void) suword((caddr_t)(-NBPW), 0);
	execsigs(u.u_procp);
	for	(cp = u.u_pofile, cc = 0; cc <= u.u_lastfile; cc++, cp++)
		{
		if	(*cp & UF_EXCLOSE)
			{
			(void)closef(u.u_ofile[cc]);
			u.u_ofile[cc] = NULL;
			*cp = 0;
			}
		}
	while (u.u_lastfile >= 0 && u.u_ofile[u.u_lastfile] == NULL)
		u.u_lastfile--;

	/*
	 * inline expansion of setregs(), found
	 * in ../pdp/machdep.c
	 *
	 * setregs(exdata.ex_exec.a_entry);
	 */
	/* 286 port: an entry point may be odd; there is no FP-11 status */
	u.u_ar0[PC] = exdata.ex_exec.a_entry;
	execcs();		/* in code segment 0 (trap.c) */

	/*
	 * Remember file name for accounting.
	 */
	u.u_acflag &= ~AFORK;
	if (indir)
		bcopy((caddr_t)cfname, (caddr_t)u.u_comm, MAXCOMLEN);
	else
		bcopy((caddr_t)ndp->ni_dent.d_name, (caddr_t)u.u_comm, MAXCOMLEN);
bad:
	if (bp) {
		bp->b_flags |= B_AGE;
		brelse(bp);
	}
	if (bno)
		mfree(coremap, btoc(NCARGS + MAXBSIZE), bno);
	if (ip)
		iput(ip);
}

/*
 * Reset signals for an exec of the specified process.  In 4.4 this function
 * was in kern_sig.c but since in 2.11 kern_sig and kern_exec will likely be
 * in different overlays placing this here potentially saves a kernel overlay
 * switch.
 */
void
execsigs(p)
	register struct proc *p;
{
	register int nc;
	unsigned long mask;

	/*
	 * Reset caught signals.  Held signals remain held
	 * through p_sigmask (unless they were caught,
	 * and are now ignored by default).
	 */
	while (p->p_sigcatch) {
		nc = ffs(p->p_sigcatch);
		mask = sigmask(nc);
		p->p_sigcatch &= ~mask;
		if (sigprop[nc] & SA_IGNORE) {
			if (nc != SIGCONT)
				p->p_sigignore |= mask;
			p->p_sig &= ~mask;
		}
		u.u_signal[nc] = SIG_DFL;
	}
	/*
	 * Reset stack state to the user stack (disable the alternate stack).
	 */
	u.u_sigstk.ss_flags = SA_DISABLE;
	u.u_sigstk.ss_size = 0;
	u.u_sigstk.ss_base = 0;
	u.u_psflags = 0;
}
/*
 * Read in and set up memory for executed file.
 * u.u_error set on error
 *
 * 286 port: a process's data and stack are one 64K segment of core it
 * keeps from fork to exit (machine/machparam.h), so there is nothing to
 * allocate here unless it has none, and the text is shared, in a segment
 * of its own (0411, and 0431 with its further segments), or is the bottom
 * of the data (0407). No overlays are switched, and there is no vfork:
 * vfork is fork (kern_fork.c).
 */
getxfile(ip, ep, nargc, uid, gid)
	struct inode *ip;
	register struct exec *ep;
	int nargc, uid, gid;
{
	long lsize;
	off_t	offset;
	u_int ds, ts, ss;
	int sep;
	struct ovlhdr o;
	u_short csize[NCSEG - 1], ocsize[NCSEG - 1];
	register int n;
	int resid;

	sep = 0;
	switch(ep->a_magic) {
		case A_MAGIC1:
			lsize = (long)ep->a_data + ep->a_text;
			ep->a_data = (u_int)lsize;
			if (lsize != ep->a_data) {	/* check overflow */
				u.u_error = ENOMEM;
				return;
			}
			ep->a_text = 0;
			break;
		case A_MAGIC3:
		case A_MAGIC6:
			sep++;
			break;
	}

	/* the sizes of code segments 1 up, which follow segment 0 */
	bzero((caddr_t)csize, sizeof(csize));
	if (ep->a_magic == A_MAGIC6) {
		u.u_error = rdwri(UIO_READ, ip, (caddr_t)&o, sizeof(o),
		    (off_t)sizeof(struct exec), UIO_SYSSPACE, IO_UNIT, &resid);
		if (u.u_error)
			return;
		/* present ones first, none empty before the last */
		for (n = 0; resid == 0 && n < NOVL; n++)
			if (o.ov_siz[n] && (n >= NCSEG - 1 ||
			    (o.ov_siz[n] & 1) || (n && o.ov_siz[n - 1] == 0)))
				resid = 1;
		if (resid || ep->a_text == 0) {
			u.u_error = ENOEXEC;
			return;
		}
		for (n = 0; n < NCSEG - 1; n++)
			csize[n] = segclicks(o.ov_siz[n]);
	}

	if (ip->i_text && (ip->i_text->x_flag & XTRC)) {
		u.u_error = ETXTBSY;
		return;
	}
	if (ep->a_text != 0 && (ip->i_flag&ITEXT) == 0 &&
	    ip->i_count != 1) {
		register struct file *fp;

		for (fp = file; fp < fileNFILE; fp++) {
			if (fp->f_type == DTYPE_INODE &&
			    fp->f_count > 0 &&
			    (struct inode *)fp->f_data == ip &&
			    (fp->f_flag&FWRITE)) {
				u.u_error = ETXTBSY;
				return;
			}
		}
	}

	/*
	 * find text and data sizes try; them out for possible
	 * overflow of max sizes
	 */
	ts = segclicks(ep->a_text);
	for (n = 0; n < NCSEG - 1; n++)
		ts += csize[n];
	lsize = (long)ep->a_data + ep->a_bss;
	if (lsize != (u_int)lsize) {
		u.u_error = ENOMEM;
		return;
	}
	ds = btoc(lsize);
	ss = SSIZE + btoc(nargc);
	/* estabur() reads the new sizes; the old stay if it refuses them */
	bcopy((caddr_t)u.u_csize, (caddr_t)ocsize, sizeof(ocsize));
	bcopy((caddr_t)csize, (caddr_t)u.u_csize, sizeof(csize));
	if (estabur(ts, ds, ss, sep, RO)) {
		bcopy((caddr_t)ocsize, (caddr_t)u.u_csize, sizeof(ocsize));
		return;
	}
	if (u.u_procp->p_daddr == 0 && dsalloc_proc(u.u_procp))
		return;

	/*
	 * clear core at this point, committed to the new image
	 */
	u.u_prof.pr_scale = 0;
	xfree();
	expand(ds, S_DATA);
	{
		register u_int numc, startc;

		startc = btoc(ep->a_data);	/* clear BSS only */
		if (startc != 0)
			startc--;
		/*
		 * 286 port: and everything above it, to the stack. The data
		 * segment is all of 64K (vm286.c), so what is above the
		 * break is the process's from here on: sbrk() does not
		 * clear it, and fork() copies it (sbrk() in kern_mman.c
		 * says why).
		 */
		numc = DSEG_CLICKS - startc;
		clear(u.u_procp->p_daddr + startc, numc);
	}
	expand(ss, S_STACK);
	clear(u.u_procp->p_saddr, ss);
	xalloc(ip, ep, ep->a_magic == A_MAGIC6 ? &o : (struct ovlhdr *)0);

	/*
	 * read in data segment
	 */
	estabur(ts, ds, ss, sep, RO);
	offset = sizeof(struct exec) + (off_t)ep->a_text;
	if (ep->a_magic == A_MAGIC6) {
		offset += sizeof(struct ovlhdr);
		for (n = 0; n < NCSEG - 1; n++)
			offset += o.ov_siz[n];
	}
	rdwri(UIO_READ, ip, (caddr_t) 0, ep->a_data, offset,
		UIO_USERSPACE, IO_UNIT, (int *)0);

	/*
	 * set SUID/SGID protections, if no tracing
	 */
	if ((u.u_procp->p_flag & P_TRACED)==0) {
		u.u_uid = uid;
		u.u_procp->p_uid = uid;
		u.u_groups[0] = gid;
	} else
		psignal(u.u_procp, SIGTRAP);
	u.u_svuid = u.u_uid;
	u.u_svgid = u.u_groups[0];
	u.u_acflag &= ~ASUGID;	/* start fresh setuid/gid priv use */
	u.u_fpoff = ep->a_unused;	/* 286: for sendsig() */
	u.u_tsize = ts;
	u.u_dsize = ds;
	u.u_ssize = ss;
	estabur(ts, ds, ss, sep, RO);
}
