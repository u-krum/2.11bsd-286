#include <stdlib.h>
#include <string.h>
extern char **environ;
int setenv(const char *name, const char *value, int overwrite)
{
	char **ep, *np;
	int nlen = 0, count = 0, i;
	while (name[nlen])
		nlen++;
	for (ep = environ; ep && *ep; ep++) {
		if (strncmp(*ep, name, (unsigned long)nlen) == 0 &&
		    (*ep)[nlen] == '=') {
			if (!overwrite)
				return (0);
			np = (char *)malloc((unsigned long)nlen + 1 +
			    strlen(value) + 1);
			if (np == 0)
				return (-1);
			strcpy(np, name);
			np[nlen] = '=';
			strcpy(np + nlen + 1, value);
			*ep = np;
			return (0);
		}
		count++;
	}
	np = (char *)malloc((unsigned long)nlen + 1 + strlen(value) + 1);
	if (np == 0)
		return (-1);
	strcpy(np, name);
	np[nlen] = '=';
	strcpy(np + nlen + 1, value);
	{
		char **nenv = (char **)malloc(sizeof(char *) *
		    (unsigned long)(count + 2));
		if (nenv == 0)
			return (-1);
		for (i = 0; i < count; i++)
			nenv[i] = environ[i];
		nenv[count] = np;
		nenv[count + 1] = 0;
		environ = nenv;
	}
	return (0);
}

void unsetenv(const char *name)
{
	char **ep;
	int nlen = 0;
	while (name[nlen])
		nlen++;
	for (ep = environ; ep && *ep; ep++) {
		if (strncmp(*ep, name, (unsigned long)nlen) == 0 &&
		    (*ep)[nlen] == '=') {
			while (*ep) {
				*ep = ep[1];
				ep++;
			}
			return;
		}
	}
}

