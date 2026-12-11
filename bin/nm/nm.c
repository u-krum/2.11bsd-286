#if	!defined(lint) && !defined(DOSCCS)
static	char sccsid[] = "@(#)nm.c 2.11BSD 1/22/94";
#endif
/*
 * nm - print name list. string table version
 */
#include <sys/types.h>
#include <sys/dir.h>
#include <ar.h>
#include <stdio.h>
#include <ctype.h>
#include <a.out.h>
#include <sys/file.h>
#include "archive.h"
#include <string.h>
#ifdef i286
#include <b286.h>	/* 286 port: its own objects and images */
int	object286();
#endif

	CHDR	chdr;

#define	SELECT	archive ? chdr.name : *xargv

	char	aflg, gflg, nflg, oflg, pflg, uflg, rflg = 1, archive;
	char	**xargv;
	char	*strp;
	union {
		char	mag_armag[SARMAG+1];
		struct	xexec mag_exp;
	} mag_un;

	off_t	off, skip();
extern	off_t	ftell();
extern	char	*malloc(), *realloc();
extern	long	strtol();
	int	compare(), narg, errs;

main(argc, argv)
	int	argc;
	char	**argv;
{

	if (--argc>0 && argv[1][0]=='-' && argv[1][1]!=0) {
		argv++;
		while (*++*argv) switch (**argv) {

		case 'n':
			nflg++;
			continue;
		case 'g':
			gflg++;
			continue;
		case 'u':
			uflg++;
			continue;
		case 'r':
			rflg = -1;
			continue;
		case 'p':
			pflg++;
			continue;
		case 'o':
			oflg++;
			continue;
		case 'a':
			aflg++;
			continue;
		default:
			fprintf(stderr, "nm: invalid argument -%c\n",
			    *argv[0]);
			exit(2);
		}
		argc--;
	}
	if (argc == 0) {
		argc = 1;
		argv[1] = "a.out";
	}
	narg = argc;
	xargv = argv;
	while (argc--) {
		++xargv;
		namelist();
	}
	exit(errs);
}

#if defined(__amd64__)
/* amd64: print an ELF64 .symtab the way psyms prints a.out nlists:
 * value, one-letter type from the section, name; -g/-u/-a/-o/-p/-n/-r
 * honoured in spirit (locals print lowercase, -n/-r sort by value). */
struct nm_elf_hdr {
	unsigned char	e_ident[16];
	unsigned short	e_type, e_machine;
	unsigned int	e_version;
	unsigned long	e_entry, e_phoff, e_shoff;
	unsigned int	e_flags;
	unsigned short	e_ehsize, e_phentsize, e_phnum;
	unsigned short	e_shentsize, e_shnum, e_shstrndx;
};
struct nm_elf_shdr {
	unsigned int	sh_name, sh_type;
	unsigned long	sh_flags, sh_addr, sh_offset, sh_size;
	unsigned int	sh_link, sh_info;
	unsigned long	sh_align, sh_entsize;
};
struct nm_elf_sym {
	unsigned int	st_name;
	unsigned char	st_info, st_other;
	unsigned short	st_shndx;
	unsigned long	st_value, st_size;
};
struct nm_esym {
	unsigned long	value;
	char		type;
	char		*name;
};

static int
nm_ecmp(p1, p2)
	register struct nm_esym *p1, *p2;
{
	if (p1->value > p2->value)
		return (rflg);
	if (p1->value < p2->value)
		return (-rflg);
	return (strcmp(p1->name, p2->name) * rflg);
}

