#include <stdio.h>
#include "defines"
#include "locdefs"

static int f77sect;


prchars(fp, s)
FILEP fp;
register int *s;
{
register int i;

#if HERE == I286
fprintf(fp, "db ");
for(i = 0; i<SZSHORT ; ++i)
	fprintf(fp, "%u%c", *s++, (i==SZSHORT-1 ? '\n' : ',' ) );
#else
fprintf(fp, ".byte ");
for(i = 0; i<SZSHORT ; ++i)
	fprintf(fp, "%o%c", *s++, (i==SZSHORT-1 ? '\n' : ',' ) );
#endif
}





pruse(fp, s)
FILEP fp;
char *s;
{
fprintf(fp, "%s\n", s);
#if HERE == I286
	f77sect = !strcmp(s, USEBSS) ? 'b' : 'd';
#endif
}





prskip(fp, k)
FILEP fp;
ftnint k;
{
#if HERE == I286
	if(f77sect == 'b')
		fprintf(fp, "\tresb\t%ld\n", k);
	else
		fprintf(fp, "\ttimes\t%ld db 0\n", k);
#else
/* works around bug in the pdp11 assembler that bombs on  . = .+x  for x>= 32768 */
for( ; k > 30000 ; k -= 30000)
	fprintf(fp, "\t. = .+30000.\n");
fprintf(fp, "\t. = .+%ld.\n", k);
#endif
}


prcomblock(fp, name)
FILEP fp;
char *name;
{
fprintf(fp, LABELFMT, name);
}


