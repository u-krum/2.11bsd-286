/*
 * amd64 fperr shim: struct user carries the same fields as on ia16, but
 * the 287 status-word meaning does not apply (docs/AMD64.md SS7 defers
 * FP state; kernels are built -mno-sse/-mno-mmx). Keep the field layout
 * plausible (short status + fault address) until Phase 4 redesigns it.
 */
#ifndef _AMD64_FPERR_H_
#define _AMD64_FPERR_H_

struct fperr {
	short	f_fec;		/* reserved on amd64 */
	char	_pad[6];
	caddr_t	f_fea;		/* faulting instruction address */
};

#endif