static void
elf_nm(fi)
	register FILE *fi;
{
	struct nm_elf_hdr eh;
	struct nm_elf_shdr *shs = 0, sh;
	struct nm_esym *syms = 0;
	char *strtab = 0;
	unsigned long i, nsyms = 0, strsz = 0, symoff = 0, stroff = 0;
	int n = 0, cap = 0;

	rewind(fi);
	if (fread(&eh, sizeof(eh), 1, fi) != 1 || eh.e_ident[4] != 2)
		return;
	shs = (struct nm_elf_shdr *)malloc(
	    (eh.e_shnum + 1) * sizeof(struct nm_elf_shdr));
	if (shs == 0)
		return;
	for (i = 0; i < eh.e_shnum; i++) {
		fseek(fi, (long)(eh.e_shoff + i * sizeof(sh)), 0);
		if (fread(&shs[i], sizeof(sh), 1, fi) != 1)
			break;
	}
	for (i = 0; i < eh.e_shnum; i++) {
		if (shs[i].sh_type == 2) {	/* SHT_SYMTAB */
			symoff = shs[i].sh_offset;
			nsyms = shs[i].sh_size / sizeof(struct nm_elf_sym);
			stroff = shs[shs[i].sh_link].sh_offset;
			strsz = shs[shs[i].sh_link].sh_size;
			break;
		}
	}
	if (nsyms == 0)
		goto done;
	strtab = (char *)malloc((int)strsz + 1);
	if (strtab == 0)
		goto done;
	fseek(fi, (long)stroff, 0);
	if (fread(strtab, 1, (int)strsz, fi) != (int)strsz)
		goto done;
	strtab[strsz] = '\0';
	for (i = 0; i < nsyms; i++) {
		struct nm_elf_sym sym;
		int bind, type, c;

		fseek(fi, (long)(symoff + i * sizeof(sym)), 0);
		if (fread(&sym, sizeof(sym), 1, fi) != 1)
			break;
		bind = sym.st_info >> 4;
		type = sym.st_info & 15;
		if (sym.st_name == 0 || type == 3 || type == 4)
			continue;	/* unnamed, SECTION, FILE */
		if (gflg && bind != 1)
			continue;
		if (sym.st_shndx == 0)		/* SHN_UNDEF */
			c = 'u';
		else if (sym.st_shndx == 0xfff1)	/* SHN_ABS */
			c = 'a';
		else if (sym.st_shndx == 0xfff2)	/* SHN_COMMON */
			c = 'c';
		else if (sym.st_shndx > eh.e_shnum)
			continue;
		else if (shs[sym.st_shndx].sh_flags & 0x4)
			c = 't';
		else if (shs[sym.st_shndx].sh_type == 8)
			c = 'b';
		else
			c = 'd';
		if (bind == 1)
			c = toupper(c);
		if (n >= cap) {
			cap = cap ? cap * 2 : 256;
			syms = (struct nm_esym *)realloc((char *)syms,
			    cap * sizeof(struct nm_esym));
			if (syms == 0)
				goto done;
		}
		syms[n].value = sym.st_value;
		syms[n].type = (char)c;
		syms[n].name = strtab + sym.st_name;
		n++;
	}
	if (!pflg)
		qsort(syms, n, sizeof(struct nm_esym), nm_ecmp);
	if (narg > 1 && oflg == 0)
		printf("\n%s:\n", *xargv);
	for (i = 0; i < (unsigned long)n; i++) {
		if (uflg && syms[i].type != 'u' && syms[i].type != 'U')
			continue;
		if (oflg)
			printf("%s:", *xargv);
		if (uflg)
			printf("%s\n", syms[i].name);
		else if (syms[i].type == 'u' || syms[i].type == 'U')
			printf("       %c %s\n", syms[i].type, syms[i].name);
		else
			printf("%lx %c %s\n", syms[i].value, syms[i].type,
			    syms[i].name);
	}
done:
	if (syms)
		free((char *)syms);
	if (strtab)
		free(strtab);
	if (shs)
		free((char *)shs);
}
#endif /* __amd64__ */

