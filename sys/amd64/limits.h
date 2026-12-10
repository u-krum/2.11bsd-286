/* LP64 limits for the amd64 port: int is 32 bits, long is 64. Values
 * mirror machine/machparam.h (the kernel's copy of the same limits,
 * as on ia16). */

#define	CHAR_BIT	8

#define	CLK_TCK		100		/* ticks per second: hz (conf/AMD64) */

#define	SCHAR_MAX	127
#define	SCHAR_MIN	(-128)

#define	UCHAR_MAX	255
#define	CHAR_MAX	127
#define	CHAR_MIN	(-128)

#define	USHRT_MAX	65535
#define	SHRT_MAX	32767
#define	SHRT_MIN	(-32768)

#define	UINT_MAX	0xffffffffU
#define	INT_MAX		2147483647
#define	INT_MIN		(-2147483647-1)

#define	ULONG_MAX	0xffffffffffffffffUL
#define	LONG_MAX	9223372036854775807L
#define	LONG_MIN	(-9223372036854775807L-1L)

#define	SSIZE_MAX	INT_MAX

#define	SIZE_T_MAX	ULONG_MAX
