#ifndef _I286_FPERR_H_
#define _I286_FPERR_H_

/*
 * Floating point error save/return, for the 80287. The PDP-11 saved its
 * FEC and FEA registers; the 287 equivalents are the status word at the
 * fault and the offset of the faulting instruction.
 */
struct fperr {
	short	f_fec;		/* 287 status word */
	caddr_t	f_fea;		/* offset of the faulting instruction */
};

#endif