namelist()
{
	char	ibuf[BUFSIZ];
	register FILE	*fi;

	archive = 0;
	fi = fopen(*xargv, "r");
	if (fi == NULL) {
		error(0, "cannot open");
		return;
	}
	setbuf(fi, ibuf);

	off = 0;
	fread((char *)&mag_un, 1, sizeof(mag_un), fi);
#if defined(__amd64__)
	/* amd64: guest binaries are ELF; walk the .symtab directly. */
	if (mag_un.mag_armag[0] == 0x7f && mag_un.mag_armag[1] == 'E' &&
	    mag_un.mag_armag[2] == 'L' && mag_un.mag_armag[3] == 'F') {
		elf_nm(fi);
		fclose(fi);
		return;
	}
#endif
	if (strncmp(mag_un.mag_armag, ARMAG, SARMAG)==0) {
		archive++;
		off = SARMAG;
	}
#ifdef i286
	else if (!bcmp(mag_un.mag_armag, B286MAG, 4))
		;	/* 286 port: an object, or an image */
#endif
	else if (N_BADMAG(mag_un.mag_exp.e)) {
		error(0, "bad format");
		goto out;
	}
	rewind(fi);

	if (archive) {
		nextel(fi);
		if (narg > 1)
			printf("\n%s:\n", *xargv);
	}
	do {
		off_t	o, curpos, stroff;
		long	strsiz;
		register i, n;
		struct nlist *symp = NULL;
		struct	nlist sym;

		curpos = ftell(fi);
		fread((char *)&mag_un.mag_exp, 1, sizeof(struct xexec), fi);
#ifdef i286
		/*
		 * 286 port: an image keeps a table in nlist's form, which
		 * its last bytes find; an object's symbols are made into
		 * one.
		 */
		if (!bcmp(mag_un.mag_armag, B286EXEMAG, 8)) {
			struct b286trl trl;

			fseek(fi, -(long)sizeof (trl), L_XTND);
			if (fread((char *)&trl, sizeof (trl), 1, fi) != 1 ||
			    bcmp(trl.magic, B286SYMMAG, 8)) {
				error(0, "no name list");
				continue;
			}
			o = trl.off;
			n = trl.size / sizeof(struct nlist);
			stroff = trl.off + trl.size;
		} else if (!bcmp(mag_un.mag_armag, B286MAG, 4)) {
			if (strp)
				free(strp), strp = 0;
			i = object286(fi, curpos, &symp);
			goto list;
		} else {
#endif
		if (N_BADMAG(mag_un.mag_exp.e))
			continue;

		o = N_SYMOFF(mag_un.mag_exp);
		n = mag_un.mag_exp.e.a_syms / sizeof(struct nlist);
		stroff = curpos + N_STROFF(mag_un.mag_exp);
#ifdef i286
		}
#endif
		fseek(fi, curpos + o, L_SET);
		if (n == 0) {
			error(0, "no name list");
			continue;
		}

		i = 0;
		if (strp)
			free(strp), strp = 0;
		while (--n >= 0) {
			fread((char *)&sym, 1, sizeof(sym), fi);
			if (sym.n_un.n_strx == 0)
				continue;
			if (gflg && (sym.n_type & N_EXT) == 0)
				continue;
			if (uflg && (sym.n_type & N_TYPE) == N_UNDF && sym.n_value)
				continue;
			i++;
		}

		fseek(fi, curpos + o, L_SET);
		symp = (struct nlist *)malloc(i * sizeof (struct nlist));
		if (symp == 0)
			error(1, "out of memory");
		i = 0;
#ifdef i286
		if (!bcmp(mag_un.mag_armag, B286EXEMAG, 8))
			n = (stroff - o) / sizeof(struct nlist);
		else
#endif
		n = mag_un.mag_exp.e.a_syms / sizeof(struct nlist);
		while (--n >= 0) {
			fread((char *)&sym, 1, sizeof(sym), fi);
			if (sym.n_un.n_strx == 0)
				continue;
			if (gflg && (sym.n_type & N_EXT) == 0)
				continue;
			if (uflg && (sym.n_type & N_TYPE) == N_UNDF && sym.n_value)
				continue;
			symp[i++] = sym;
		}
		fseek(fi, stroff, L_SET);
		if (fread(&strsiz, sizeof (long), 1, fi) != 1)
			error(1, "no string table");
		strp = (char *)malloc((int)strsiz);
		if (strp == NULL || strsiz > 48 * 1024L)
			error(1, "ran out of memory");
		if (fread(strp+sizeof(strsiz),(int)strsiz-sizeof(strsiz),1,fi) != 1)
			error(1, "error reading strings");
		for (n = 0; n < i; n++)
			symp[n].n_un.n_name = strp + (int)symp[n].n_un.n_strx;

#ifdef i286
list:
#endif
		if (pflg==0)
			qsort(symp, i, sizeof(struct nlist), compare);
		if ((archive || narg>1) && oflg==0)
			printf("\n%s:\n", SELECT);
		psyms(symp, i);
		if (symp)
			free((char *)symp), symp = NULL;
		if (strp)
			free((char *)strp), strp = NULL;
	} while(archive && nextel(fi));
out:
	fclose(fi);
}

