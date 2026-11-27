#define A 1
#define B 2
#if A
int a;
#endif
#if B > A
int b;
#else
int c;
#endif
#if defined(A) && !defined(NOPE)
int d;
#endif
#if (A<<4) == 16 || 0
int e;
#endif
#ifndef NOPE
int f;
#endif
#if 1
#if 0
int no;
#elif B
int g;
#endif
#endif
