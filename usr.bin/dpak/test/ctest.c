/*
 * dpak's crypto.c on the host, for dpaktests.py: the SHA-256 of a file,
 * or the verification of a signed catalog.
 */
#include <stdio.h>
#include <string.h>

extern int dp_sha256();
extern int dp_verify();
extern void pmstart(), pmshow();

void
pmstart(verb)
char *verb;
{
}

void
pmshow(total, length, final)
long total, length;
int final;
{
}

int
main(argc, argv)
int argc;
char **argv;
{
	char hex[65];

	if (argc == 3 && !strcmp(argv[1], "sha")) {
		if (dp_sha256(argv[2], hex)) {
			perror(argv[2]);
			return 2;
		}
		puts(hex);
		return 0;
	}
	if (argc == 5 && !strcmp(argv[1], "verify")) {
		if (dp_verify(argv[2], argv[3], argv[4]))
			return 1;
		puts("ok");
		return 0;
	}
	fputs("usage: ctest sha FILE | ctest verify INDEX SIG PUB\n", stderr);
	return 2;
}