#ifdef i286
/*
 * The symbols of the object at pos, those the flags ask for, as nlist
 * entries in *list, their names in strp: how many there are.
 */
int
object286(fi, pos, list)
	register FILE *fi;
	off_t pos;
	struct nlist **list;
{
	struct b286hdr h;
	struct b286sec sec;
	struct b286sym sym;
	register struct nlist *np;
	unsigned int *flags;
	int n, count, type;

	fseek(fi, pos, L_SET);
	if (fread((char *)&h, sizeof (h), 1, fi) != 1)
		error(1, "truncated object");
	flags = (unsigned int *)malloc((h.nsec + 1) * sizeof (*flags));
	strp = (char *)malloc(h.nstr + 1);
	np = (struct nlist *)malloc((h.nsym + 1) * sizeof (struct nlist));
	if (flags == 0 || strp == 0 || np == 0)
		error(1, "out of memory");
	*list = np;
	/* the section headers follow the header */
	fseek(fi, pos + sizeof (h), L_SET);
	for (n = 1; n <= h.nsec; n++) {
		if (fread((char *)&sec, sizeof (sec), 1, fi) != 1)
			error(1, "truncated object");
		flags[n] = sec.flags;
	}
	fseek(fi, pos + h.stroff, L_SET);
	if (fread(strp, 1, h.nstr, fi) != h.nstr)
		error(1, "error reading strings");
	strp[h.nstr] = '\0';
	fseek(fi, pos + h.symoff, L_SET);
	count = 0;
	for (n = 0; n < h.nsym; n++) {
		if (fread((char *)&sym, sizeof (sym), 1, fi) != 1)
			error(1, "truncated object");
		if (sym.type == B286_SECTION || sym.name >= h.nstr ||
		    strp[sym.name] == '\0')
			continue;
		if (sym.type == B286_FILE)
			type = N_FN;
		else if (sym.sec == B286_UNDEF || sym.sec == B286_COMMON)
			type = N_UNDF;
		else if (sym.sec == B286_ABS)
			type = N_ABS;
		else if (sym.sec < 1 || sym.sec > h.nsec)
			error(1, "bad section number");
		else if (flags[sym.sec] & B286_EXEC)
			type = N_TEXT;
		else if (flags[sym.sec] & B286_BSS)
			type = N_BSS;
		else
			type = N_DATA;
		if (sym.bind == B286_GLOBAL)
			type |= N_EXT;
		if (gflg && (type & N_EXT) == 0)
			continue;
		if (uflg && sym.sec != B286_UNDEF)
			continue;
		np[count].n_un.n_name = strp + sym.name;
		np[count].n_type = type;
		np[count].n_ovly = 0;
		/* an undefined name's value is 0; a common's, its size */
		np[count].n_value = sym.sec == B286_UNDEF ? 0 : sym.value;
		count++;
	}
	free((char *)flags);
	return (count);
}
#endif

psyms(symp, nsyms)
	register struct nlist *symp;
	int nsyms;
{
	register int n, c;

	for (n=0; n<nsyms; n++) {
		c = symp[n].n_type;
		if (c == N_FN)
			c = 'f';
		else switch (c&N_TYPE) {

		case N_UNDF:
			c = 'u';
			if (symp[n].n_value)
				c = 'c';
			break;
		case N_ABS:
			c = 'a';
			break;
		case N_TEXT:
			c = 't';
			break;
		case N_DATA:
			c = 'd';
			break;
		case N_BSS:
			c = 'b';
			break;
		case N_REG:
			c = 'r';
			break;
		default:
			c = '?';
			break;
		}
		if (uflg && c!='u')
			continue;
		if (oflg) {
			if (archive)
				printf("%s:", *xargv);
			printf("%s:", SELECT);
		}
		if (symp[n].n_type&N_EXT)
			c = toupper(c);
		if (!uflg) {
			if (c=='u' || c=='U')
				printf("      ");
			else
				printf(N_FORMAT, symp[n].n_value);
			printf(" %c ", c);
		}
		if (symp[n].n_ovly)
			printf("%s %d\n", symp[n].n_un.n_name,
				symp[n].n_ovly & 0xff);
		else
			printf("%s\n", symp[n].n_un.n_name);
	}
}

