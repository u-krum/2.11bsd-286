#define ONE 1
#define TWO (ONE+ONE)
#define ADD(a,b) ((a)+(b))
#define SQUARE(x) ((x)*(x))
#define STR "a string"
#define NEST ADD(ONE,TWO)
int a = ONE;
int b = TWO;
int c = ADD(ONE,TWO);
int d = SQUARE(ADD(1,2));
char *s = STR;
int e = NEST;
#undef ONE
#ifdef ONE
int wrong;
#else
int f = 2;
#endif
