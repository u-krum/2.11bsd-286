/* amd64 setjmp.h: our crt0.S's jmp_buf (8 longs, kernel label_t shape). */
#ifndef _AMD64_SETJMP_H_
#define _AMD64_SETJMP_H_

typedef long jmp_buf[8];

int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);

#endif
