/*
 * #elif, which 2.11BSD's cpp had not, so the host's preprocessor is the
 * oracle here.
 */
#define TWO 2
#if 0
int no1;
#elif TWO == 1
int no2;
#elif TWO == 2
int yes1;
#elif 1
int no3;
#else
int no4;
#endif
#if 1
int yes2;
#elif 1
int no5;
#else
int no6;
#endif
#if 0
int no7;
#elif 0
int no8;
#else
int yes3;
#endif
#ifdef TWO
#if TWO - 2
#elif defined(TWO) && TWO
int yes4;
#endif
#endif
#ifdef NOPE
#if 1
int no9;
#elif 1
int no10;
#else
int no11;
#endif
#elif TWO
int yes5;
#ifndef TWO
int no12;
#elif TWO > 1
int yes6;
#endif
#else
int no13;
#endif
#if TWO
int yes7;
#else
int no14;
#elif 1
int no15;
#endif
int end;
