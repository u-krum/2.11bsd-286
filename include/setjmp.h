/*	setjmp.h	4.1	93/12/31	*/

#ifdef i286
/* the registers, the signal mask, and the code segments (setjmp.s) */
typedef int jmp_buf[16];
#else
typedef int jmp_buf[10];
#endif
