#define LONG(a, b) \
	((a) + \
	 (b))
int x = LONG(1, 2);
/* a comment
   over lines */
int y;  /* trailing */
char *s = "/* not a comment */";
char *t = "a \\ b";
#define EMPTY
int z;
%% not a directive