compare(p1, p2)
register struct nlist *p1, *p2;
{

	if (nflg) {
		if (p1->n_value > p2->n_value)
			return(rflg);
		if (p1->n_value < p2->n_value)
			return(-rflg);
	}
	return (rflg * strcmp(p1->n_un.n_name, p2->n_un.n_name));
}

nextel(af)
FILE *af;
{
	
	fseek(af, off, L_SET);
	if (get_arobj(af) < 0)
		return(0);
	off += (sizeof (struct ar_hdr) + chdr.size + 
		(chdr.size + chdr.lname & 1));
	return(1);
}

error(n, s)
char *s;
{
	fprintf(stderr, "nm: %s:", *xargv);
	if (archive) {
		fprintf(stderr, "(%s)", chdr.name);
		fprintf(stderr, ": ");
	} else
		fprintf(stderr, " ");
	fprintf(stderr, "%s\n", s);
	if (n)
		exit(2);
	errs = 1;
}

/*
 * "borrowed" from 'ar' because we didn't want to drag in everything else
 * from 'ar'.  The error checking was also ripped out, basically if any
 * of the criteria for being an archive are not met then a -1 is returned
 * and the rest of 'ld' figures out what to do.
*/

typedef struct ar_hdr HDR;
static char hb[sizeof(HDR) + 1];	/* real header */

/* Convert ar header field to an integer. */
#define	AR_ATOI(from, to, len, base) { \
	bcopy(from, buf, len); \
	buf[len] = '\0'; \
	to = strtol(buf, (char **)NULL, base); \
}

/*
 *	read the archive header for this member.  Use a file pointer 
 *	rather than a file descriptor.
 */
get_arobj(fp)
	FILE *fp;
{
	HDR *hdr;
	register int len, nr;
	register char *p;
	char buf[20];

	nr = fread(hb, 1, sizeof(HDR), fp);
	if (nr != sizeof(HDR))
		return(-1);

	hdr = (HDR *)hb;
	if (strncmp(hdr->ar_fmag, ARFMAG, sizeof(ARFMAG) - 1))
		return(-1);

	/* Convert the header into the internal format. */
#define	DECIMAL	10
#define	OCTAL	 8

	AR_ATOI(hdr->ar_date, chdr.date, sizeof(hdr->ar_date), DECIMAL);
	AR_ATOI(hdr->ar_uid, chdr.uid, sizeof(hdr->ar_uid), DECIMAL);
	AR_ATOI(hdr->ar_gid, chdr.gid, sizeof(hdr->ar_gid), DECIMAL);
	AR_ATOI(hdr->ar_mode, chdr.mode, sizeof(hdr->ar_mode), OCTAL);
	AR_ATOI(hdr->ar_size, chdr.size, sizeof(hdr->ar_size), DECIMAL);

	/* Leading spaces should never happen. */
	if (hdr->ar_name[0] == ' ')
		return(-1);

	/*
	 * Long name support.  Set the "real" size of the file, and the
	 * long name flag/size.
	 */
	if (!bcmp(hdr->ar_name, AR_EFMT1, sizeof(AR_EFMT1) - 1)) {
		chdr.lname = len = atoi(hdr->ar_name + sizeof(AR_EFMT1) - 1);
		if (len <= 0 || len > MAXNAMLEN)
			return(-1);
		nr = fread(chdr.name, 1, (size_t)len, fp);
		if (nr != len)
			return(-1);
		chdr.name[len] = 0;
		chdr.size -= len;
	} else {
		chdr.lname = 0;
		bcopy(hdr->ar_name, chdr.name, sizeof(hdr->ar_name));

		/* Strip trailing spaces, null terminate. */
		for (p = chdr.name + sizeof(hdr->ar_name) - 1; *p == ' '; --p);
		*++p = '\0';
	}
	return(1);
}
