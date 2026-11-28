/*
 * obj.c -- the 286 assembler: the object and bin writers.
 *
 * The object is the one docs/OBJECT.md defines; the bin output is the
 * flat text-then-data file -f bin asks for, for the test loader.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "as.h"

static void put16(f, v)
FILE *f;
long v;
{
	putc(v & 0xff, f);
	putc((v >> 8) & 0xff, f);
}

static void put32(f, v)
FILE *f;
long v;
{
	putc(v & 0xff, f);
	putc((v >> 8) & 0xff, f);
	putc((v >> 16) & 0xff, f);
	putc((v >> 24) & 0xff, f);
}

void writeobj()
{
	FILE *f;
	struct sym *s;
	struct reloc r;
	int nsym, i;
	long secoff, symoff, reloff, stroff, off, strl, nameoff, n;
	long secoffs[MAXSEC];

	nsym = 0;
	strl = 0;
	for (i = 0; i < nsec; i++)
		strl += strlen(sects[i].name) + 1;
	nameoff = strl;		/* the symbols' names follow the sections' */
	for (s = syms; s; s = s->next) {
		s->idx = -1;
		if (s->everdef || s->global) {
			s->idx = nsym++;
			strl += strlen(s->name) + 1;
		}
	}

	secoff = 32 + 16 * nsec;
	off = secoff;
	for (i = 0; i < nsec; i++) {
		off = (off + 1) & ~1L;
		secoffs[i] = off;
		if (!(sects[i].flags & S_BSS))
			off += sects[i].len;
	}
	symoff = (off + 1) & ~1L;
	reloff = symoff + 12L * nsym;
	stroff = reloff + 12L * nreloc;

	f = fopen(outname, "w");
	if (f == NULL) {
		fprintf(stderr, "as: cannot create %s\n", outname);
		exit(1);
	}

	fwrite("B286", 1, 4, f);
	put16(f, 1);
	put16(f, 0);
	put16(f, nsec);
	put16(f, nsym);
	put16(f, nreloc);
	put16(f, strl);
	put32(f, symoff);
	put32(f, reloff);
	put32(f, stroff);
	put32(f, secoff);

	off = 0;
	for (i = 0; i < nsec; i++) {
		put16(f, off);
		off += strlen(sects[i].name) + 1;
		put16(f, sects[i].flags);
		put32(f, sects[i].len);
		put32(f, (sects[i].flags & S_BSS) ? 0 : secoffs[i]);
		put16(f, sects[i].align ? sects[i].align : 1);
		put16(f, 0);
	}
	for (i = 0; i < nsec; i++) {
		if (sects[i].flags & S_BSS)
			continue;
		if (sects[i].len == 0)
			continue;
		fseek(f, secoffs[i], 0);
		copysect(&sects[i], f);
	}

	fseek(f, symoff, 0);
	for (s = syms; s; s = s->next) {
		int type, bind;

		if (s->idx < 0)
			continue;
		type = 1;
		if (s->sec >= 0 && (sects[s->sec].flags & S_EXEC))
			type = 2;
		bind = s->global ? 1 : 0;
		put16(f, nameoff);
		nameoff += strlen(s->name) + 1;
		put16(f, s->value & 0xffff);
		put16(f, s->sec == -1 ? 0 : s->sec == -3 ? -1 :
			   s->sec == -2 ? -2 : s->sec + 1);
		putc(type, f);
		putc(bind, f);
		put16(f, s->align);
		put16(f, 0);
	}

	if (nreloc) {
		fflush(relfile);
		rewind(relfile);
	}
	for (n = 0; n < nreloc; n++) {
		if (fread((char *)&r, sizeof(r), 1, relfile) != 1) {
			fprintf(stderr, "as: cannot read a temporary file\n");
			exit(1);
		}
		put16(f, r.off);
		put16(f, r.sym->idx);
		put32(f, r.addend);
		putc(r.type, f);
		putc(r.sec + 1, f);
		put16(f, 0);
	}

	fseek(f, stroff, 0);
	for (i = 0; i < nsec; i++)
		fwrite(sects[i].name, 1, strlen(sects[i].name) + 1, f);
	for (s = syms; s; s = s->next)
		if (s->idx >= 0)
			fwrite(s->name, 1, strlen(s->name) + 1, f);
	if (ferror(f) || fclose(f) == EOF) {
		fprintf(stderr, "as: cannot write %s\n", outname);
		exit(1);
	}
}

void writebin()
{
	FILE *f;
	int i;

	f = fopen(outname, "w");
	if (f == NULL) {
		fprintf(stderr, "as: cannot create %s\n", outname);
		exit(1);
	}
	for (i = 0; i < nsec; i++) {
		if (sects[i].flags & S_BSS)
			continue;
		copysect(&sects[i], f);
	}
	fclose(f);
}
