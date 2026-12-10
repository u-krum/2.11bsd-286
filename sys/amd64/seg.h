/*
 * amd64 has no segments with limits and no window mappings: every
 * address is a flat 64-bit pointer under the identity map. This header
 * exists only so that shared headers naming <machine/seg.h> (the ia16
 * buffer-window machinery) still resolve; the amd64 machine layer does
 * not use it, and bufmapin/bunmap are no-ops there (see ahci.c).
 */
#ifndef _AMD64_SEG_H_
#define _AMD64_SEG_H_

#endif
