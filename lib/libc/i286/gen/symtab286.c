/*
 * symtab286.c - where the symbol table of a kernel image is, for nlist(3)
 * and ps: ld -f image ends the file with "B286SYM", the table's offset and
 * its size (docs/OBJECT.md section 4).  The entries are a.out's, and the
 * strings follow them.
 */

#include <sys/types.h>
#include <sys/file.h>
#include <stdio.h>

/*
 * The table's offset and size in fp's file: 0 if it has one, -1 if it is
 * no such image.  The file is left at no particular place.
 */
symtab286(fp, offp, sizep)
	FILE *fp;
	off_t *offp, *sizep;
{
	struct {
		char	magic[8];
		off_t	off, size;
	} t;

	if (fseek(fp, -(long)sizeof (t), L_XTND) ||
	    fread((char *)&t, sizeof (t), 1, fp) != 1 ||
	    strncmp(t.magic, "B286SYM", 8))
		return (-1);
	*offp = t.off;
	*sizep = t.size;
	return (0);
}
