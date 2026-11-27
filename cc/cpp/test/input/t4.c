#define X 1
#undef X
#ifdef X
int wrong;
#endif
#define F(a) a+a
int q = F(F(1));
int r = 017 + 0x1f;
#if 'a' == 97
int ch;
#endif
