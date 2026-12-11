#ifndef _AMD64_INTTYPES_H_
#define _AMD64_INTTYPES_H_

/* Minimal inttypes.h for flex-generated scanners (the tree has
 * none): fixed-width typedefs over the native types. */

typedef signed char		int8_t;
typedef unsigned char		uint8_t;
typedef short			int16_t;
typedef unsigned short		uint16_t;
typedef int			int32_t;
typedef unsigned int		uint32_t;
typedef long long		int64_t;
typedef unsigned long long	uint64_t;
typedef int64_t			intmax_t;
typedef uint64_t		uintmax_t;

#define INT8_C(c)	(c)
#define INT16_C(c)	(c)
#define INT32_C(c)	(c)
#define INT64_C(c)	(c ## LL)
#define UINT8_C(c)	(c ## U)
#define UINT16_C(c)	(c ## U)
#define UINT32_C(c)	(c ## U)
#define UINT64_C(c)	(c ## ULL)
#define INTMAX_C(c)	(c ## LL)
#define UINTMAX_C(c)	(c ## ULL)

#endif
