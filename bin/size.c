#if	defined(DOSCCS) && !defined(lint)
static	char *sccsid = "@(#)size.c	4.4.1 (2.11BSD GTE) 1/1/94";
#endif

/*
 * size
 */

#include	<stdio.h>
#include 	<a.out.h>
#ifdef i286
#include	<b286.h>	/* 286 port: its own objects and images */
#endif

int	header;

main(argc, argv)
char **argv;
{
	struct exec buf;
	long sum;
	int gorp,i;
	int err = 0;
	FILE *f;
#if defined(pdp11) || defined(i286)
	struct ovlhdr	ovlbuf;		/* overlay structure */
	long	coresize;		/* total text size */
	short	skip;			/* skip over overlay sizes of 0 */
#endif

	if (argc==1) {
		*argv = "a.out";
		argc++;
		--argv;
	}
	gorp = argc;
	while(--argc) {
		++argv;
		if ((f = fopen(*argv, "r"))==NULL) {
			printf("size: %s not found\n", *argv);
			err++;
			continue;
		}
#ifdef i286
		if (size286(f, *argv, gorp > 2)) {
			fclose(f);
			continue;
		}
#endif
		if (fread((char *)&buf, sizeof(buf), 1, f) != 1 ||
		    N_BADMAG(buf)) {
			printf("size: %s not an object file\n", *argv);
			fclose(f);
			err++;
			continue;
		}
		if (header == 0) {
			printf("text\tdata\tbss\tdec\thex\n");
			header = 1;
		}
		printf("%u\t%u\t%u\t", buf.a_text,buf.a_data,buf.a_bss);
		sum = (long) buf.a_text + (long) buf.a_data + (long) buf.a_bss;
		printf("%ld\t%lx", sum, sum);
		if (gorp>2)
			printf("\t%s", *argv);
#if defined(pdp11) || defined(i286)
#ifdef i286
		if (buf.a_magic == A_MAGIC6) {
#else
		if (buf.a_magic == A_MAGIC5 || buf.a_magic == A_MAGIC6) {
#endif
			fread(&ovlbuf,sizeof(ovlbuf),1,f);
			coresize = buf.a_text;
			for (i = 0; i < NOVL; i++)
				coresize += ovlbuf.ov_siz[i];
			printf("\ttotal text: %ld\n\toverlays: ", coresize);
			for (i = 0,skip = 0; i < NOVL; i++) {
				if (!ovlbuf.ov_siz[i]) {
					++skip;
					continue;
				}
				for (;skip;--skip)
					fputs(",0",stdout);
				if (i > 0)
					putchar(',');
				printf("%u", ovlbuf.ov_siz[i]);
			}
		}
#endif
		printf("\n");
		fclose(f);
	}
	exit(err);
}

#ifdef i286
/*
 * 286 port: if f is an object, or an image, print its sizes, those of its
 * sections or segments added up, and say so; else leave it at its start.
 */
size286(f, name, named)
	register FILE *f;
	char *name;
	int named;
{
	char magic[8];
	struct b286hdr h;
	struct b286sec sec;
	struct b286exe x;
	struct b286seg seg;
	long text, data, bss, sum;
	int n;

	if (fread(magic, sizeof (magic), 1, f) != 1 ||
	    bcmp(magic, B286MAG, 4)) {
		fseek(f, 0L, 0);
		return (0);
	}
	text = data = bss = 0;
	fseek(f, 0L, 0);
	if (!bcmp(magic, B286EXEMAG, 8)) {
		if (fread((char *)&x, sizeof (x), 1, f) != 1)
			goto bad;
		for (n = 0; n < x.nseg; n++) {
			if (fread((char *)&seg, sizeof (seg), 1, f) != 1)
				goto bad;
			if (seg.flags & B286_EXEC)
				text += seg.size;
			else {
				data += seg.filesz;
				bss += seg.size - seg.filesz;
			}
		}
	} else {
		if (fread((char *)&h, sizeof (h), 1, f) != 1)
			goto bad;
		/* the section headers follow the header */
		for (n = 0; n < h.nsec; n++) {
			if (fread((char *)&sec, sizeof (sec), 1, f) != 1)
				goto bad;
			if (sec.flags & B286_EXEC)
				text += sec.size;
			else if (sec.flags & B286_BSS)
				bss += sec.size;
			else if (sec.flags & B286_ALLOC)
				data += sec.size;
		}
	}
	if (header == 0) {
		printf("text\tdata\tbss\tdec\thex\n");
		header = 1;
	}
	sum = text + data + bss;
	printf("%ld\t%ld\t%ld\t%ld\t%lx", text, data, bss, sum, sum);
	if (named)
		printf("\t%s", name);
	printf("\n");
	return (1);
bad:
	printf("size: %s truncated\n", name);
	return (1);
}
#endif
