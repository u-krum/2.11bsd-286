#include <stdio.h>
#include <pwd.h>
extern char **environ;
int main()
{
	struct passwd *pw;
	int i;
	fprintf(stderr, "DBG-START\n");
	for (i = 0; environ && environ[i]; i++)
		fprintf(stderr, "ENV[%d]=[%s]\n", i, environ[i]);
	fprintf(stderr, "ENV-end count=%d\n", i);
	pw = getpwnam("root");
	fprintf(stderr, "DBG pw=%lx\n", (long)pw);
	if (pw)
		fprintf(stderr, "DBG name=%s pass=[%s] uid=%d shell=%s dir=%s\n",
		    pw->pw_name, pw->pw_passwd, pw->pw_uid, pw->pw_shell, pw->pw_dir);
	printf("stdout works\n");
	return (0);
}
